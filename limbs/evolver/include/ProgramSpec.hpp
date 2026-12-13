/// @file
/// @brief The Evolver's 128 program parameters as the manual (v3.2a) gives them:
///        name, range, default and how each value reads.
///
/// One table for both sides of the cable: the firmware decodes a parameter
/// message with it, and the core's EVO panel draws, sends and shows values
/// with it. It is plain constants and inline code with no SDK in it, so the
/// core build includes it straight from here, as it does the odyssey headers.
///
/// A parameter crosses MIDI as the manual's Program Parameter SysEx message,
/// `F0 01 20 01 01 <number> <value LS nibble> <value MS nibble> F7` - the
/// Evolver has no NRPN. Values are the hardware's raw numbers (a bipolar
/// amount is 0 - 198 for -99 .. +99), so a program poured out of a real
/// Evolver means the same thing here.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace evolver::spec {

/// @brief How a parameter's raw value reads.
enum class Kind : std::uint8_t {
    plain,        ///< the number as it is
    bipolar,      ///< 0 - 198 for -99 .. +99
    fine,         ///< 0 - 100 for -50 .. +50 cents
    note,         ///< semitones from C0, read as a note name
    analogShape,  ///< 0 saw, 1 triangle, 2 saw/triangle, 3 - 102 pulse width 0 - 99
    waveshape,    ///< 0 - 127, the Prophet VS shapes 1 - 128
    pan,          ///< 0 - 6: stereo 1-3, mono, reverse 1-3
    lfoFreq,      ///< 0 - 150 free, 151 - 160 synced to the sequencer
    lfoShape,
    lfoAmount,    ///< 0 - 100, 101 - 200 the same with key sync
    destination,  ///< the modulation destination table, 0 - 68
    seqDest,      ///< ... with the sequencer-only destinations, 0 - 75
    source,       ///< the modulation source table, 0 - 24
    trigger,
    keyOff,       ///< 0 notes ignored, 1 - 73 for -36 .. +36
    inputMode,
    glide,        ///< 0 - 100, 101 - 199 fingered, 200 oscillator off MIDI
    placed,       ///< 0 - 99 on the output, 100 - 199 on the input (highpass, distortion)
    onOff,
    poles,
    envShape,
    keyMode,
    clockDivide,
    delayTime,    ///< 0 - 150 free, 151 - 166 synced
    shapeMod,     ///< 0 off, 1 - 4 a sequence
};

/// @brief One program parameter.
struct Param {
    const char* name;     ///< as the manual lists it, for the display
    const char* label;    ///< as the panel prints it under the knob
    std::uint8_t min;
    std::uint8_t max;
    std::uint8_t def;     ///< the basic program's value
    Kind kind;
};

inline constexpr int paramCount = 128;

