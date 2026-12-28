#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>

/// @brief Drum models measured against a Machinedrum's own sound (tools/mdref records it, compare.py measures).
///        Every number here is read off recordings: shapes and laws of the knobs, no code or samples of the machine.
namespace machina {

constexpr float kRate = 44100.0f; ///< the rate all the laws below were measured at

/// @brief A curve given by its corners, straight between them.
struct Corner {
    int at;
    float value;
};

template <size_t N>
inline float along(const Corner (&k)[N], float n) {
    size_t i = 1;
    while (i < N - 1 && float(k[i].at) < n)
        ++i;
    const Corner &a = k[i - 1], &b = k[i];
    return n >= float(b.at) ? b.value : a.value + (b.value - a.value) * (n - float(a.at)) / float(b.at - a.at);
}

/// @brief What every drum passes on its way out: a two-pole and a one-pole low cut and a slight roll-off on top.
class OutPath {
public:
    float operator()(float x) {
        const double y = kB[0] * x + s_[0];
        s_[0] = kB[1] * x - kA[1] * y + s_[1];
        s_[1] = kB[2] * x - kA[2] * y + s_[2];
        s_[2] = kB[3] * x - kA[3] * y + s_[3];
        s_[3] = kB[4] * x - kA[4] * y;
        return float(y);
    }
    void clear() { std::fill(s_, s_ + 4, 0.0); }

private:
    static constexpr double kB[5] = {1.68594195408, -5.99055344091, 7.85539189552, -4.48289102761, 0.932110618866};
    static constexpr double kA[5] = {1, -3.23894029207, 3.71989980008, -1.7229743862, 0.24201488118};
    double s_[4] = {};
};

/// @brief The TRX bass drum: a fixed attack of 287 samples, then a sine that starts at zero.
class TrxBass {
public:
    enum Knob { Pitch, Decay, Ramp, RampDecay, Start, Noise, Harm, Clip, KnobCount };

    /// @param knob eight values 0..127, held until the next hit.
    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        rounded_ = 0.0f;
        start_ = knob[Start] / 127.0f;
        hz_ = 30.491f * std::exp2(knob[Pitch] / 64.0f);
        // The bend holds for its first 16 samples, then falls.
        const float bendTime = kRate * 0.002448f * std::pow(2.275f, std::min(knob[RampDecay], 126.6f) / 16.0f);
        bend_ = 0.994f * (2.03f + 3.304e-4f * knob[Ramp] * knob[Ramp] * knob[Ramp]) * std::exp(16.2f / bendTime);
        bendFall_ = std::exp(-1.0f / bendTime);
        const float decay = std::min(knob[Decay], 126.6f);
        fall_ = std::exp(-1.0f / (kRate * (decay > 72.0f ? 0.00127f : 0.00128f) * std::pow(2.56f, decay / 16.0f)));
        harm_ = 0.000639f * knob[Harm];
        const float c = knob[Clip];
        clipped_ = along(kClipped, c);
        clean_ = 1.0f + 3.075e-5f * c * c - clipped_;
        ceiling_ = 0.5845f - 0.00402f * c;
        inner_ = 0.5201f - 0.00397f * c;
        // The lower half of the knob sets how loud the noise is, the upper half how long it lasts.
        noise_ = 0.00208f * std::min(knob[Noise], 72.0f);
        noiseFall_ = std::exp(-1.0f / (115.0f * std::exp(0.0275f * std::max(knob[Noise] - 64.0f, 0.0f))));
        level_ = 1.0f;
        phase_ = half_ = 0.0;
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        float x;
        const float rough = roughness();
        if (n_ < kAttack) {
            // Read a little ahead: the smoothing after the clipper, which rounds its corners, is that late.
            const float at = float(n_) + 0.82f;
            x = along(kShape, at) + start_ * along(kDrive, at);
            rounded_ += 0.55f * (std::clamp(x, -0.523f, 0.523f) - rounded_);
            ++n_;
            return rounded_ + rough;
        }
        const float p = float(phase_);
        const float h = float(half_);
        const float triangle = h < 0.25f ? 4.0f * h : h < 0.75f ? 2.0f - 4.0f * h : 4.0f * h - 4.0f;
        x = -0.3272f * std::sin(6.2831853f * p) - harm_ * std::clamp(3.058f * triangle, -1.0f, 1.0f);
        x = (std::clamp(x, -ceiling_, ceiling_) + 2.3f * rough) * level_;
        x = clean_ * x + clipped_ * std::clamp(x, -inner_, inner_);
        phase_ += double(hz_ + bend_) / kRate;
        if (phase_ >= 1.0)
            phase_ -= 1.0;
        // The harmonics sit an octave below but take the whole bend, not half of it.
        half_ += double(0.5f * hz_ + bend_) / kRate;
        if (half_ >= 1.0)
            half_ -= 1.0;
        harm_ *= 0.9999655f;
        bend_ *= bendFall_;
        level_ *= fall_;
        if (level_ < 1.0e-6f)
            n_ = -1;
        return x;
    }

