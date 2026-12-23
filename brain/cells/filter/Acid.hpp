#pragma once

// Open303's headers take <climits> and <cstring> for granted, as in Tb303.cpp.
#include <climits>
#include <cstring>

#include "rosic_TeeBeeFilter.h"

#include <algorithm>
#include <cmath>

/// @file Acid.hpp
/// @brief The FILTER cell's TB-303: the filter of the brain's own 303s, the very class Open303 plays
///        (rosic::TeeBeeFilter, third_party/open303, MIT) as Open303 runs it: its TB_303 mode, the
///        150 Hz high pass in the resonance's path, four times the sample rate.
///        See scripture/brain/cells/filter.md.
///
/// The filter is linear. The tanh in front is this cell's: it gives DRIVE something to push into
/// and keeps the cell's feedback loop, which the 303 has not got, from running away.
namespace acid {

constexpr double minHz = 200.0, maxHz = 20000.0;   ///< where TeeBeeFilter stops its cutoff

class Filter {
public:
    /// @brief The cutoff and the resonance (0..1, the 303's knob), at @p rate, the rate of tick().
    void set(double hz, double reso, double rate)
    {
        if (rate != tickRate) {
            tickRate = rate;
            filter.setSampleRate(steps * rate);
            filter.setFeedbackHighpassCutoff(150.0);
        }
        filter.setResonance(100.0 * std::clamp(reso, 0.0, 1.0), false);
        filter.setCutoff(std::clamp(hz, minHz, maxHz), false);
        filter.calculateCoefficientsApprox4();
    }
    void reset()
    {
        filter.reset();
        last = 0.0;
    }
    /// @brief One sample of @p in, the drive already on it.
    double tick(double in)
    {
        const double x = std::tanh(in) + 1e-30;   // the offset keeps a silent filter out of denormals
        filter.getSample(0.5 * (last + x));       // twice a tick: the cell runs at 2x, Open303 at 4x
        const double y = filter.getSample(x);
        last = x;
        return 0.5 * y;                           // the filter passes at +6 dB
    }

private:
    static constexpr int steps = 2;
    rosic::TeeBeeFilter filter;   // in its TB_303 mode from the start
    double tickRate = 0.0, last = 0.0;
};

}  // namespace acid
