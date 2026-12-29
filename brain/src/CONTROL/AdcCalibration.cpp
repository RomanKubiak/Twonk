#include "AdcCalibration.hpp"

#include "SESSION/Prefs.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

/// @file AdcCalibration.cpp
/// @brief The analogue inputs' ranges, kept in the settings.

namespace {

constexpr const char* inputs[] = {"ads.a0", "ads.a1", "ads.a2", "ads.a3", "hat.ad0", "hat.ad1", "hat.ad2",
                                  "hat.ad3", "hat.ad4", "hat.ad5", "hat.ad6", "hat.ad7"};

std::string key(const std::string& input) { return "cal." + input; }   // "cal.ads.a1" = "0.98 2.05"

}  // namespace

void AdcCalibration::load(Prefs& from)
{
    prefs = &from;
    ranges.clear();
    for (const char* input : inputs) {
        const std::string text = from.get(key(input));
        double lo = 0.0, hi = 0.0;
        if (std::sscanf(text.c_str(), "%lf %lf", &lo, &hi) == 2 && hi > lo)
            ranges[input] = {lo, hi};
    }
}

std::pair<double, double> AdcCalibration::range(const std::string& input, double fullScale) const
{
    const auto it = ranges.find(input);
    return it != ranges.end() ? it->second : std::make_pair(0.0, fullScale);
}

void AdcCalibration::setMin(const std::string& input, double volts, double fullScale)
{
    auto [lo, hi] = range(input, fullScale);
    lo = volts;
    if (hi <= lo) hi = std::max(lo + 0.01, fullScale);   // keep a span to divide by
    ranges[input] = {lo, hi};
    save(input);
}

void AdcCalibration::setMax(const std::string& input, double volts, double fullScale)
{
    auto [lo, hi] = range(input, fullScale);
    hi = volts;
    if (hi <= lo) lo = std::min(hi - 0.01, 0.0);
    ranges[input] = {lo, hi};
    save(input);
}

void AdcCalibration::reset(const std::string& input)
{
    ranges.erase(input);
    if (prefs) prefs->set(key(input), "");
}

float AdcCalibration::normalize(const std::string& input, double volts, double fullScale) const
{
    const auto [lo, hi] = range(input, fullScale);
    if (hi - lo < 1e-6) return 0.0f;
    return static_cast<float>(std::clamp((volts - lo) / (hi - lo), 0.0, 1.0));
}

void AdcCalibration::save(const std::string& input)
{
    if (!prefs) return;
    const auto [lo, hi] = ranges[input];
    char text[64];
    std::snprintf(text, sizeof text, "%.4f %.4f", lo, hi);
    prefs->set(key(input), text);
}