    bool sounding() const { return n_ >= 0; }

private:
    static constexpr int kAttack = 287;

    /// A new random value every third sample, rounded off, under an envelope that starts with the hit.
    float roughness() {
        if (noise_ <= 0.0f)
            return 0.0f;
        if (++held_ >= 3) {
            held_ = 0;
            seed_ = seed_ * 1664525u + 1013904223u;
            value_ = float(int32_t(seed_)) * (1.0f / 2147483648.0f);
        }
        smooth_ += 0.4f * (value_ - smooth_);
        noise_ *= noiseFall_;
        return smooth_ * noise_;
    }

    /// How much of the sound goes through the second clipper, by the CLIP knob.
    static constexpr Corner kClipped[] = {{0, 0.0f}, {48, 0.39f}, {64, 0.544f}, {80, 0.628f}, {96, 0.734f}, {112, 0.848f}, {127, 1.0f}};
    /// The attack at START 0, and what the knob adds to it before the clipper.
    static constexpr Corner kShape[] = {
        {0, 0.0000f}, {2, -0.0010f}, {3, 0.0045f}, {4, 0.0235f}, {5, 0.0583f}, {6, 0.1016f},
        {8, 0.1820f}, {10, 0.2456f}, {12, 0.2945f}, {15, 0.3471f}, {18, 0.3839f}, {22, 0.4190f},
        {27, 0.4483f}, {32, 0.4676f}, {37, 0.4797f}, {39, 0.4831f}, {41, 0.4806f}, {43, 0.4695f},
        {46, 0.4443f}, {56, 0.3534f}, {66, 0.2609f}, {76, 0.1662f}, {84, 0.0887f}, {93, 0.0004f},
        {102, -0.0878f}, {111, -0.1738f}, {120, -0.2549f}, {129, -0.3284f}, {138, -0.3919f},
        {147, -0.4436f}, {154, -0.4746f}, {158, -0.4887f}, {163, -0.5028f}, {168, -0.5129f},
        {176, -0.5192f}, {184, -0.5136f}, {192, -0.4964f}, {200, -0.4680f}, {208, -0.4289f},
        {216, -0.3802f}, {224, -0.3228f}, {232, -0.2575f}, {238, -0.2037f}, {242, -0.1668f},
        {247, -0.1325f}, {253, -0.1058f}, {260, -0.0832f}, {270, -0.0566f}, {280, -0.0318f},
        {284, -0.0219f}, {285, -0.0137f}, {286, -0.0072f}, {287, -0.0050f}};
    static constexpr Corner kDrive[] = {
        {0, 0.0000f}, {8, 0.0181f}, {12, 0.0756f}, {16, 0.1071f}, {20, 0.1373f}, {28, 0.1370f},
        {34, 0.1368f}, {40, 0.1590f}, {44, 0.2176f}, {48, 0.2206f}, {56, 0.2435f}, {64, 0.3041f},
        {68, 0.2830f}, {72, 0.4476f}, {76, 0.7138f}, {80, 0.9424f}, {84, 1.2021f}, {88, 1.8460f},
        {92, 1.9721f}, {100, 1.9300f}, {112, 1.7909f}, {120, 1.5934f}, {124, 1.4142f}, {128, 1.2133f},
        {132, 1.0656f}, {140, 0.7313f}, {148, 0.3424f}, {156, -0.1871f}, {166, -0.8718f},
        {226, -1.7496f}, {229, -1.6982f}, {236, -1.5558f}, {244, -1.3718f}, {252, -1.1169f},
        {260, -0.8981f}, {268, -0.7592f}, {276, -0.5102f}, {282, -0.2088f}, {287, -0.0034f}};

    int n_ = -1, held_ = 0;
    uint32_t seed_ = 1;
    double phase_ = 0.0, half_ = 0.0;
    float start_ = 0, hz_ = 0, bend_ = 0, bendFall_ = 0, fall_ = 0, level_ = 0, harm_ = 0, clean_ = 1, clipped_ = 0;
    float ceiling_ = 1, inner_ = 1, noise_ = 0, noiseFall_ = 0, value_ = 0, smooth_ = 0, rounded_ = 0;
};

} // namespace machina
