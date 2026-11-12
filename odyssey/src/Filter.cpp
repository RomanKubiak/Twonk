#include "Filter.hpp"

#include <cmath>

#include "Fast.hpp"

namespace odyssey {

namespace {
constexpr float filterPi = 3.14159265358979323846f;
constexpr float maxReso = 3.99f;    ///< feedback at reso = 1; 4 is the self-oscillation point
}

void Filter::init(float fsHz) {
    fs = fsHz;
    s.fill(0.0f);
    hpPrevIn = hpPrevOut = 0.0f;
    setCoeffs(1000.0f, 0.0f, 0.0f);
}

void Filter::setCoeffs(float cutoff, float reso, float hpf) {
    if (cutoff < 20.0f) cutoff = 20.0f;
    const float nyq = 0.49f * fs;
    if (cutoff > nyq) cutoff = nyq;

    // bilinear pre-warp, then the one-pole's zero-delay gain
    const float warped = fast::tanPrewarp(cutoff, fs);
    g = warped / (1.0f + warped);
    oneMinusG = 1.0f - g;                   // == 1 / (1 + warped)
    const float g2 = g * g;
    gPow4 = g2 * g2;
    k = maxReso * (reso < 0.0f ? 0.0f : (reso > 1.0f ? 1.0f : reso));

    hpOn = hpf > 20.0f;
    if (hpOn) {
        const float rc = 1.0f / (2.0f * filterPi * hpf);
        hpAlpha = rc / (rc + 1.0f / fs);
    }
}

float Filter::process(float in) {
    // Solve the four stages and the feedback together: with y4 = g^4 * u + S
    // and u = in - k * y4, there is no unit delay in the resonance path, so the
    // loop cannot run away however high the cutoff or resonance go.
    const float S = oneMinusG * (((s[0] * g + s[1]) * g + s[2]) * g + s[3]);
    float u = (in - k * S) / (1.0f + k * gPow4);
    u = fast::tanh(u);          // the ladder's own saturation, and the self-osc limiter

    float x = u;
    for (int i = 0; i < 4; i++) {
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
