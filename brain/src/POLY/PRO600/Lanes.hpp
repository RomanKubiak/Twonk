#pragma once

/// @file Lanes.hpp
/// @brief Four numbers at once, in the compiler's own vectors (NEON on the brain, SSE on a PC): what six voices are
///        computed with.
#include <cstdint>
#include <cstring>

namespace p6 {

typedef float F __attribute__((vector_size(16)));
typedef std::int32_t I __attribute__((vector_size(16)));
typedef std::uint32_t U __attribute__((vector_size(16)));
constexpr int lanes = 4;

inline F all(float x) { return F{x, x, x, x}; }
inline F least(F a, F b) { return a < b ? a : b; }
inline F most(F a, F b) { return a > b ? a : b; }
inline F within(F x, float low, float high) { return most(least(x, all(high)), all(low)); }
inline F size(F x) { return reinterpret_cast<F>(reinterpret_cast<U>(x) & 0x7FFFFFFFu); }
inline F signedAs(F x, F sign) { return reinterpret_cast<F>((reinterpret_cast<U>(x) & 0x7FFFFFFFu) | (reinterpret_cast<U>(sign) & 0x80000000u)); }
inline F whole(I x) { return __builtin_convertvector(x, F); }
inline float sum(F x) { return x[0] + x[1] + (x[2] + x[3]); }
inline bool any(I mask)
{
    std::uint64_t w[2];
    std::memcpy(w, &mask, sizeof w);
    return (w[0] | w[1]) != 0;
}

/// @brief 2^x, to better than a millionth; x from -100 to 100.
inline F pow2(F x)
{
    const I n = __builtin_convertvector(x + 1024.5f, I) - 1024;
    const F y = (x - whole(n)) * 0.69314718f;
    const F e = 1.0f + y * (1.0f + y * (0.5f + y * (1.0f / 6.0f + y * (1.0f / 24.0f + y * (1.0f / 120.0f + y * (1.0f / 720.0f))))));
    return reinterpret_cast<F>(reinterpret_cast<I>(e) + (n << 23));
}

/// @brief tan(x) for 0 <= x < 1.1.
inline F tanSmall(F x)
{
    const F x2 = x * x;
    return x * (105.0f - 10.0f * x2) / (105.0f - 45.0f * x2 + x2 * x2);
}

/// @brief tanh(x) / x, within a few parts in 10000.
inline F tanhShare(F x)
{
    const F m = size(x), x2 = x * x;
    const I far = m > 4.9f;
    const F over = 135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)), under = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return (far ? all(1.0f) : over) / (far ? m : under);
}

/// @brief log(1 + e^z).
inline F softplus(F z)
{
    const F x = pow2(most(-size(z), all(-60.0f)) * 1.44269504f);
    const F l = x * (0.99949556f + x * (-0.49190896f + x * (0.28947478f + x * (-0.13606275f + x * 0.03215845f))));
    return most(z, all(0.0f)) + l;
}

}  // namespace p6