// clang-format off
inline constexpr Param params[paramCount] = {
    {"Osc 1 Frequency",      "Frequency",  0, 120,  36, Kind::note},
    {"Osc 1 Fine Tune",      "Fine",       0, 100,  50, Kind::fine},
    {"Osc 1 Shape",          "Shape/PW",   0, 102,   0, Kind::analogShape},
    {"Osc 1 Level",          "Level",      0, 100,  50, Kind::plain},
    {"Osc 2 Frequency",      "Frequency",  0, 120,  36, Kind::note},
    {"Osc 2 Fine Tune",      "Fine",       0, 100,  50, Kind::fine},
    {"Osc 2 Shape",          "Shape/PW",   0, 102,   0, Kind::analogShape},
    {"Osc 2 Level",          "Level",      0, 100,  50, Kind::plain},
    {"Osc 3 Frequency",      "Frequency",  0, 120,  36, Kind::note},
    {"Osc 3 Fine Tune",      "Fine",       0, 100,  50, Kind::fine},
    {"Osc 3 Shape",          "Shape",      0, 127,   0, Kind::waveshape},
    {"Osc 3 Level",          "Level",      0, 100,   0, Kind::plain},
    {"Osc 4 Frequency",      "Frequency",  0, 120,  36, Kind::note},
    {"Osc 4 Fine Tune",      "Fine",       0, 100,  50, Kind::fine},
    {"Osc 4 Shape",          "Shape",      0, 127,   0, Kind::waveshape},
    {"Osc 4 Level",          "Level",      0, 100,   0, Kind::plain},
    {"Filter Frequency",     "Frequency",  0, 164, 100, Kind::plain},
    {"Filter Env Amount",    "Env Amount", 0, 198,  99, Kind::bipolar},
    {"Filter Env Attack",    "Attack",     0, 110,   0, Kind::plain},
    {"Filter Env Decay",     "Decay",      0, 110,  50, Kind::plain},
    {"Filter Env Sustain",   "Sustain",    0, 100,  50, Kind::plain},
    {"Filter Env Release",   "Release",    0, 110,  30, Kind::plain},
    {"Resonance",            "Resonance",  0, 100,   0, Kind::plain},
    {"Filter Key Amount",    "Key Amount", 0, 100,   0, Kind::plain},
    {"VCA Level",            "VCA Level",  0, 100,   0, Kind::plain},
    {"VCA Env Amount",       "Env Amount", 0, 100, 100, Kind::plain},
    {"VCA Env Attack",       "Attack",     0, 110,   0, Kind::plain},
    {"VCA Env Decay",        "Decay",      0, 110,  50, Kind::plain},
    {"VCA Env Sustain",      "Sustain",    0, 100,  70, Kind::plain},
    {"VCA Env Release",      "Release",    0, 110,  30, Kind::plain},
    {"Output Pan",           "Out Spread", 0,   6,   0, Kind::pan},
    {"Voice Volume",         "Volume",     0, 100,  80, Kind::plain},
    {"Feedback Frequency",   "Frequency",  0,  48,   0, Kind::plain},
    {"Feedback Amount",      "Level",      0, 100,   0, Kind::plain},
    {"Grunge",               "Grunge",     0,   1,   0, Kind::onOff},
    {"Delay 1 Time",         "Time",       0, 166,  50, Kind::delayTime},
    {"Delay 1 Level",        "Amount",     0, 100,   0, Kind::plain},
    {"Delay Feedback 1",     "Feedback 1", 0, 100,   0, Kind::plain},
    {"Delay Feedback 2",     "Feedback 2", 0, 100,   0, Kind::plain},
    {"Output Hack",          "Amount",     0,  14,   0, Kind::plain},
    {"LFO 1 Frequency",      "Frequency",  0, 160,  50, Kind::lfoFreq},
    {"LFO 1 Shape",          "Shape",      0,   4,   0, Kind::lfoShape},
    {"LFO 1 Amount",         "Amount",     0, 200,   0, Kind::lfoAmount},
    {"LFO 1 Destination",    "Destination",0,  68,   0, Kind::destination},
    {"LFO 2 Frequency",      "Frequency",  0, 160,  50, Kind::lfoFreq},
    {"LFO 2 Shape",          "Shape",      0,   4,   0, Kind::lfoShape},
    {"LFO 2 Amount",         "Amount",     0, 200,   0, Kind::lfoAmount},
    {"LFO 2 Destination",    "Destination",0,  68,   0, Kind::destination},
    {"Env 3 Amount",         "Amount",     0, 198,  99, Kind::bipolar},
    {"Env 3 Destination",    "Destination",0,  68,   0, Kind::destination},
    {"Env 3 Attack",         "Attack",     0, 110,   0, Kind::plain},
    {"Env 3 Decay",          "Decay",      0, 110,  50, Kind::plain},
    {"Env 3 Sustain",        "Sustain",    0, 100,  50, Kind::plain},
    {"Env 3 Release",        "Release",    0, 110,  30, Kind::plain},
    {"Trigger Select",       "Trigger",    0,  13,   0, Kind::trigger},
    {"Key Off / Transpose",  "Key Off/Xpose", 0, 73, 37, Kind::keyOff},
    {"Seq 1 Destination",    "Seq 1 Dest", 0,  75,   0, Kind::seqDest},
    {"Seq 2 Destination",    "Seq 2 Dest", 0,  75,   0, Kind::seqDest},
    {"Seq 3 Destination",    "Seq 3 Dest", 0,  75,   0, Kind::seqDest},
    {"Seq 4 Destination",    "Seq 4 Dest", 0,  75,   0, Kind::seqDest},
    {"Noise Volume",         "Level",      0, 100,   0, Kind::plain},
    {"Ext In Volume",        "Level",      0, 100,   0, Kind::plain},
    {"Ext In Mode",          "Input Mode", 0,   3,   0, Kind::inputMode},
    {"Input Hack",           "Input Hack", 0,  14,   0, Kind::plain},
    {"Osc 1 Glide",          "Glide",      0, 200,   0, Kind::glide},
    {"Sync 2->1",            "Sync 2->1",  0,   1,   0, Kind::onOff},
    {"Program Tempo",        "BPM",       30, 250, 120, Kind::plain},
    {"Program Clock Divide", "Clock Divide", 0, 12,  6, Kind::clockDivide},
    {"Osc 2 Glide",          "Glide",      0, 200,   0, Kind::glide},
    {"Osc Slop",             "Osc Slop",   0,   5,   0, Kind::plain},
    {"Pitch Wheel Range",    "PW Range",   0,  12,   2, Kind::plain},
    {"Key Mode",             "Key Mode",   0,   5,   4, Kind::keyMode},
    {"Osc 3 Glide",          "Glide",      0, 200,   0, Kind::glide},
    {"FM 4 -> 3",            "FM",         0, 100,   0, Kind::plain},
    {"Shape Mod Osc 3",      "Shape Mod",  0,   4,   0, Kind::shapeMod},
    {"Ring Mod 4 -> 3",      "Ring Mod",   0, 100,   0, Kind::plain},
    {"Osc 4 Glide",          "Glide",      0, 200,   0, Kind::glide},
    {"FM 3 -> 4",            "FM",         0, 100,   0, Kind::plain},
    {"Shape Mod Osc 4",      "Shape Mod",  0,   4,   0, Kind::shapeMod},
    {"Ring Mod 3 -> 4",      "Ring Mod",   0, 100,   0, Kind::plain},
    {"2/4 Pole",             "4 Pole",     0,   1,   1, Kind::poles},
    {"Filter Velocity",      "Velocity",   0, 100,   0, Kind::plain},
    {"Filter Audio Mod",     "Audio Mod",  0, 100,   0, Kind::plain},
    {"Filter L/R Split",     "L/R Split",  0, 100,   0, Kind::plain},
    {"Highpass Filter",      "Frequency",  0, 199,   0, Kind::placed},
    {"Mod 1 Source",         "Mod Source", 0,  24,   0, Kind::source},
    {"Mod 1 Amount",         "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Mod 1 Destination",    "Mod Dest",   0,  68,   0, Kind::destination},
    {"Env Shape",            "Env Shape",  0,   1,   0, Kind::envShape},
    {"VCA Velocity",         "Velocity",   0, 100,   0, Kind::plain},
    {"Mod 2 Source",         "Mod Source", 0,  24,   0, Kind::source},
    {"Mod 2 Amount",         "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Mod 2 Destination",    "Mod Dest",   0,  68,   0, Kind::destination},
    {"Mod 3 Source",         "Mod Source", 0,  24,   0, Kind::source},
    {"Mod 3 Amount",         "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Mod 3 Destination",    "Mod Dest",   0,  68,   0, Kind::destination},
    {"Mod 4 Source",         "Mod Source", 0,  24,   0, Kind::source},
    {"Mod 4 Amount",         "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Mod 4 Destination",    "Mod Dest",   0,  68,   0, Kind::destination},
    {"Delay 2 Time",         "Time",       0, 166,  50, Kind::delayTime},
    {"Delay 2 Level",        "Amount",     0, 100,   0, Kind::plain},
    {"Delay 3 Time",         "Time",       0, 166,  50, Kind::delayTime},
    {"Delay 3 Level",        "Amount",     0, 100,   0, Kind::plain},
    {"Distortion",           "Amount",     0, 199,   0, Kind::placed},
    {"LFO 3 Frequency",      "Frequency",  0, 160,  50, Kind::lfoFreq},
    {"LFO 3 Shape",          "Shape",      0,   4,   0, Kind::lfoShape},
    {"LFO 3 Amount",         "Amount",     0, 200,   0, Kind::lfoAmount},
    {"LFO 3 Destination",    "Destination",0,  68,   0, Kind::destination},
    {"LFO 4 Frequency",      "Frequency",  0, 160,  50, Kind::lfoFreq},
    {"LFO 4 Shape",          "Shape",      0,   4,   0, Kind::lfoShape},
    {"LFO 4 Amount",         "Amount",     0, 200,   0, Kind::lfoAmount},
    {"LFO 4 Destination",    "Destination",0,  68,   0, Kind::destination},
    {"Env 3 Delay",          "Delay",      0, 100,   0, Kind::plain},
    {"Env 3 Velocity",       "Velocity",   0, 100,   0, Kind::plain},
    {"In Peak Amount",       "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"In Peak Destination",  "Mod Dest",   0,  68,   0, Kind::destination},
    {"In Env Follower Amt",  "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"In Env Follower Dest", "Mod Dest",   0,  68,   0, Kind::destination},
    {"Velocity Amount",      "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Velocity Destination", "Mod Dest",   0,  68,   0, Kind::destination},
    {"Mod Wheel Amount",     "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Mod Wheel Destination","Mod Dest",   0,  68,   0, Kind::destination},
    {"Pressure Amount",      "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Pressure Destination", "Mod Dest",   0,  68,   0, Kind::destination},
    {"Breath Amount",        "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Breath Destination",   "Mod Dest",   0,  68,   0, Kind::destination},
    {"Foot Ctrl Amount",     "Mod Amount", 0, 198,  99, Kind::bipolar},
    {"Foot Ctrl Destination","Mod Dest",   0,  68,   0, Kind::destination},
};
// clang-format on

/// @brief The modulation destinations, 0 - 75 (69 - 75 for the sequencer only).
inline const char* destinationName(int d) {
    static constexpr const char* names[] = {
        "Off", "Osc1 Freq", "Osc2 Freq", "Osc3 Freq", "Osc4 Freq", "OscAll Freq", "Osc1 Level", "Osc2 Level", "Osc3 Level",
        "Osc4 Level", "OscAll Lev", "Noise", "Ext In", "Osc1 PW", "Osc2 PW", "OscAll PW", "FM 4>3", "FM 3>4", "Ring 4>3",
        "Ring 3>4", "Filter", "Flt Split", "Resonance", "Highpass", "VCA", "Pan", "Fdbk Freq", "Fdbk Amt", "Dly1 Time",
        "Dly2 Time", "Dly3 Time", "DlyAll Time", "Dly1 Amt", "Dly2 Amt", "Dly3 Amt", "DlyAll Amt", "Dly Fdbk1",
        "Dly Fdbk2", "LFO1 Freq", "LFO2 Freq", "LFO3 Freq", "LFO4 Freq", "LFOAll Frq", "LFO1 Amt", "LFO2 Amt", "LFO3 Amt",
        "LFO4 Amt", "LFOAll Amt", "Env1 Amt", "Env2 Amt", "Env3 Amt", "EnvAll Amt", "Env1 Att", "Env2 Att", "Env3 Att",
        "EnvAll Att", "Env1 Dec", "Env2 Dec", "Env3 Dec", "EnvAll Dec", "Env1 Rel", "Env2 Rel", "Env3 Rel", "EnvAll Rel",
        "Flt1 Freq", "Flt2 Freq", "Flt1 Res", "Flt2 Res", "Distortion", "Tempo", "MIDI Note", "MIDI Vel", "MIDI ModWh",
        "MIDI Press", "MIDI Breath", "MIDI Foot",
    };
    return d >= 0 && d < static_cast<int>(sizeof names / sizeof names[0]) ? names[d] : "?";
}

/// @brief The modulation sources, 0 - 24.
inline const char* sourceName(int s) {
    static constexpr const char* names[] = {
        "Off", "Seq 1", "Seq 2", "Seq 3", "Seq 4", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Filt Env", "Amp Env",
        "Env 3", "In Peak", "In Follow", "Pitch Bend", "Mod Wheel", "Pressure", "Breath", "Foot", "Velocity",
        "Note", "Expression", "Noise", "Osc 3", "Osc 4",
    };
    return s >= 0 && s < static_cast<int>(sizeof names / sizeof names[0]) ? names[s] : "?";
}

/// @brief The value of parameter @p number as the Evolver's display would show it.
/// @return @p out.
inline char* format(int number, int value, char* out, std::size_t size) {
    if (number < 0 || number >= paramCount) {
        std::snprintf(out, size, "%d", value);
        return out;
    }
    static constexpr const char* noteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static constexpr const char* lfoShapes[5] = {"Tri", "RevSaw", "Saw", "Square", "Random"};
    static constexpr const char* lfoSync[10] = {"Seq/32", "Seq/16", "Seq/8", "Seq/4", "Seq/2", "1/step", "2/step", "4/step", "8/step", "16/step"};
    static constexpr const char* pans[7] = {"St1", "St2", "St3", "Mono", "Rs1", "Rs2", "Rs3"};
    static constexpr const char* triggers[14] = {"All",      "Seq",     "MIDI",     "MIDI Rst",  "Combo",   "Combo Rst", "Ext Env",
                                                 "Ext EnvR", "Ext Seq", "Ext SeqR", "Seq 1x",    "Seq 1xR", "Ext 1x",    "Key 1x"};
    static constexpr const char* inputModes[4] = {"Stereo", "Left", "Right", "L aud R ctl"};
    static constexpr const char* keyModes[6] = {"Low", "Low Rtrg", "High", "High Rtrg", "Last", "Last Rtrg"};
    static constexpr const char* clockDivs[13] = {"2n", "4n", "8n", "8H", "8s", "8t", "16n", "16H", "16s", "16t", "32n", "32t", "64t"};
    const Param& p = params[number];
    const int v = value < p.min ? p.min : (value > p.max ? p.max : value);
    switch (p.kind) {
        case Kind::bipolar: std::snprintf(out, size, "%+d", v - 99); break;
        case Kind::fine: std::snprintf(out, size, "%+dc", v - 50); break;
        case Kind::note: std::snprintf(out, size, "%s%d", noteNames[v % 12], v / 12); break;
        case Kind::analogShape:
            if (v == 0) std::snprintf(out, size, "Saw");
            else if (v == 1) std::snprintf(out, size, "Tri");
            else if (v == 2) std::snprintf(out, size, "Saw/Tri");
            else std::snprintf(out, size, "Pls %d", v - 3);
            break;
        case Kind::waveshape: std::snprintf(out, size, "Wave %d", v + 1); break;
        case Kind::pan: std::snprintf(out, size, "%s", pans[v]); break;
        case Kind::lfoFreq:
            if (v <= 150) std::snprintf(out, size, "%d", v);
            else std::snprintf(out, size, "%s", lfoSync[v - 151]);
            break;
        case Kind::lfoShape: std::snprintf(out, size, "%s", lfoShapes[v]); break;
        case Kind::lfoAmount:
            if (v <= 100) std::snprintf(out, size, "%d", v);
            else std::snprintf(out, size, "%d Sync", v - 100);
            break;
        case Kind::destination:
        case Kind::seqDest: std::snprintf(out, size, "%s", destinationName(v)); break;
        case Kind::source: std::snprintf(out, size, "%s", sourceName(v)); break;
        case Kind::trigger: std::snprintf(out, size, "%s", triggers[v]); break;
        case Kind::keyOff:
            if (v == 0) std::snprintf(out, size, "Off");
            else std::snprintf(out, size, "%+d", v - 37);
            break;
        case Kind::inputMode: std::snprintf(out, size, "%s", inputModes[v]); break;
        case Kind::glide:
            if (v <= 100) std::snprintf(out, size, "%d", v);
            else if (v < 200) std::snprintf(out, size, "Fing %d", v - 100);
            else std::snprintf(out, size, "Osc Off");
            break;
        case Kind::placed:
            if (v < 100) std::snprintf(out, size, "Out %d", v);
            else std::snprintf(out, size, "In %d", v - 100);
            break;
        case Kind::onOff: std::snprintf(out, size, "%s", v ? "On" : "Off"); break;
        case Kind::poles: std::snprintf(out, size, "%s", v ? "4 Pole" : "2 Pole"); break;
        case Kind::envShape: std::snprintf(out, size, "%s", v ? "Linear" : "Expo"); break;
        case Kind::keyMode: std::snprintf(out, size, "%s", keyModes[v]); break;
        case Kind::clockDivide: std::snprintf(out, size, "%s", clockDivs[v]); break;
        case Kind::delayTime:
            if (v <= 150) std::snprintf(out, size, "%d", v);
            else std::snprintf(out, size, "Sync %d", v - 150);
            break;
        case Kind::shapeMod:
            if (v == 0) std::snprintf(out, size, "Off");
            else std::snprintf(out, size, "Seq %d", v);
            break;
        default: std::snprintf(out, size, "%d", v); break;
    }
    return out;
}

}  // namespace evolver::spec
