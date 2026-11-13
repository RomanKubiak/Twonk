/// @file
/// @brief Cheap replacements for the libm calls on the per-sample audio path.
///
/// A voice evaluates pitch, filter and saturation for every sample, so a libm
/// `powf`/`tanf`/`tanhf` there costs hundreds of cycles and a handful of them
/// is already more than the whole per-sample budget. These approximations are
/// a few cycles each and accurate well past what the ear (or a 16-bit DAC) can
/// resolve: @ref exp2 is good to about 1e-6 relative, so pitch lands inside
/// 0.002 cent.
#pragma once

#include <cstdint>
#include <cstring>

namespace odyssey::fast {

/// @brief Make this core's FPU flush denormals to zero.
///
/// Envelopes and filter states decay toward zero forever; without this they
/// spend their tails in denormal arithmetic, which is far slower than normal
/// float. Call once per core before any audio work.
inline void flushDenormals() {
    std::uint32_t fpscr;
    __asm volatile("vmrs %0, fpscr" : "=r"(fpscr));
    __asm volatile("vmsr fpscr, %0" : : "r"(fpscr | (1u << 24)));   // FZ
}

/// @brief Fractional part in [0, 1) of @p t. |t| must be under 2^31.
inline float wrap01(float t) {
    t -= static_cast<float>(static_cast<std::int32_t>(t));
    return t < 0.0f ? t + 1.0f : t;
}

/// @brief 2^p. @param p exponent, clamped to +-126.
inline float exp2(float p) {
    if (p > 126.0f) p = 126.0f;
    if (p < -126.0f) p = -126.0f;
    const auto whole = static_cast<std::int32_t>(p) - (p < 0.0f ? 1 : 0);  // floor
    const float z = p - static_cast<float>(whole);                         // [0, 1)
    // series for 2^z on [0, 1]; to z^7 it is good to about 7e-7 relative
    const float poly = 1.0f + z * (0.69314718f + z * (0.24022651f + z * (0.05550411f +
                       z * (0.00961813f + z * (0.00133336f + z * (0.00015404f +
                       z * 0.00001525f))))));
    const std::uint32_t bits = static_cast<std::uint32_t>(whole + 127) << 23;
    float scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return poly * scale;
}

/// @brief e^x.
inline float exp(float x) { return exp2(x * 1.44269504f); }

/// @brief Semitones as a frequency ratio: 2^(semitones/12).
inline float semitones(float s) { return exp2(s * (1.0f / 12.0f)); }

/// @brief sin(2*pi*t) for @p t in turns (any range).
///
/// Folded onto a quarter turn first, so the polynomial is evaluated near zero
/// where it is also relatively accurate - which is what @ref tanPrewarp needs
/// at low cutoffs, where the sine itself is tiny.
inline float sinTurns(float t) {
    const float u = wrap01(t);
    const float x = u < 0.25f ? u : (u < 0.75f ? 0.5f - u : u - 1.0f);   // [-0.25, 0.25]
    const float x2 = x * x;
    // odd series for sin(2*pi*x) on a quarter turn: under 4e-6
    return x * (6.28318531f + x2 * (-41.3417022f + x2 * (81.6052237f +
                x2 * (-76.7058597f + x2 * 42.0587937f))));
}

/// @brief cos(2*pi*t) for @p t in turns.
inline float cosTurns(float t) { return sinTurns(t + 0.25f); }

/// @brief How many points the tanh table holds over [0, @ref tanhLimit].
inline constexpr int tanhPoints = 256;
/// @brief Beyond this, tanh is 1 to well inside a 16-bit sample.
inline constexpr float tanhLimit = 5.0f;

/// @brief tanh sampled at compile time, for @ref tanh to interpolate.
///
/// The rational below is the one this used to evaluate per sample. It costs a
/// float divide, which is neither cheap nor pipelined on this core, and the
/// filter and the VCA now want a tanh each per sample per voice - enough to
/// measure. Evaluating it once per table entry at compile time and interpolating
/// at run time gives the same curve for about a third of the work.
struct TanhTable {
    float v[tanhPoints + 1];
    constexpr TanhTable() : v() {
        for (int i = 0; i <= tanhPoints; i++) {
            const float x = tanhLimit * static_cast<float>(i) / static_cast<float>(tanhPoints);
            const float x2 = x * x;
            const float num = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
            const float den = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
            v[i] = num / den;
        }
    }
};
inline constexpr TanhTable tanhTable{};

/// @brief tanh(x), saturating beyond |x| = 5.
inline float tanh(float x) {
    const bool negative = x < 0.0f;
    const float a = negative ? -x : x;
    if (a >= tanhLimit) return negative ? -1.0f : 1.0f;
    const float s = a * (static_cast<float>(tanhPoints) / tanhLimit);
    const auto i = static_cast<int>(s);
    const float f = s - static_cast<float>(i);
    const float y = tanhTable.v[i] + f * (tanhTable.v[i + 1] - tanhTable.v[i]);
    return negative ? -y : y;
}

/// @brief The bilinear pre-warp tan(pi * cutoff / fs), for cutoff below fs/2.
///
/// tan is steep near the Nyquist limit, so it is taken as sin/cos of the same
/// angle: both are polynomials and the ratio stays well behaved.
inline float tanPrewarp(float cutoff, float fs) {
    const float turns = cutoff / (2.0f * fs);     // <= 0.245 for cutoff <= 0.49 fs
    return sinTurns(turns) / cosTurns(turns);
}

}  // namespace odyssey::fast
