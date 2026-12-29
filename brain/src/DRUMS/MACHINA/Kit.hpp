#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

/// @brief The parts the drum models share. The models are measured against a Machinedrum's own sound
///        (tools/mdref records it, compare.py measures): every number in them is read off recordings, as laws of the
///        knobs, response curves and levels; none of the machine's code or samples.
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

/// @brief Measured points over a knob at 0, 32, 64, 96 and 127, straight between them.
using FivePoints = std::array<float, 5>;

inline float across(const FivePoints &p, float knob) {
    const float at = std::clamp(knob, 0.0f, 127.0f) * (knob > 96.0f ? 1.0f : 0.03125f);
    if (knob > 96.0f)
        return p[3] + (p[4] - p[3]) * (at - 96.0f) / 31.0f;
    const int i = std::min(int(at), 2);
    return p[size_t(i)] + (p[size_t(i) + 1] - p[size_t(i)]) * (at - float(i));
}

/// @brief White noise, evenly spread over -1..1.
class Dice {
public:
    explicit Dice(uint32_t seed = 1) : seed_(seed) {}
    float operator()() {
        seed_ = seed_ * 1664525u + 1013904223u;
        return float(int32_t(seed_)) * (1.0f / 2147483648.0f);
    }

private:
    uint32_t seed_;
};

constexpr float kTau = 6.2831853f;

inline float expo(float samples) { return std::exp(-1.0f / samples); } ///< the factor per sample of a decay

/// @brief A second-order filter (cookbook forms).
class Biquad {
public:
    enum class Kind { Low, High, Band };
    void set(Kind kind, float hz, float q) {
        const float w = kTau * hz / kRate, alpha = std::sin(w) / (2.0f * q), c = std::cos(w), g = 1.0f / (1.0f + alpha);
        a1_ = -2.0f * c * g;
        a2_ = (1.0f - alpha) * g;
        if (kind == Kind::Band) {
            b0_ = alpha * g, b1_ = 0.0f, b2_ = -b0_;
        } else {
            b0_ = (kind == Kind::Low ? 1.0f - c : 1.0f + c) * 0.5f * g;
            b1_ = kind == Kind::Low ? 2.0f * b0_ : -2.0f * b0_;
            b2_ = b0_;
        }
    }
    float operator()(float x) {
        const float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }
    void clear() { z1_ = z2_ = 0.0f; }

private:
    float b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};

/// @brief A response in dB at 21 frequencies, a third of an octave apart above 500 Hz.
using Curve = std::array<float, 21>;
/// @brief What a knob does to a response: its change at 0, 32, 64, 96 and 127.
using KnobCurves = std::array<Curve, 5>;

constexpr Curve kCurveHz = {85,   155,  245,  355,  485,  635,  805,  995,  1196,  1442, 1789,
                            2236, 2806, 3550, 4472, 5612, 7099, 8944, 11180, 14142, 17889};

inline void add(Curve &sum, const KnobCurves &change, float knob) {
    for (size_t b = 0; b < sum.size(); ++b)
        sum[b] += across({change[0][b], change[1][b], change[2][b], change[3][b], change[4][b]}, knob);
}

/// @return the curve at a frequency, as a factor.
inline float gainAt(const Curve &c, float hz) {
    size_t i = 1;
    while (i < c.size() - 1 && kCurveHz[i] < hz)
        ++i;
    const float x = std::clamp(std::log(hz / kCurveHz[i - 1]) / std::log(kCurveHz[i] / kCurveHz[i - 1]), 0.0f, 1.3f);
    return std::pow(10.0f, (c[i - 1] + (c[i] - c[i - 1]) * x) * 0.05f);
}

