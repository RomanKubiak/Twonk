#pragma once

#include <map>
#include <string>
#include <utility>

class Prefs;

/// @file AdcCalibration.hpp
/// @brief The usable range of each analogue input, so a control that does not swing rail
///        to rail still drives a route from 0 to 100%.

/// @brief Per-input MIN and MAX, in volts, kept in the settings.
///
/// A joystick on a 3.3 V supply read by a converter with another span, or one whose pots
/// stop short of the ends, covers only part of the input's range; the routes would then
/// only ever reach part of theirs. Each input gets a minimum and a maximum, captured from
/// the control itself (move it to an end, set), and readings are scaled from that range to
/// 0..1. An input never set uses its converter's whole span.
///
/// Inputs are named by the same keys the MOD routes use, without the "ctl:" prefix:
/// "ads.a0".."ads.a3" for the ADS1115, "hat.ad0".."hat.ad7" for the AD/DA board.
class AdcCalibration {
public:
    /// @brief Read the ranges from @p prefs, and save changes to it from now on.
    void load(Prefs& prefs);

    /// @brief The range of @p input: as set, or 0..@p fullScale when it never was.
    std::pair<double, double> range(const std::string& input, double fullScale) const;
    /// @brief Whether @p input has a range of its own.
    bool isSet(const std::string& input) const { return ranges.count(input) != 0; }

    void setMin(const std::string& input, double volts, double fullScale);   ///< @brief Capture its minimum.
    void setMax(const std::string& input, double volts, double fullScale);   ///< @brief Capture its maximum.
    void reset(const std::string& input);                                     ///< @brief Back to the whole span.

    /// @brief @p volts scaled from the input's range to 0..1, clamped.
    float normalize(const std::string& input, double volts, double fullScale) const;

private:
    void save(const std::string& input);

    Prefs* prefs = nullptr;
    std::map<std::string, std::pair<double, double>> ranges;   ///< input -> (min, max) volts
};
