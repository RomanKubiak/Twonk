#include "Filter.hpp"

#include <cmath>

#include "Fast.hpp"

namespace odyssey {

namespace {
constexpr float filterPi = 3.14159265358979323846f;
constexpr float maxReso = 3.99f;    ///< feedback at reso = 1; 4 is the self-oscillation point

/// How hard the signal hits the filter's own saturation.
///
/// The tanh here is a long-tailed pair, the same shape and the same 2Vt as the
/// VCA's OTA, and like the VCA the board pads the signal down before it so a
/// normal level sits in the straight part of the curve. Running it at unity
/// instead - which is what this did - put a nominal signal a seventh of the way
/// into the bend before anything had been asked for: one oscillator at 0.5 came
/// out at 0.46, and a loaded mixer was flattened to unity no matter how much was
/// in it, which is most of the point of having a mixer.
///
/// The figure is the VCA's, because both sit at the same internal level and are
/// the same circuit. Small signals pass; three sources at once give up about a
/// fifth; the saturation still bounds self-oscillation, now at 1/drive.
constexpr float ladderDrive = 0.318f;
constexpr float ladderNorm = 1.0f / ladderDrive;
}

void Filter::init(float fsHz) {
    fs = fsHz;
    s.fill(0.0f);
    hpPrevIn = hpPrevOut = 0.0f;
    setCoeffs(1000.0f, 0.0f, 0.0f, VcfType::ladder);
}

void Filter::setCoeffs(float cutoff, float reso, float hpf, VcfType type) {
    kind = type;
    twoPole = type == VcfType::twelve;
    if (cutoff < 20.0f) cutoff = 20.0f;
    const float nyq = 0.49f * fs;
    if (cutoff > nyq) cutoff = nyq;

    // bilinear pre-warp, then the one-pole's zero-delay gain
    const float warped = fast::tanPrewarp(cutoff, fs);
    // Two poles have to be a state-variable, not two one-poles inside a feedback
    // loop: a pair of one-poles never reaches 180 degrees, so such a loop damps
    // the corner instead of lifting it and the filter cannot resonate at all.
    {
        const float q = 2.0f - 1.98f * (reso < 0.0f ? 0.0f : (reso > 1.0f ? 1.0f : reso));
        svfA1 = 1.0f / (1.0f + warped * (warped + q));
        svfA2 = warped * svfA1;
        svfA3 = warped * svfA2;
    }
    g = warped / (1.0f + warped);
    oneMinusG = 1.0f - g;                   // == 1 / (1 + warped)
    const float g2 = g * g;
    gPow4 = g2 * g2;
    const float r = reso < 0.0f ? 0.0f : (reso > 1.0f ? 1.0f : reso);
    // Two poles need less feedback to reach the same place: with half the phase
    // shift round the loop, the same k would scream far sooner.
    k = (twoPole ? 1.99f : maxReso) * r;

    // A transistor ladder loses its low end as the resonance feedback subtracts the
    // input. The 4035 is left to do that - it is part of how it sounds - while the
    // 4075 gives most of it back, which is the difference people describe between
    // the two. The two-pole 4023 barely suffers from it at all.
    switch (type) {
        case VcfType::twelve:  makeUp = 1.0f;             break;
        case VcfType::ladder:  makeUp = 1.0f;             break;
        case VcfType::arp4075: makeUp = 1.0f + 0.60f * k; break;
    }

    // The zero-delay feedback solve divides by this, and nothing in it changes
    // between samples - so it is worked out here rather than 48000 times a second
    // in every voice. A float divide is not pipelined on this core.
    resoNorm = 1.0f / (1.0f + k * (twoPole ? g * g : gPow4));

    hpOn = hpf > 20.0f;
    if (hpOn) {
        const float rc = 1.0f / (2.0f * filterPi * hpf);
        hpAlpha = rc / (rc + 1.0f / fs);
    }
}

float Filter::process(float in) {
    if (twoPole) {
        // Topology-preserving state variable; s[0] and s[1] are its integrators.
        const float x = fast::tanh(in * ladderDrive) * ladderNorm;
        const float v3 = x - s[1];
        const float v1 = svfA1 * s[0] + svfA2 * v3;
        const float v2 = s[1] + svfA2 * s[0] + svfA3 * v3;
        s[0] = 2.0f * v1 - s[0];
        s[1] = 2.0f * v2 - s[1];
        // the band-pass integrator carries the resonance, so that is what has to be
        // kept in bounds for the filter to sing rather than blow up
        s[0] = fast::tanh(s[0] * ladderDrive) * ladderNorm;
        float out = v2;
        if (hpOn) {
            const float hp = hpAlpha * (hpPrevOut + out - hpPrevIn);
            hpPrevIn = out;
            hpPrevOut = hp;
            out = hp;
        }
        return out;
    }

    // Solve the four stages and the feedback together: with y4 = g^4 * u + S
    // and u = in - k * y4, there is no unit delay in the resonance path, so the
    // loop cannot run away however high the cutoff or resonance go.
    // Two poles or four: the feedback has to come from the same stage the output
    // does, or the loop is a four-pole one wrapped round a two-pole tap.
    const int stages = twoPole ? 2 : 4;
    const float S = twoPole ? oneMinusG * (s[0] * g + s[1])
                            : oneMinusG * (((s[0] * g + s[1]) * g + s[2]) * g + s[3]);
    float u = (in * makeUp - k * S) * resoNorm;
    u = fast::tanh(u * ladderDrive) * ladderNorm;   // the pair's own saturation,
                                                    // and what bounds self-oscillation

    float x = u;
    for (int i = 0; i < stages; i++) {
        const float v = (x - s[static_cast<std::size_t>(i)]) * g;
        const float y = v + s[static_cast<std::size_t>(i)];
        s[static_cast<std::size_t>(i)] = y + v;
        x = y;
    }
    float out = x;

    if (hpOn) {
        const float hp = hpAlpha * (hpPrevOut + out - hpPrevIn);
        hpPrevIn = out;
        hpPrevOut = hp;
        out = hp;
    }
    return out;
}

}  // namespace odyssey