/// @brief A filter that follows a curve: 128 taps of the minimum phase answer, worked out when it is set.
class CurveFilter {
public:
    void set(const Curve &curve) {
        past_.fill(0.0f);
        at_ = 0;
        if (made_ && curve == curve_) // working it out is long: only when it has changed
            return;
        made_ = true;
        curve_ = curve;
        std::array<float, kSize / 2 + 1> level;
        for (int k = 0; k <= kSize / 2; ++k)
            level[size_t(k)] = std::log(std::max(gainAt(curve, std::max(float(k), 0.4f) * kRate / float(kSize)), 1e-6f));
        // level -> cepstrum -> its causal half -> spectrum -> taps
        std::array<float, kSize> folded{};
        for (int n = 0; n <= kSize / 2; ++n) {
            float sum = level[0] + (n & 1 ? -level[kSize / 2] : level[kSize / 2]);
            for (int k = 1; k < kSize / 2; ++k)
                sum += 2.0f * level[size_t(k)] * cosine(n * k);
            folded[size_t(n)] = sum / float(kSize) * (n == 0 || n == kSize / 2 ? 1.0f : 2.0f);
        }
        std::array<float, kSize / 2 + 1> re, im;
        for (int k = 0; k <= kSize / 2; ++k) {
            float a = 0.0f, p = 0.0f;
            for (int n = 0; n <= kSize / 2; ++n) {
                a += folded[size_t(n)] * cosine(n * k);
                p -= folded[size_t(n)] * cosine(n * k - kSize / 4);
            }
            re[size_t(k)] = std::exp(a) * std::cos(p);
            im[size_t(k)] = std::exp(a) * std::sin(p);
        }
        for (int n = 0; n < kTaps; ++n) {
            float sum = re[0] + (n & 1 ? -re[kSize / 2] : re[kSize / 2]);
            for (int k = 1; k < kSize / 2; ++k)
                sum += 2.0f * (re[size_t(k)] * cosine(n * k) - im[size_t(k)] * cosine(n * k - kSize / 4));
            const float fade = n < kTaps * 3 / 4 ? 1.0f : 0.5f + 0.5f * std::cos(3.14159265f * float(n - kTaps * 3 / 4) / float(kTaps / 4));
            tap_[size_t(n)] = sum / float(kSize) * fade;
        }
    }
    float operator()(float x) {
        at_ = (at_ + kTaps - 1) % kTaps;
        past_[size_t(at_)] = past_[size_t(at_ + kTaps)] = x;
        float sum = 0.0f;
        for (int n = 0; n < kTaps; ++n)
            sum += tap_[size_t(n)] * past_[size_t(at_ + n)];
        return sum;
    }

private:
    static constexpr int kTaps = 128, kSize = 256;
    static float cosine(int turn) {
        static const std::array<float, kSize> table = [] {
            std::array<float, kSize> t;
            for (int i = 0; i < kSize; ++i)
                t[size_t(i)] = std::cos(kTau * float(i) / float(kSize));
            return t;
        }();
        return table[size_t(turn & (kSize - 1))];
    }
    bool made_ = false;
    Curve curve_{};
    std::array<float, kTaps> tap_{};
    std::array<float, 2 * kTaps> past_{};
    int at_ = 0;
};

/// @brief One turn of a wave built from its harmonics, played at any pitch.
class Wave {
public:
    /// @brief Work the turn out and start it.
    /// @param hz the pitch it plays at, Hz; it also says how many harmonics fit.
    /// @param phase where in the turn it starts, 0..1.
    /// @param level gives the amplitude of harmonic k (1, 2, 3 ...) of the wave; those above 20 kHz are left out.
    template <class Level>
    void build(float hz, float phase, Level level) {
        hz_ = hz;
        phase_ = phase;
        turn_.fill(0.0f);
        for (int k = 1; float(k) * hz < 20000.0f && k < kSize / 2; ++k) {
            const float a = level(k);
            if (a == 0.0f)
                continue;
            for (int i = 0; i < kSize; ++i)
                turn_[size_t(i)] += a * sine((i * k) & (kSize - 1));
        }
        turn_[kSize] = turn_[0];
    }
    /// Again from another place, the wave as it is.
    void restart(float phase) { phase_ = phase; }
    float operator()(float bend = 0.0f) {
        const float at = phase_ * float(kSize);
        const int i = int(at);
        const float y = turn_[size_t(i)] + (turn_[size_t(i) + 1] - turn_[size_t(i)]) * (at - float(i));
        phase_ += (hz_ + bend) / kRate;
        phase_ -= std::floor(phase_);
        if (phase_ >= 1.0f)
            phase_ = 0.0f;
        return y;
    }

private:
    static constexpr int kSize = 1024;
    static float sine(int i) {
        static const std::array<float, kSize> table = [] {
            std::array<float, kSize> t;
            for (int n = 0; n < kSize; ++n)
                t[size_t(n)] = std::sin(kTau * float(n) / float(kSize));
            return t;
        }();
        return table[size_t(i)];
    }
    std::array<float, kSize + 1> turn_{};
    float hz_ = 0.0f, phase_ = 0.0f;
};

} // namespace machina
