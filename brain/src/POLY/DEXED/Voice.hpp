#pragma once

/// @file Voice.hpp
/// @brief A DX7 voice: where its 145 values are in its 155 bytes, what each goes up to, and how a cartridge packs it.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

extern "C" const unsigned char dexed_voices[];

namespace dx {

constexpr int voiceBytes = 156;   ///< 155 of the instrument's, and which operators are on (msfa's)
constexpr int packedBytes = 128, cardVoices = 32, cardBytes = packedBytes * cardVoices;
constexpr int nameAt = 145, switchesAt = 155;
constexpr int ownCards = 33;      ///< those that come with it
using Voice = std::array<std::uint8_t, voiceBytes>;

/// @brief One of an operator's 21 values, in the voice's own order.
struct Field {
    const char* id;
    const char* label;
    int most;
};
enum OpField { fR1, fR2, fR3, fR4, fL1, fL2, fL3, fL4, fBreak, fLeft, fRight, fLeftCurve, fRightCurve, fRateKey, fAm, fVel, fLevel, fFixed, fCoarse, fFine, fDetune, opFields };
constexpr Field opField[opFields] = {
    {"r1", "RATE 1", 99}, {"r2", "RATE 2", 99}, {"r3", "RATE 3", 99}, {"r4", "RATE 4", 99},
    {"l1", "LEVEL 1", 99}, {"l2", "LEVEL 2", 99}, {"l3", "LEVEL 3", 99}, {"l4", "LEVEL 4", 99},
    {"break", "BREAK KEY", 99}, {"left", "LEFT", 99}, {"right", "RIGHT", 99}, {"left.curve", "LEFT CURVE", 3}, {"right.curve", "RIGHT CURVE", 3},
    {"rate.key", "RATE KEY", 7}, {"am", "LFO LEVEL", 3}, {"vel", "TOUCH", 7}, {"level", "OUTPUT", 99}, {"fixed", "FIXED", 1},
    {"coarse", "COARSE", 31}, {"fine", "FINE", 99}, {"detune", "DETUNE", 14}};
/// @brief The rest, from byte 126.
enum CommonField { cPr1, cPr2, cPr3, cPr4, cPl1, cPl2, cPl3, cPl4, cAlgorithm, cFeedback, cKeySync, cSpeed, cDelay, cPitch, cAmp, cLfoSync, cWave, cPitchSens, cTranspose, commonFields };
struct Common {
    const char* id;
    const char* label;
    const char* group;
    int most;
};
constexpr int commonAt = 126;
constexpr Common commonField[commonFields] = {
    {"peg.r1", "RATE 1", "PITCH ENV", 99}, {"peg.r2", "RATE 2", "PITCH ENV", 99}, {"peg.r3", "RATE 3", "PITCH ENV", 99}, {"peg.r4", "RATE 4", "PITCH ENV", 99},
    {"peg.l1", "LEVEL 1", "PITCH ENV", 99}, {"peg.l2", "LEVEL 2", "PITCH ENV", 99}, {"peg.l3", "LEVEL 3", "PITCH ENV", 99}, {"peg.l4", "LEVEL 4", "PITCH ENV", 99},
    {"algorithm", "ALGORITHM", "VOICE", 31}, {"feedback", "FEEDBACK", "VOICE", 7}, {"key.sync", "KEY SYNC", "VOICE", 1},
    {"lfo.speed", "SPEED", "LFO", 99}, {"lfo.delay", "DELAY", "LFO", 99}, {"lfo.pitch", "PITCH", "LFO", 99}, {"lfo.amp", "LEVEL", "LFO", 99},
    {"lfo.sync", "KEY SYNC", "LFO", 1}, {"lfo.wave", "WAVE", "LFO", 5}, {"pitch.sens", "PITCH SENS", "LFO", 7}, {"transpose", "TRANSPOSE", "VOICE", 48}};

/// @brief Where an operator's values begin: the voice has OP 6 first. @p op from 0, OP 1.
constexpr int opAt(int op) { return (5 - op) * 21; }
constexpr int mostOf(int byte) { return byte < commonAt ? opField[byte % 21].most : byte < nameAt ? commonField[byte - commonAt].most : 127; }

/// @brief Voice @p index of a cartridge's 4096 bytes; whatever they hold, each value ends within its range.
inline Voice unpack(const std::uint8_t* card, int index)
{
    const std::uint8_t* b = card + index * packedBytes;
    Voice v{};
    for (int op = 0; op < 6; ++op) {
        const std::uint8_t* from = b + op * 17;
        std::uint8_t* to = v.data() + op * 21;
        std::copy_n(from, 11, to);
        to[fLeftCurve] = from[11] & 3, to[fRightCurve] = from[11] >> 2 & 3;
        to[fRateKey] = from[12] & 7, to[fDetune] = from[12] >> 3 & 15;
        to[fAm] = from[13] & 3, to[fVel] = from[13] >> 2 & 7;
        to[fLevel] = from[14];
        to[fFixed] = from[15] & 1, to[fCoarse] = from[15] >> 1 & 31;
        to[fFine] = from[16];
    }
    std::uint8_t* c = v.data() + commonAt;
    std::copy_n(b + 102, 8, c);
    c[cAlgorithm] = b[110] & 31;
    c[cFeedback] = b[111] & 7, c[cKeySync] = b[111] >> 3 & 1;
    std::copy_n(b + 112, 4, c + cSpeed);
    c[cLfoSync] = b[116] & 1, c[cWave] = b[116] >> 1 & 7, c[cPitchSens] = b[116] >> 4 & 7;
    c[cTranspose] = b[117];
    std::copy_n(b + 118, 10, v.data() + nameAt);
    for (int i = 0; i < nameAt; ++i) v[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::min(v[static_cast<std::size_t>(i)] & 127, mostOf(i)));
    v[switchesAt] = 63;
    return v;
}
/// @brief A name's ten letters; the instrument's own yen sign and arrows as the nearest there are.
inline std::string nameOf(const std::uint8_t* at)
{
    std::string s;
    for (int i = 0; i < 10; ++i) {
        const int c = at[i] & 127;
        s += c == 92 ? 'Y' : c == 126 ? '>' : c == 127 ? '<' : c < 32 ? ' ' : static_cast<char>(c);
    }
    s.erase(s.find_last_not_of(' ') + 1);
    s.erase(0, s.find_first_not_of(' '));
    return s;
}
/// @brief The instrument's own plain voice: one sine.
inline Voice plain()
{
    Voice v{};
    for (int op = 0; op < 6; ++op) {
        std::uint8_t* o = v.data() + opAt(op);
        std::fill_n(o, 7, std::uint8_t{99});
        o[fLevel] = op == 0 ? 99 : 0, o[fCoarse] = 1, o[fDetune] = 7;
    }
    std::uint8_t* c = v.data() + commonAt;
    std::fill_n(c, 4, std::uint8_t{99}), std::fill_n(c + 4, 4, std::uint8_t{50});
    c[cKeySync] = 1, c[cSpeed] = 35, c[cLfoSync] = 1, c[cPitchSens] = 3, c[cTranspose] = 24;
    std::copy_n("INIT VOICE", 10, v.data() + nameAt);
    v[switchesAt] = 63;
    return v;
}
/// @brief A key's place in the DX7's own numbers (break key: 0 is A-1) as a name.
inline std::string keyName(int midi)
{
    static constexpr const char* tones[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return tones[(midi + 120) % 12] + std::to_string((midi + 120) / 12 - 11);
}

}  // namespace dx
