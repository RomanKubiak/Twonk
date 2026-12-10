/// @file
/// @brief The mixer's parameters: what each one is, its range and its default. Shared by the
///        firmware and the core's mixer page, so both read a value the same way.
///
/// A parameter is addressed by a target (an input channel, a bus, the master, an output) and
/// an index within it, and travels as a 14-bit number (0 - 16383) that @ref toValue maps onto
/// its range: straight, logarithmic (frequencies, times), on/off, or a choice.
#pragma once

#include <cmath>
#include <cstdint>

namespace gmix {

inline constexpr int analogCount = 16;   ///< the analogue inputs and outputs: two 8x8 boards (one: 1 - 8 only)
inline constexpr int usbCount = 16;      ///< the USB audio channels each way (to and from the core)
/// The channel strips: analogue inputs 1 - 16, then the core's USB channels 1 - 16 (strip 16 + n).
inline constexpr int stripCount = analogCount + usbCount;
/// The outputs: analogue 1 - 16, then the USB channels to the core (output 16 + n).
inline constexpr int outputCount = analogCount + usbCount;
inline constexpr int sendCount = 4;      ///< delay, reverb, aux 1, aux 2

enum class Curve : std::uint8_t { linear, log, toggle, choice };

struct ParamSpec {
    const char* name;    ///< short, upper case, for the screen
    float min, max, def;
    Curve curve;
    const char* unit;    ///< "dB", "Hz", "ms", "" ...
};

// --- targets -------------------------------------------------------------------------------
inline constexpr std::uint8_t targetInput = 0x00;    ///< + strip 0 - 31 (16 - 31: the USB channels)
inline constexpr std::uint8_t targetDelay = 0x20;
inline constexpr std::uint8_t targetReverb = 0x21;
inline constexpr std::uint8_t targetMaster = 0x22;
inline constexpr std::uint8_t targetOutput = 0x30;   ///< + output 0 - 31 (16 - 31: to the core over USB)

// --- an input channel ----------------------------------------------------------------------
enum InputParam : std::uint8_t {
    inGain, inPan, inMute, inSolo, inInvert, inPga,
    inEqOn, inLowGain, inLowFreq, inMidGain, inMidFreq, inMidQ, inHighGain, inHighFreq,
    inCompOn, inThreshold, inRatio, inAttack, inRelease, inMakeup,
    inSendDelay, inSendReverb, inSendAux1, inSendAux2, inSendsPre,
    inputParamCount
};
inline constexpr ParamSpec inputParams[inputParamCount] = {
    {"GAIN", -60.0f, 12.0f, 0.0f, Curve::linear, "dB"},     // -60: off
    {"PAN", -1.0f, 1.0f, 0.0f, Curve::linear, ""},
    {"MUTE", 0, 1, 0, Curve::toggle, ""},
    {"SOLO", 0, 1, 0, Curve::toggle, ""},
    {"INVERT", 0, 1, 0, Curve::toggle, ""},
    {"PGA", 0.0f, 59.5f, 0.0f, Curve::linear, "dB"},        // the codec's input gain, in hardware
    {"EQ", 0, 1, 0, Curve::toggle, ""},
    {"LOW", -15.0f, 15.0f, 0.0f, Curve::linear, "dB"},
    {"LOW FREQ", 30.0f, 500.0f, 100.0f, Curve::log, "Hz"},
    {"MID", -15.0f, 15.0f, 0.0f, Curve::linear, "dB"},
    {"MID FREQ", 150.0f, 8000.0f, 1000.0f, Curve::log, "Hz"},
    {"MID Q", 0.3f, 6.0f, 0.7f, Curve::log, ""},
    {"HIGH", -15.0f, 15.0f, 0.0f, Curve::linear, "dB"},
    {"HIGH FREQ", 1500.0f, 16000.0f, 8000.0f, Curve::log, "Hz"},
    {"COMP", 0, 1, 0, Curve::toggle, ""},
    {"THRESH", -60.0f, 0.0f, -18.0f, Curve::linear, "dB"},
    {"RATIO", 1.0f, 20.0f, 3.0f, Curve::log, ":1"},
    {"ATTACK", 0.1f, 100.0f, 10.0f, Curve::log, "ms"},
    {"RELEASE", 10.0f, 2000.0f, 150.0f, Curve::log, "ms"},
    {"MAKEUP", 0.0f, 24.0f, 0.0f, Curve::linear, "dB"},
    {"DELAY", -60.0f, 0.0f, -60.0f, Curve::linear, "dB"},   // sends: -60 is off
    {"REVERB", -60.0f, 0.0f, -60.0f, Curve::linear, "dB"},
    {"AUX 1", -60.0f, 0.0f, -60.0f, Curve::linear, "dB"},
    {"AUX 2", -60.0f, 0.0f, -60.0f, Curve::linear, "dB"},
    {"PRE", 0, 1, 0, Curve::toggle, ""},                     // sends before the fader
};

// --- the delay bus -------------------------------------------------------------------------
enum DelayParam : std::uint8_t { dlTimeL, dlTimeR, dlFeedback, dlDamp, dlPingPong, dlReturn, dlToReverb, delayParamCount };
inline constexpr ParamSpec delayParams[delayParamCount] = {
    {"TIME L", 1.0f, 10000.0f, 375.0f, Curve::log, "ms"},
    {"TIME R", 1.0f, 10000.0f, 500.0f, Curve::log, "ms"},
    {"FEEDBACK", 0.0f, 0.95f, 0.35f, Curve::linear, ""},
    {"DAMP", 500.0f, 20000.0f, 6000.0f, Curve::log, "Hz"},
    {"PING PONG", 0, 1, 0, Curve::toggle, ""},
    {"RETURN", -60.0f, 6.0f, 0.0f, Curve::linear, "dB"},
    {"TO REVERB", -60.0f, 0.0f, -60.0f, Curve::linear, "dB"},
};

// --- the reverb bus ------------------------------------------------------------------------
enum ReverbParam : std::uint8_t { rvSize, rvDecay, rvDamp, rvPredelay, rvWidth, rvReturn, reverbParamCount };
inline constexpr ParamSpec reverbParams[reverbParamCount] = {
    {"SIZE", 0.3f, 1.0f, 0.8f, Curve::linear, ""},
    {"DECAY", 0.2f, 20.0f, 2.5f, Curve::log, "s"},
    {"DAMP", 1000.0f, 20000.0f, 7000.0f, Curve::log, "Hz"},
    {"PREDELAY", 0.0f, 100.0f, 12.0f, Curve::linear, "ms"},
    {"WIDTH", 0.0f, 1.0f, 1.0f, Curve::linear, ""},
    {"RETURN", -60.0f, 6.0f, 0.0f, Curve::linear, "dB"},
};

// --- the master ----------------------------------------------------------------------------
enum MasterParam : std::uint8_t { msGain, msAux1, msAux2, masterParamCount };
inline constexpr ParamSpec masterParams[masterParamCount] = {
    {"MAIN", -60.0f, 12.0f, 0.0f, Curve::linear, "dB"},
    {"AUX 1", -60.0f, 12.0f, 0.0f, Curve::linear, "dB"},
    {"AUX 2", -60.0f, 12.0f, 0.0f, Curve::linear, "dB"},
};

// --- an output: what it plays --------------------------------------------------------------
/// Sources: the fixed ones, then each strip as it comes in (untouched: what an audio interface
/// records), each strip before its fader (after the invert, EQ and compressor), and each strip
/// after its fader (and mute).
enum Source : std::uint8_t {
    srcOff, srcMainL, srcMainR, srcAux1, srcAux2, srcDelayL, srcDelayR, srcReverbL, srcReverbR,
    srcRaw,                                 ///< + strip: as it comes in
    srcDirect = srcRaw + stripCount,        ///< + strip: before the fader
    srcPost = srcDirect + stripCount,       ///< + strip: after the fader
    sourceCount = srcPost + stripCount
};
enum OutputParam : std::uint8_t { outSource, outGain, outputParamCount };
inline constexpr ParamSpec outputParams[outputParamCount] = {
    {"SOURCE", 0, sourceCount - 1, srcOff, Curve::choice, ""},
    {"LEVEL", -60.0f, 12.0f, 0.0f, Curve::linear, "dB"},
};
/// What each output plays until told otherwise. Analogue: the main mix, the two aux sends for
/// outboard effects, the two returns, then inputs 1 - 8 before their faders as stems. To the
/// core over USB: analogue inputs 1 - 16 as they come in (the audio interface).
inline constexpr std::uint8_t defaultSource[outputCount] = {
    srcMainL, srcMainR, srcAux1, srcAux2, srcReverbL, srcReverbR, srcDelayL, srcDelayR,
    srcDirect + 0, srcDirect + 1, srcDirect + 2, srcDirect + 3,
    srcDirect + 4, srcDirect + 5, srcDirect + 6, srcDirect + 7,
    srcRaw + 0, srcRaw + 1, srcRaw + 2, srcRaw + 3, srcRaw + 4, srcRaw + 5, srcRaw + 6, srcRaw + 7,
    srcRaw + 8, srcRaw + 9, srcRaw + 10, srcRaw + 11, srcRaw + 12, srcRaw + 13, srcRaw + 14, srcRaw + 15,
};

/// @brief Strip @p strip's default for @p p: the spec's, except that the core's USB channels
///        come in as stereo pairs (odd ones left, even ones right) and have no PGA to set.
inline float stripDefault(int strip, std::uint8_t p)
{
    if (strip >= analogCount && p == 1 /* inPan */) return (strip - analogCount) % 2 == 0 ? -1.0f : 1.0f;
    return inputParams[p].def;
}

/// @brief The spec of parameter @p index of @p target, or nullptr if there is none.
inline const ParamSpec* spec(std::uint8_t target, std::uint8_t index)
{
    if (target < targetInput + stripCount) return index < inputParamCount ? &inputParams[index] : nullptr;
    if (target == targetDelay) return index < delayParamCount ? &delayParams[index] : nullptr;
    if (target == targetReverb) return index < reverbParamCount ? &reverbParams[index] : nullptr;
    if (target == targetMaster) return index < masterParamCount ? &masterParams[index] : nullptr;
    if (target >= targetOutput && target < targetOutput + outputCount) return index < outputParamCount ? &outputParams[index] : nullptr;
    return nullptr;
}

inline constexpr int rawMax = 16383;

/// @brief A 14-bit number onto @p s's range.
inline float toValue(const ParamSpec& s, int raw)
{
    const float t = static_cast<float>(raw < 0 ? 0 : (raw > rawMax ? rawMax : raw)) / rawMax;
    switch (s.curve) {
        case Curve::toggle: return raw >= 8192 ? 1.0f : 0.0f;
        case Curve::choice: return std::round(s.min + t * (s.max - s.min));
        case Curve::log: return s.min * std::pow(s.max / s.min, t);
        default: {
            // zero (0 dB, the pan's centre) is never a whole step on a range like -60 .. +12:
            // what is within half a step of it is it
            const float v = s.min + t * (s.max - s.min), half = 0.5f * (s.max - s.min) / rawMax;
            return (s.min < 0.0f && s.max > 0.0f && v > -half && v < half) ? 0.0f : v;
        }
    }
}

/// @brief A value back to the 14-bit number nearest it.
inline int toRaw(const ParamSpec& s, float v)
{
    v = v < s.min ? s.min : (v > s.max ? s.max : v);
    float t = 0.0f;
    switch (s.curve) {
        case Curve::toggle: return v >= 0.5f ? rawMax : 0;
        case Curve::log: t = std::log(v / s.min) / std::log(s.max / s.min); break;
        default: t = s.max > s.min ? (v - s.min) / (s.max - s.min) : 0.0f; break;
    }
    return static_cast<int>(std::lround(t * rawMax));
}

/// @brief dB to a gain, with the bottom of every level range (-60) meaning silence.
inline float dbToGain(float db) { return db <= -59.99f ? 0.0f : std::pow(10.0f, db * 0.05f); }

}  // namespace gmix
