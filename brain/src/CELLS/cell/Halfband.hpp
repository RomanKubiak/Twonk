#pragma once

/// @file Halfband.hpp
/// @brief Twice the rate and back, for what distorts: half-band filters of allpasses in a row at the low rate. What
///        lies past half the low rate is 80 dB down. A dry path has to go through both too, to stay in step.

#include <array>
#include <cstddef>

namespace cell {

struct HalfbandBranch {
    std::array<double, 3> x{}, y{};
    double run(double in, const std::array<double, 3>& c)
    {
        for (std::size_t i = 0; i < c.size(); ++i) {
            const double out = x[i] + c[i] * (in - y[i]);
            x[i] = in, y[i] = out, in = out;
        }
        return in;
    }
};
constexpr std::array<double, 3> halfbandA{0.06029739095712437, 0.4125907203610563, 0.7727156537429234};
constexpr std::array<double, 3> halfbandB{0.21597144456092948, 0.6043586264658363, 0.9238861386532906};

/// @brief One sample in, two out.
struct Doubler {
    HalfbandBranch a, b;
    void run(double in, double& first, double& second) { first = a.run(in, halfbandA), second = b.run(in, halfbandB); }
};
/// @brief Two in, one out.
struct Halver {
    HalfbandBranch a, b;
    double run(double first, double second) { return 0.5 * (a.run(second, halfbandA) + b.run(first, halfbandB)); }
};

}  // namespace cell
