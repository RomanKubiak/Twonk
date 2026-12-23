#pragma once

/// @file Controls.hpp
/// @brief The JD-990's patch as the cell's values: where each is in the patch record (486 bytes: what is
///        common to it, then its four tones), how far it goes and how it is written.
///
/// The first 64 of the cell's values are the ones Twonk can modulate, so they are picked and stand first:
/// four of the cell's own, twelve of the patch's effects, and twelve of each tone.
#include <array>
#include <cstddef>
#include <string_view>

#include "Texts.hpp"

namespace jd {

constexpr int patchSize = 0x1E6;     ///< The record: @ref commonSize, then four of @ref toneSize.
constexpr int commonSize = 0x76, toneSize = 0x5C, tones = 4;
constexpr int patches = 192;         ///< INTERNAL, PRESET A and PRESET B, 64 each.

enum class Show { number, list, wave, signed50, signed48, signed12, signed10 };
/// @brief One value: its byte in the common block, or in a tone; two bytes (high, low: seven bits each) when max > 127.
struct Control {
    const char* id;
    const char* label;
    const char* group;
    int at;
    int max;
    Show show;
    Text text{nullptr, 0};
    constexpr int bytes() const { return max > 127 ? 2 : 1; }
};
/// @brief Which velocities play a tone: all, or those on one side of its point, faded over its width.
inline constexpr const char* velocityRangeNames[] = {"ALL", "LOWER", "UPPER"};
inline constexpr Text velocityRange{velocityRangeNames, 3};
constexpr Control number(const char* id, const char* label, const char* group, int at, int max, Show show = Show::number) { return {id, label, group, at, max, show}; }
constexpr Control list(const char* id, const char* label, const char* group, int at, const Text& text) { return {id, label, group, at, text.count - 1, Show::list, text}; }

/// @brief What the four tones share. The first @ref commonFirst can be modulated.
constexpr int commonFirst = 12;
inline constexpr Control common[] = {
    number("fx.balance", "FX BALANCE", "GROUP B", 62, 100),
    number("dst.drive", "DRIVE", "DISTORTION", 75, 100),
    list("pha.manual", "MANUAL", "PHASER", 77, Text{phaserManualNames, 100}),
    list("pha.rate", "RATE", "PHASER", 78, fxRateHz),
    number("pha.mix", "MIX", "PHASER", 81, 100),
    list("cho.rate", "RATE", "CHORUS", 95, fxRateHz),
    number("cho.depth", "DEPTH", "CHORUS", 96, 100),
    number("cho.level", "LEVEL", "CHORUS", 99, 100),
    number("dly.c.level", "CENTRE LEVEL", "DELAY", 103, 100),
    list("dly.feedback", "FEEDBACK", "DELAY", 110, feedback),
    list("rev.time", "TIME", "REVERB", 115, reverbTime),
    number("rev.level", "LEVEL", "REVERB", 116, 100),

    number("patch.level", "PATCH LEVEL", "PATCH", 16, 100),
    list("patch.pan", "PATCH PAN", "PATCH", 17, Text{panNames, 101}),
    number("analog.feel", "ANALOG FEEL", "PATCH", 18, 100),
    list("priority", "PRIORITY", "PATCH", 19, voicePriority),
    number("bend.down", "BEND DOWN", "PATCH", 20, 48),
    number("bend.up", "BEND UP", "PATCH", 21, 12),
    list("src1", "SOURCE 1", "PATCH", 22, toneCtrlSource),
    list("src2", "SOURCE 2", "PATCH", 23, toneCtrlSource),
    list("layer", "TONES ON", "PATCH", 24, toneBits),
    list("active", "TONES EDITED", "PATCH", 25, toneBits),
    list("porta.on", "PORTAMENTO", "PORTAMENTO", 26, offOn),
    list("porta.mode", "MODE", "PORTAMENTO", 27, portamentoMode),
    list("porta.type", "TYPE", "PORTAMENTO", 28, portamentoType),
    number("porta.time", "TIME", "PORTAMENTO", 29, 100),
    list("solo.on", "SOLO", "SOLO", 30, offOn),
    list("solo.legato", "LEGATO", "SOLO", 31, offOn),
    list("solo.sync", "SYNC MASTER", "SOLO", 32, soloSyncMaster),
    list("eq.low.freq", "LOW FREQ", "EQUALIZER", 33, eqLowFreq),
    list("eq.low.gain", "LOW GAIN", "EQUALIZER", 34, eqGain),
    list("eq.mid.freq", "MID FREQ", "EQUALIZER", 35, eqMidFreq),
    list("eq.mid.q", "MID Q", "EQUALIZER", 36, eqMidQ),
    list("eq.mid.gain", "MID GAIN", "EQUALIZER", 37, eqGain),
    list("eq.high.freq", "HIGH FREQ", "EQUALIZER", 38, eqHighFreq),
    list("eq.high.gain", "HIGH GAIN", "EQUALIZER", 39, eqGain),
    list("struct.ab", "TONES A B", "STRUCTURE", 40, structureType),
    list("struct.cd", "TONES C D", "STRUCTURE", 41, structureType),
    list("a.key.low", "KEY LOW", "TONE A", 42, noteName),
    list("b.key.low", "KEY LOW", "TONE B", 43, noteName),
    list("c.key.low", "KEY LOW", "TONE C", 44, noteName),
    list("d.key.low", "KEY LOW", "TONE D", 45, noteName),
    list("a.key.high", "KEY HIGH", "TONE A", 46, noteName),
    list("b.key.high", "KEY HIGH", "TONE B", 47, noteName),
    list("c.key.high", "KEY HIGH", "TONE C", 48, noteName),
    list("d.key.high", "KEY HIGH", "TONE D", 49, noteName),
    list("a.vel.range", "VEL RANGE", "TONE A", 50, velocityRange),
    list("b.vel.range", "VEL RANGE", "TONE B", 51, velocityRange),
    list("c.vel.range", "VEL RANGE", "TONE C", 52, velocityRange),
    list("d.vel.range", "VEL RANGE", "TONE D", 53, velocityRange),
    number("a.vel.point", "VEL POINT", "TONE A", 54, 127),
    number("b.vel.point", "VEL POINT", "TONE B", 55, 127),
    number("c.vel.point", "VEL POINT", "TONE C", 56, 127),
    number("d.vel.point", "VEL POINT", "TONE D", 57, 127),
    number("a.vel.fade", "VEL FADE", "TONE A", 58, 127),
    number("b.vel.fade", "VEL FADE", "TONE B", 59, 127),
    number("c.vel.fade", "VEL FADE", "TONE C", 60, 127),
    number("d.vel.fade", "VEL FADE", "TONE D", 61, 127),
    list("fxc1.source", "SOURCE 1", "FX CONTROL", 63, toneCtrlSource),
    list("fxc1.to", "TARGET 1", "FX CONTROL", 64, fxCtrlDest),
    number("fxc1.depth", "DEPTH 1", "FX CONTROL", 65, 100, Show::signed50),
    list("fxc2.source", "SOURCE 2", "FX CONTROL", 66, toneCtrlSource),
    list("fxc2.to", "TARGET 2", "FX CONTROL", 67, fxCtrlDest),
    number("fxc2.depth", "DEPTH 2", "FX CONTROL", 68, 100, Show::signed50),
    list("fxa.order", "ORDER", "GROUP A", 69, groupASequence),
    list("fxa.1", "BLOCK 1", "GROUP A", 70, offOn),
    list("fxa.2", "BLOCK 2", "GROUP A", 71, offOn),
    list("fxa.3", "BLOCK 3", "GROUP A", 72, offOn),
    list("fxa.4", "BLOCK 4", "GROUP A", 73, offOn),
    list("dst.type", "TYPE", "DISTORTION", 74, distortionType),
    number("dst.level", "LEVEL", "DISTORTION", 76, 100),
    number("pha.depth", "DEPTH", "PHASER", 79, 100),
    number("pha.reso", "RESONANCE", "PHASER", 80, 100),
    list("spc.1", "250 Hz", "SPECTRUM", 82, eqGain),
    list("spc.2", "500 Hz", "SPECTRUM", 83, eqGain),
    list("spc.3", "1 kHz", "SPECTRUM", 84, eqGain),
    list("spc.4", "2 kHz", "SPECTRUM", 85, eqGain),
    list("spc.5", "4 kHz", "SPECTRUM", 86, eqGain),
    list("spc.6", "8 kHz", "SPECTRUM", 87, eqGain),
    list("spc.width", "WIDTH", "SPECTRUM", 88, oneToFive),
    number("enh.sens", "SENS", "ENHANCER", 89, 100),
    number("enh.mix", "MIX", "ENHANCER", 90, 100),
    list("fxb.order", "ORDER", "GROUP B", 91, groupBSequence),
    list("fxb.1", "BLOCK 1", "GROUP B", 92, offOn),
    list("fxb.2", "BLOCK 2", "GROUP B", 93, offOn),
    list("fxb.3", "BLOCK 3", "GROUP B", 94, offOn),
    list("cho.delay", "DELAY", "CHORUS", 97, chorusDelay),
    list("cho.feedback", "FEEDBACK", "CHORUS", 98, feedback),
    list("dly.mode", "MODE", "DELAY", 100, delayMode),
    list("dly.c.time", "CENTRE TIME", "DELAY", 101, delayTap),
    list("dly.l.time", "LEFT TIME", "DELAY", 104, delayTap),
    number("dly.l.level", "LEFT LEVEL", "DELAY", 106, 100),
    list("dly.r.time", "RIGHT TIME", "DELAY", 107, delayTap),
    number("dly.r.level", "RIGHT LEVEL", "DELAY", 109, 100),
    list("rev.type", "TYPE", "REVERB", 111, reverbType),
    list("rev.predelay", "PREDELAY", "REVERB", 112, preDelay),
    number("rev.early", "EARLY REF", "REVERB", 113, 100),
    list("rev.damp", "HF DAMP", "REVERB", 114, hfDamp),
    list("octave", "OCTAVE", "PATCH", 117, octaveSwitch),
};
constexpr int commonCount = static_cast<int>(std::size(common));

/// @brief A tone's. The ids stand behind "a." to "d.", the group is the tone's. The first @ref toneFirst can be modulated.
constexpr int toneFirst = 12;
inline constexpr Control tone[] = {
    number("amp.level", "LEVEL", "", 40, 100),
    list("amp.pan", "PAN", "", 44, pan),
    number("flt.cutoff", "CUTOFF", "", 25, 100),
    number("flt.reso", "RESONANCE", "", 26, 100),
    number("flt.env", "FILTER ENV", "", 28, 100, Show::signed50),
    number("coarse", "COARSE", "", 8, 96, Show::signed48),
    number("fine", "FINE", "", 9, 100, Show::signed50),
    number("lfo1.rate", "LFO1 RATE", "", 59, 100),
    number("lfo1.pitch", "LFO1 > PITCH", "", 64, 100, Show::signed50),
    number("lfo1.cutoff", "LFO1 > CUTOFF", "", 65, 100, Show::signed50),
    number("lfo1.level", "LFO1 > LEVEL", "", 66, 100, Show::signed50),
    {"wave", "WAVE", "", 1, waveCount - 1, Show::wave},

    list("source", "WAVES FROM", "", 0, waveSource),
    list("fxm.colour", "FXM COLOUR", "", 3, oneToEight),
    list("fxm.depth", "FXM DEPTH", "", 4, fxmDepth),
    list("sync", "SYNC SLAVE", "", 5, offOn),
    list("delay.mode", "DELAY MODE", "", 6, toneDelayMode),
    list("delay.time", "DELAY TIME", "", 7, toneDelayTime),
    number("random", "RANDOM", "", 10, 100),
    list("pitch.key", "KEY FOLLOW", "", 11, pitchKeyFollow),
    number("pitch.env", "PITCH ENV", "", 12, 24, Show::signed12),
    list("bend", "BENDER", "", 13, offOn),
    number("pe.velocity", "VEL > PITCH", "", 14, 100, Show::signed50),
    number("pe.veltime", "VEL > TIME", "", 15, 100, Show::signed50),
    number("pe.keytime", "KEY > TIME", "", 16, 20, Show::signed10),
    number("pe.l0", "LEVEL 0", "", 17, 100, Show::signed50),
    number("pe.t1", "TIME 1", "", 18, 100),
    number("pe.l1", "LEVEL 1", "", 19, 100, Show::signed50),
    number("pe.t2", "TIME 2", "", 20, 100),
    number("pe.sus", "SUSTAIN", "", 21, 100, Show::signed50),
    number("pe.t3", "TIME 3", "", 22, 100),
    number("pe.l3", "LEVEL 3", "", 23, 100, Show::signed50),
    list("flt.mode", "FILTER", "", 24, filterMode),
    list("flt.key", "KEY > CUTOFF", "", 27, tvfKeyFollow),
    number("fe.velocity", "VEL > FILTER", "", 29, 100, Show::signed50),
    number("fe.veltime", "VEL > TIME", "", 30, 100, Show::signed50),
    number("fe.keytime", "KEY > TIME", "", 31, 20, Show::signed10),
    number("fe.t1", "TIME 1", "", 32, 100),
    number("fe.l1", "LEVEL 1", "", 33, 100),
    number("fe.t2", "TIME 2", "", 34, 100),
    number("fe.l2", "LEVEL 2", "", 35, 100),
    number("fe.t3", "TIME 3", "", 36, 100),
    number("fe.sus", "SUSTAIN", "", 37, 100),
    number("fe.t4", "TIME 4", "", 38, 100),
    number("fe.l4", "LEVEL 4", "", 39, 100),
    list("bias.side", "BIAS SIDE", "", 41, biasDirection),
    list("bias.point", "BIAS POINT", "", 42, noteName),
    number("bias.level", "BIAS LEVEL", "", 43, 20, Show::signed10),
    list("pan.key", "KEY > PAN", "", 45, panKeyFollow),
    number("ae.velocity", "VEL > LEVEL", "", 46, 100, Show::signed50),
    number("ae.veltime", "VEL > TIME", "", 47, 100, Show::signed50),
    number("ae.keytime", "KEY > TIME", "", 48, 20, Show::signed10),
    number("ae.t1", "TIME 1", "", 49, 100),
    number("ae.l1", "LEVEL 1", "", 50, 100),
    number("ae.t2", "TIME 2", "", 51, 100),
    number("ae.l2", "LEVEL 2", "", 52, 100),
    number("ae.t3", "TIME 3", "", 53, 100),
    number("ae.sus", "SUSTAIN", "", 54, 100),
    number("ae.t4", "TIME 4", "", 55, 100),
    list("curve", "VEL CURVE", "", 56, velocityCurve),
    list("hold", "HOLD PEDAL", "", 57, offOn),
    list("lfo1.wave", "LFO1 WAVE", "", 58, lfoWaveform),
    list("lfo1.delay", "LFO1 DELAY", "", 60, lfoDelay),
    number("lfo1.fade", "LFO1 FADE", "", 61, 100, Show::signed50),
    list("lfo1.offset", "LFO1 OFFSET", "", 62, lfoOffset),
    list("lfo1.key", "LFO1 BY KEY", "", 63, offOn),
    list("lfo2.wave", "LFO2 WAVE", "", 67, lfoWaveform),
    number("lfo2.rate", "LFO2 RATE", "", 68, 100),
    list("lfo2.delay", "LFO2 DELAY", "", 69, lfoDelay),
    number("lfo2.fade", "LFO2 FADE", "", 70, 100, Show::signed50),
    list("lfo2.offset", "LFO2 OFFSET", "", 71, lfoOffset),
    list("lfo2.key", "LFO2 BY KEY", "", 72, offOn),
    number("lfo2.pitch", "LFO2 > PITCH", "", 73, 100, Show::signed50),
    number("lfo2.cutoff", "LFO2 > CUTOFF", "", 74, 100, Show::signed50),
    number("lfo2.level", "LFO2 > LEVEL", "", 75, 100, Show::signed50),
    list("c1.to1", "SRC1 TARGET 1", "", 76, ctrlDest),
    number("c1.by1", "SRC1 DEPTH 1", "", 77, 100, Show::signed50),
    list("c1.to2", "SRC1 TARGET 2", "", 78, ctrlDest),
    number("c1.by2", "SRC1 DEPTH 2", "", 79, 100, Show::signed50),
    list("c1.to3", "SRC1 TARGET 3", "", 80, ctrlDest),
    number("c1.by3", "SRC1 DEPTH 3", "", 81, 100, Show::signed50),
    list("c1.to4", "SRC1 TARGET 4", "", 82, ctrlDest),
    number("c1.by4", "SRC1 DEPTH 4", "", 83, 100, Show::signed50),
    list("c2.to1", "SRC2 TARGET 1", "", 84, ctrlDest),
    number("c2.by1", "SRC2 DEPTH 1", "", 85, 100, Show::signed50),
    list("c2.to2", "SRC2 TARGET 2", "", 86, ctrlDest),
    number("c2.by2", "SRC2 DEPTH 2", "", 87, 100, Show::signed50),
    list("c2.to3", "SRC2 TARGET 3", "", 88, ctrlDest),
    number("c2.by3", "SRC2 DEPTH 3", "", 89, 100, Show::signed50),
    list("c2.to4", "SRC2 TARGET 4", "", 90, ctrlDest),
    number("c2.by4", "SRC2 DEPTH 4", "", 91, 100, Show::signed50),
};
constexpr int toneCount = static_cast<int>(std::size(tone));

/// @brief The cell's values in their order: its own four, then the patch's, then the rest of its own.
enum Own { oLevel, oBend, oWheel, oTouch, patchFirst };
constexpr int patchCount = commonCount + tones * toneCount;
constexpr int lateFirst = patchFirst + patchCount;
enum Late { lProgram, lChannel, lInput, lThru, lAnalog, lPower, lNote, lVelocity, lHit, lateCount };
constexpr int valueCount = lateFirst + lateCount;

/// @brief One of the patch's values: the control, and where its first byte is in the record.
struct Place {
    const Control* control;
    int tone;      ///< 0 to 3, or -1 for one of the common ones.
    int at;
};
/// @brief The patch's values as the cell has them after its own: what can be modulated, then the rest.
constexpr std::array<Place, patchCount> places = [] {
    std::array<Place, patchCount> p{};
    int n = 0;
    const auto of = [&](int t, int i) { p[static_cast<std::size_t>(n++)] = {&tone[i], t, commonSize + t * toneSize + tone[i].at}; };
    for (int i = 0; i < commonFirst; ++i) p[static_cast<std::size_t>(n++)] = {&common[i], -1, common[i].at};
    for (int t = 0; t < tones; ++t)
        for (int i = 0; i < toneFirst; ++i) of(t, i);
    for (int i = commonFirst; i < commonCount; ++i) p[static_cast<std::size_t>(n++)] = {&common[i], -1, common[i].at};
    for (int t = 0; t < tones; ++t)
        for (int i = toneFirst; i < toneCount; ++i) of(t, i);
    return p;
}();
static_assert(patchFirst + commonFirst + tones * toneFirst == 64, "as many as Twonk can modulate");

/// @brief Every byte of the record but its name and the few it does not use has one control.
static_assert([] {
    std::array<int, patchSize> has{};
    for (const Place& p : places)
        for (int b = 0; b < p.control->bytes(); ++b) ++has[static_cast<std::size_t>(p.at + b)];
    for (int i = 16; i < patchSize; ++i)
        if (has[static_cast<std::size_t>(i)] != 1) return false;
    return true;
}(), "a byte with no control, or with two");

}  // namespace jd
