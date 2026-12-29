#pragma once

#include <array>
#include <cmath>
#include <utility>

/// @file cell/MeshBodies.hpp
/// @brief The MESH drum model's bodies: the frequencies of their first modes over the lowest, as
///        the physics of each shape has them. The cell (src/DRUMS/MESHDRUM) rings them; the panel
///        draws them.

namespace mesh {

constexpr int modeCount = 16;   ///< Modes each body rings with.
constexpr int bodyCount = 8;   ///< How many of @ref Body there are.

/// @brief The bodies, in the order of the BODY choice.
enum Body : int { membrane, tom, bar, marimba, plate, bell, bowl, block };

/// @brief The bodies' names as the panel shows them, by @ref Body.
inline const char* const bodyNames[bodyCount] = {"MEMBRANE", "TOM", "BAR", "MARIMBA", "PLATE", "BELL", "BOWL", "BLOCK"};

/// @brief Mode @p k's frequency over the lowest, for body @p b.
inline double ratio(int b, int k)
{
    static const std::array<std::array<double, modeCount>, bodyCount> table = [] {
        std::array<std::array<double, modeCount>, bodyCount> t{};
        // an ideal circular membrane: the zeros of the Bessel functions, j(m,n) / j(0,1)
        t[membrane] = {1.000, 1.594, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501, 3.600, 3.652, 4.060, 4.154, 4.229, 4.601, 4.832, 4.903};
        // a head over a shell: the air inside pulls the membrane's modes towards a harmonic series
        t[tom] = {1.000, 1.480, 1.970, 2.430, 2.890, 3.330, 3.770, 4.200, 4.630, 5.060, 5.480, 5.900, 6.320, 6.740, 7.160, 7.580};
        // a free-free uniform bar: beta_n^2 over beta_1^2, beta_1 = 4.730 and then (2n + 1) pi / 2
        for (int k = 0; k < modeCount; ++k) {
            const double beta = k == 0 ? 4.730 : (2 * k + 3) * M_PI / 2.0;
            t[bar][k] = (beta * beta) / (4.730 * 4.730);
        }
        // a marimba bar, its middle cut away to tune the first overtones to 4 and 10
        t[marimba] = {1.000, 3.990, 9.140, 10.390, 15.900, 18.630, 22.700, 26.300, 31.400, 36.100, 41.200, 46.900, 52.700, 58.900, 65.400, 72.200};
        // a thin rectangular plate held at its edges, its sides 1 : 1.37: m^2 + (n / 1.37)^2
        {
            double all[64];
            int n = 0;
            for (int i = 1; i <= 8; ++i)
                for (int j = 1; j <= 8; ++j) all[n++] = i * i + (j / 1.37) * (j / 1.37);
            for (int a = 0; a < n; ++a)
                for (int c = a + 1; c < n; ++c)
                    if (all[c] < all[a]) std::swap(all[a], all[c]);
            for (int k = 0; k < modeCount; ++k) t[plate][k] = all[k] / all[0];
        }
        // a church bell's partials over its prime: hum, prime, tierce, quint, nominal and above
        t[bell] = {0.500, 1.000, 1.183, 1.506, 2.000, 2.514, 2.662, 3.011, 4.166, 5.433, 6.796, 8.215, 9.676, 11.170, 12.690, 14.230};
        // a bowl or a glass: its rim's bending modes, n^2 (n^2 - 1) / sqrt(n^2 + 1) over n = 2
        for (int k = 0; k < modeCount; ++k) {
            const double n = k + 2.0, f = n * (n * n - 1.0) / std::sqrt(n * n + 1.0);
            t[bowl][k] = f / (2.0 * 3.0 / std::sqrt(5.0));
        }
        // a wood block: a short thick bar, its overtones close and soon damped
        t[block] = {1.000, 2.320, 4.250, 6.630, 9.380, 12.500, 16.000, 19.900, 24.100, 28.700, 33.600, 38.800, 44.400, 50.300, 56.500, 63.000};
        return t;
    }();
    return table[static_cast<std::size_t>(b < 0 ? 0 : b >= bodyCount ? bodyCount - 1 : b)][static_cast<std::size_t>(k)];
}

/// @brief How strongly mode @p k sounds when struck at @p position (0 the centre, 1 the edge):
///        at the centre the low, round modes; towards the edge every one alike.
inline double weight(int k, double position)
{
    const double centre = 1.0 / (1.0 + 0.45 * k);
    return centre + (1.0 - centre) * position;
}

}  // namespace mesh
