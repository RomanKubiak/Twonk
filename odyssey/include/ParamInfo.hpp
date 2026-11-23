/// @file
/// @brief What each parameter means: label, kind and range.
///
/// The host needs this to label a control and to show a real value next to it,
/// and it has to agree exactly with how the firmware scales the same id in
/// Engine::applyParam - a range that disagrees would silently show the wrong
/// number. So the table lives here beside the @ref Param enum, both sides
/// include it, and test_params drives the firmware to check every range against
/// it.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "Patch.hpp"
#include "Proto.hpp"

namespace odyssey {

/// @brief How a parameter's 0..65535 maps onto something meaningful.
enum class ParamKind : std::uint8_t {
    continuous,  ///< scaled linearly onto [min, max]
    toggle,      ///< off below half scale, on above
    choice,      ///< one of @ref ParamInfo::options
};

/// @brief How a continuous parameter's travel maps onto its range.
///
/// Linear is wrong for anything measured in Hz or seconds. Cutoff ran 20 Hz to
/// 18 kHz linearly, which put every musically useful setting inside the bottom
/// tenth of the control and made a sweep impossible to dial in; decay ran
/// 1 ms to 4 s the same way, so it was either a click or a pad with nothing in
/// between. Exponential gives constant ratio per unit of travel - equal
/// musical steps - which is what a knob on the real instrument does.
enum class ParamCurve : std::uint8_t {
    linear = 0,     ///< value = min + t * (max - min)
    exponential,    ///< value = min * (max/min)^t; needs min > 0
};

/// @brief One parameter's metadata.
struct ParamInfo {
    Param id;
    const char* label;              ///< short enough for a control caption
    ParamKind kind;
    float min;                      ///< continuous: low end; otherwise 0
    float max;                      ///< continuous: high end; choice: count-1
    const char* unit;               ///< "" when the number speaks for itself
    const char* const* options;     ///< choice/toggle: names, else nullptr
    /// @brief The value a freshly started board holds, in the same units as
    /// @ref min / @ref max (a choice's option index).
    ///
    /// The host starts from these so its idea of a patch matches the board
    /// before anything is sent. test_params checks them against a freshly
    /// initialised engine, so they cannot drift from Patch's own defaults.
    float def;
    /// @brief How the travel maps onto [min, max]. Rows that do not mention it
    /// stay linear, which is what they were.
    ParamCurve curve = ParamCurve::linear;
};

namespace detail {

inline const char* const waveNames[] = {"SAW", "PULSE", "TRI", "SINE", nullptr};
inline const char* const lfoWaveNames[] = {"SINE", "TRI", "SQR", "SAW", "S&H", nullptr};
inline const char* const modSrcNames[] = {"ADSR", "AR", "LFO", "LFO SQ", "S&H",
                                          "KBD", "VELO", "WHEEL", nullptr};
inline const char* const modDstNames[] = {"VCO1 PITCH", "VCO2 PITCH", "VCO1 PWM", "VCO2 PWM",
                                          "CUTOFF", "VCA", "LFO RATE", nullptr};
inline const char* const shClkNames[] = {"LFO", "KBD", "MIDI", nullptr};
inline const char* const driveNames[] = {"NONE", "CLIP", "DIODE", "GERM", "RAT", "MUFF", "FOLD", nullptr};
inline const char* const routeNames[] = {"LEFT", "RIGHT", "STEREO", nullptr};   // OutRoute order
inline const char* const divNames[] = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32", nullptr};   // the old six (legacy)
/// The note values a MIDI-synced time can take, slowest first: straight, dotted (3/4, 3/8,
/// 3/16, 3/32) and triplet (2/3, 1/3, 1/6, 1/12, 1/24). @ref divisionPulses says how many 24-ppqn
/// clock pulses each lasts - all whole numbers, so every one lands on a pulse.
inline const char* const divisionNames[] = {"4/1", "2/1", "1/1", "3/4", "2/3", "1/2", "3/8", "1/3", "1/4",
                                            "3/16", "1/6", "1/8", "3/32", "1/12", "1/16", "1/24", "1/32", nullptr};
inline const char* const sawSqr[] = {"SAW", "SQR", nullptr};
inline const char* const offOn[] = {"OFF", "ON", nullptr};
inline const char* const freeMidi[] = {"FREE", "MIDI", nullptr};
inline const char* const noteMidi[] = {"NOTE", "MIDI", nullptr};
inline const char* const subOctNames[] = {"-1 OCT", "-2 OCT", nullptr};
inline const char* const pinkNames[] = {"WHITE", "PINK", nullptr};
inline const char* const gateAdsr[] = {"GATE", "ADSR", nullptr};
inline const char* const monoDuo[] = {"MONO", "DUO", nullptr};
inline const char* const vcfTypeNames[] = {"I 12", "II 24", "III 24", nullptr};

}  // namespace detail

/// @brief Every parameter the host can set, in the order an editor shows them.
///
/// The ranges mirror Engine::applyParam and Engine::setGlobal exactly. The
/// mod-matrix slots are not listed: they are generated from @ref Param::modBase
/// and all share the same three shapes (source, destination, depth).
inline constexpr ParamInfo paramInfoTable[] = {
    // --- VCO 1 --------------------------------------------------------------
    {Param::vco1Tune, "TUNE",    ParamKind::continuous, -12.0f, 12.0f, "st", nullptr, 0.0f},
    {Param::vco1Oct,  "OCT",     ParamKind::continuous,  -2.0f,  2.0f, "",   nullptr, 0.0f},
    {Param::vco1Wave, "WAVE",    ParamKind::choice,       0.0f,  3.0f, "",   detail::waveNames, 0.0f},
    {Param::vco1Mix,  "SAW/PLS", ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::vco1Pw,   "PW",      ParamKind::continuous,   0.05f, 0.95f, "",  nullptr, 0.5f},
    // --- VCO 2 --------------------------------------------------------------
    {Param::vco2Tune, "TUNE",    ParamKind::continuous, -12.0f, 12.0f, "st", nullptr, 0.07f},
    {Param::vco2Oct,  "OCT",     ParamKind::continuous,  -2.0f,  2.0f, "",   nullptr, 0.0f},
    {Param::vco2Wave, "WAVE",    ParamKind::choice,       0.0f,  3.0f, "",   detail::waveNames, 0.0f},
    {Param::vco2Mix,  "SAW/PLS", ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::vco2Pw,   "PW",      ParamKind::continuous,   0.05f, 0.95f, "",  nullptr, 0.5f},
    {Param::vco2Sync, "SYNC",    ParamKind::toggle,       0.0f,  1.0f, "",   detail::offOn, 0.0f},
    {Param::vco2Lfo,  "LFO RNG", ParamKind::toggle,       0.0f,  1.0f, "",   detail::offOn, 0.0f},
    // --- sub, mix, noise, ring ---------------------------------------------
    {Param::subOct,   "SUB OCT", ParamKind::choice,       0.0f,  1.0f, "",   detail::subOctNames, 0.0f},
    {Param::subLevel, "SUB",     ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::mixVco1,  "VCO1",    ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.7f},
    {Param::mixVco2,  "VCO2",    ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::noise,    "NOISE",   ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::noisePink, "COLOUR", ParamKind::choice,       0.0f,  1.0f, "",   detail::pinkNames, 0.0f},
    {Param::ring,     "RING",    ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    // --- filter -------------------------------------------------------------
    {Param::cutoff,   "CUTOFF",  ParamKind::continuous,  20.0f, 18000.0f, "Hz", nullptr, 4000.0f, ParamCurve::exponential},
    {Param::reso,     "RESO",    ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.2f},
    {Param::kbdTrack, "KBD",     ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.5f},
    {Param::hpf,      "HPF",     ParamKind::continuous,   0.0f,  2000.0f, "Hz", nullptr, 0.0f},
    // --- envelopes, voicing -------------------------------------------------
    {Param::vcaAdsr,  "VCA",     ParamKind::choice,       0.0f,  1.0f, "",   detail::gateAdsr, 1.0f},
    {Param::duoMode,  "VOICE",   ParamKind::choice,       0.0f,  1.0f, "",   detail::monoDuo, 0.0f},
    {Param::vcfType,  "VCF TYPE", ParamKind::choice,      0.0f,  2.0f, "",   detail::vcfTypeNames, 1.0f},
    {Param::adsrA,    "ATTACK",  ParamKind::continuous,   0.001f, 4.0f, "s", nullptr, 0.005f, ParamCurve::exponential},
    {Param::adsrD,    "DECAY",   ParamKind::continuous,   0.001f, 4.0f, "s", nullptr, 0.15f, ParamCurve::exponential},
    {Param::adsrS,    "SUSTAIN", ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.7f},
    {Param::adsrR,    "RELEASE", ParamKind::continuous,   0.001f, 6.0f, "s", nullptr, 0.2f, ParamCurve::exponential},
    {Param::arA,      "AR ATK",  ParamKind::continuous,   0.001f, 4.0f, "s", nullptr, 0.005f, ParamCurve::exponential},
    {Param::arR,      "AR REL",  ParamKind::continuous,   0.001f, 6.0f, "s", nullptr, 0.2f, ParamCurve::exponential},
    // --- LFO, sample & hold, retrigger -------------------------------------
    {Param::lfoRate,  "RATE",    ParamKind::continuous,   0.02f, 40.0f, "Hz", nullptr, 5.0f, ParamCurve::exponential},
    {Param::lfoSync,  "SYNC",    ParamKind::choice,       0.0f,  1.0f, "",   detail::freeMidi, 0.0f},
    {Param::lfoDiv,   "DIV",     ParamKind::choice,       0.0f,  5.0f, "",   detail::divNames, 0.0f},
    {Param::lfoWave,  "WAVE",    ParamKind::choice,       0.0f,  4.0f, "",   detail::lfoWaveNames, 0.0f},
    {Param::shSrc,    "S&H SRC", ParamKind::choice,       0.0f,  7.0f, "",   detail::modSrcNames, 2.0f},
    {Param::shClk,    "S&H CLK", ParamKind::choice,       0.0f,  2.0f, "",   detail::shClkNames, 0.0f},
    {Param::shDiv,    "S&H DIV", ParamKind::choice,       0.0f,  5.0f, "",   detail::divNames, 0.0f},
    {Param::shLag,    "LAG",     ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::retrigMode, "RETRIG", ParamKind::choice,      0.0f,  1.0f, "",   detail::noteMidi, 0.0f},
    {Param::retrigDiv,  "RT DIV", ParamKind::choice,      0.0f,  5.0f, "",   detail::divNames, 0.0f},
    // the S&H mixer and the divisions on the 17-step table (see Proto.hpp)
    {Param::shVco1,     "VCO 1",  ParamKind::continuous,  0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::shVco1Sqr,  "WAVE",   ParamKind::choice,      0.0f,  1.0f, "",   detail::sawSqr, 0.0f},
    {Param::shNoise,    "NOISE",  ParamKind::continuous,  0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::shMod,      "MOD",    ParamKind::continuous,  0.0f,  1.0f, "",   nullptr, 1.0f},
    {Param::lfoDivision, "RATE",  ParamKind::choice,      0.0f, 16.0f, "",   detail::divisionNames, 8.0f},
    {Param::shDivision,  "S&H RATE", ParamKind::choice,   0.0f, 16.0f, "",   detail::divisionNames, 2.0f},
    {Param::retrigDivision, "RT RATE", ParamKind::choice, 0.0f, 16.0f, "",   detail::divisionNames, 2.0f},
    // --- drive --------------------------------------------------------------
    {Param::driveModel, "MODEL", ParamKind::choice,       0.0f,  6.0f, "",   detail::driveNames, 0.0f},
    {Param::driveAmt,   "DRIVE", ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::driveTone,  "TONE",  ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.5f},
    {Param::driveLevel, "LEVEL", ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 1.0f},
    // --- output -------------------------------------------------------------
    {Param::outRoute,   "ROUTE", ParamKind::choice,       0.0f,  2.0f, "",   detail::routeNames, 2.0f},
    {Param::outLevel,   "LEVEL", ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.8f},
    {Param::outPan,     "PAN",   ParamKind::continuous,  -1.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::sendChorus, "CHORUS", ParamKind::continuous,  0.0f,  1.0f, "",   nullptr, 0.0f},
    {Param::sendDelay,  "DELAY", ParamKind::continuous,   0.0f,  1.0f, "",   nullptr, 0.0f},
    // --- global -------------------------------------------------------------
    {Param::chorusRate,  "CH RATE",  ParamKind::continuous, 0.05f, 8.0f, "Hz", nullptr, 0.5f, ParamCurve::exponential},
    {Param::chorusDepth, "CH DEPTH", ParamKind::continuous, 0.0f,  1.0f, "",  nullptr, 0.5f},
    {Param::chorusMix,   "CH MIX",   ParamKind::continuous, 0.0f,  1.0f, "",  nullptr, 0.3f},
    {Param::delayTime,   "DL TIME",  ParamKind::continuous, 0.01f, 1.4f, "s", nullptr, 0.3f, ParamCurve::exponential},
    {Param::delayFb,     "DL FB",    ParamKind::continuous, 0.0f,  1.1f, "",  nullptr, 0.35f},
    {Param::delayMix,    "DL MIX",   ParamKind::continuous, 0.0f,  1.0f, "",  nullptr, 0.0f},
    {Param::delayStereo, "DL ST",    ParamKind::toggle,     0.0f,  1.0f, "",  detail::offOn, 1.0f},
    {Param::delayPingpong, "DL PP",  ParamKind::toggle,     0.0f,  1.0f, "",  detail::offOn, 0.0f},
    {Param::master,      "MASTER",   ParamKind::continuous, 0.0f,  1.0f, "",  nullptr, 0.8f},
};

inline constexpr std::size_t paramInfoCount = sizeof paramInfoTable / sizeof paramInfoTable[0];

// The mod-matrix slots are all the same three shapes, so they are described once
// rather than listed per slot. Their @ref ParamInfo::id is the base of the matrix,
// not the slot's own id: nothing reads it, and a lookup goes the other way.
inline constexpr ParamInfo modSrcInfo{Param::modBase, "SRC", ParamKind::choice, 0.0f,
                                      static_cast<float>(static_cast<int>(ModSrc::count) - 1),
                                      "", detail::modSrcNames,
                                      static_cast<float>(static_cast<int>(ModSrc::lfo))};
inline constexpr ParamInfo modDstInfo{Param::modBase, "DST", ParamKind::choice, 0.0f,
                                      static_cast<float>(static_cast<int>(ModDst::count) - 1),
                                      "", detail::modDstNames, 0.0f};
inline constexpr ParamInfo modDepthInfo{Param::modBase, "DEPTH", ParamKind::continuous,
                                        -1.0f, 1.0f, "", nullptr, 0.0f};

/// @brief Look a parameter up.
/// @param id the parameter.
/// @return its metadata, or nullptr if there is none.
inline const ParamInfo* paramInfo(Param id) {
    if (isModParam(id)) {
        switch ((static_cast<int>(id) - static_cast<int>(Param::modBase)) % 3) {
            case 0: return &modSrcInfo;
            case 1: return &modDstInfo;
            default: return &modDepthInfo;
        }
    }
    for (std::size_t i = 0; i < paramInfoCount; i++)
        if (paramInfoTable[i].id == id) return &paramInfoTable[i];
    return nullptr;
}

/// @brief Scale a 0..65535 wire value to the parameter's own units.
inline float paramToValue(const ParamInfo& info, std::uint16_t raw) {
    if (info.kind == ParamKind::continuous) {
        const float t = static_cast<float>(raw) / 65535.0f;
        if (info.curve == ParamCurve::exponential)
            return info.min * std::pow(info.max / info.min, t);
        return info.min + t * (info.max - info.min);
    }
    if (info.kind == ParamKind::toggle) return raw > 32767 ? 1.0f : 0.0f;
    return static_cast<float>(choiceOf(raw, static_cast<int>(info.max) + 1));  // same band split
}

/// @brief The wire value that asks for @p value in the parameter's own units.
inline std::uint16_t paramFromValue(const ParamInfo& info, float value) {
    if (info.kind == ParamKind::continuous) {
        const float span = info.max - info.min;
        float t;
        if (info.curve == ParamCurve::exponential)
            t = value > 0.0f ? std::log(value / info.min) / std::log(info.max / info.min) : 0.0f;
        else
            t = span != 0.0f ? (value - info.min) / span : 0.0f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        return static_cast<std::uint16_t>(t * 65535.0f + 0.5f);
    }
    if (info.kind == ParamKind::toggle) return value >= 0.5f ? 65535 : 0;
    // choice: aim at the middle of the band so rounding cannot land next door
    const int count = static_cast<int>(info.max) + 1;
    int band = static_cast<int>(value + 0.5f);
    if (band < 0) band = 0;
    if (band >= count) band = count - 1;
    const float mid = (static_cast<float>(band) + 0.5f) / static_cast<float>(count);
    return static_cast<std::uint16_t>(mid * 65535.0f);
}

/// @brief How many divisions @ref detail::divisionNames has.
inline constexpr int divisionCount = 17;
/// @brief 24-ppqn MIDI-clock pulses in each division, in @ref detail::divisionNames order.
inline constexpr std::uint16_t divisionPulses[divisionCount] = {384, 192, 96, 72, 64, 48, 36, 32, 24, 18, 16, 12, 9, 8, 6, 4, 3};
/// @brief The pulses a whole number of every division fits in: the synced clock's cycle.
inline constexpr std::uint32_t divisionCycle = 1152;

/// @brief Where an old LFO DIV (0..5) lands on the table. It ran (div + 1) cycles a quarter
///        note, whatever its labels said, so 0 is a quarter, 1 an eighth, 2 an eighth triplet...
inline constexpr int legacyLfoDivision(int div)
{
    constexpr int map[6] = {8, 11, 13, 14, 15, 15};
    return map[div < 0 ? 0 : div > 5 ? 5 : div];
}
/// @brief Where an old S&H or RT DIV (0..5: 1/1 .. 1/32) lands on the table.
inline constexpr int legacyDivision(int div)
{
    constexpr int map[6] = {2, 5, 8, 11, 14, 16};
    return map[div < 0 ? 0 : div > 5 ? 5 : div];
}

}  // namespace odyssey
