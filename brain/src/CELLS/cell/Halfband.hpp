#pragma once

/// @file Halfband.hpp
/// @brief Twice the rate and back, for what distorts: half-band filters of allpasses in a row at the low rate. What
///        lies past half the low rate is 80 dB down. A dry path has to go through both too, to stay in step.

#include <array>
#include <cstddef>

namespace cell {

/// @brief One of the two paths of a half-band filter: three first-order allpasses in a row. Its state only; the
///        coefficients are the caller's.
struct HalfbandBranch {
    /// The last input of each allpass ...
    std::array<double, 3> x{}, y{};   ///< ... and its last output.
    /// @brief One sample at the low rate through the row, with the coefficients @p c.
    double run(double in, const std::array<double, 3>& c)
    {
        for (std::size_t i = 0; i < c.size(); ++i) {
            const double out = x[i] + c[i] * (in - y[i]);
            x[i] = in, y[i] = out, in = out;
        }
        return in;
    }
};
constexpr std::array<double, 3> halfbandA{0.06029739095712437, 0.4125907203610563, 0.7727156537429234};   ///< The first path's coefficients.
constexpr std::array<double, 3> halfbandB{0.21597144456092948, 0.6043586264658363, 0.9238861386532906};   ///< The second path's.

/// @brief One sample in, two out.
struct Doubler {
    /// The path of the first sample out ...
    HalfbandBranch a, b;   ///< ... and that of the second.
    /// @brief One sample at the low rate in; the two at the high rate out, in the order they are heard.
    void run(double in, double& first, double& second) { first = a.run(in, halfbandA), second = b.run(in, halfbandB); }
};
/// @brief Two in, one out.
struct Halver {
    /// The path the later sample takes ...
    HalfbandBranch a, b;   ///< ... and the earlier one's.
    /// @brief Two samples at the high rate in, in the order they are heard. @return one at the low rate.
    double run(double first, double second) { return 0.5 * (a.run(second, halfbandA) + b.run(first, halfbandB)); }
};

}  // namespace cell
