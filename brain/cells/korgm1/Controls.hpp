#pragma once

/// @file Controls.hpp
/// @brief The M1's program as the cell's values: where each is in its 143 bytes, on which of the edit pages the OS
///        takes it, how far it goes and how it is written.
///
/// The first 64 of the cell's values are the ones Twonk can modulate, so they are picked and stand first: five of
/// the cell's own, eleven of the program's, twenty-four of each oscillator.
#include <array>
#include <cstddef>
#include <cstdint>

#include "Tables.hpp"

namespace m1 {

constexpr int programSize = 143;     ///< Its name in ten, what is common, then two of @ref voiceSize.
constexpr int voiceFirst = 63, voiceSize = 40, voices = 2;
constexpr int programs = 100;
constexpr int waves = 100, kits = 4;
enum Mode { single, twice, drums };  ///< Byte 10: one oscillator, two, a drum kit.

enum class Show : std::uint8_t { number, sign, list, wave, note };
/// @brief How a value is kept: a byte; a run of bits; one of the switches a velocity or a key's place has on an
///        envelope's times (off, longer, shorter: bit n and its sign in bit n + 4); an effect's (@ref Slot).
enum class How : std::uint8_t { byte, bits, sway, slot };

/// @brief One value of the program. @c page is the edit page's number with two oscillators (@ref pageIn).
struct Control {
    const char* id;
    const char* label;
    const char* group;
    std::uint8_t page, position, at;
    How how;
    std::uint8_t shift;
    std::int8_t least;               ///< What its raw 0 stands for.
    std::int16_t most;               ///< The highest raw value.
    Show show;
    const char* const* names = nullptr;
};
constexpr Control number(const char* id, const char* label, const char* group, int page, int position, int at, int most = 99) { return {id, label, group, static_cast<std::uint8_t>(page), static_cast<std::uint8_t>(position), static_cast<std::uint8_t>(at), How::byte, 0, 0, static_cast<std::int16_t>(most), Show::number}; }
constexpr Control sign(const char* id, const char* label, const char* group, int page, int position, int at, int most = 99) { return {id, label, group, static_cast<std::uint8_t>(page), static_cast<std::uint8_t>(position), static_cast<std::uint8_t>(at), How::byte, 0, static_cast<std::int8_t>(-most), static_cast<std::int16_t>(2 * most), Show::sign}; }
constexpr Control bits(const char* id, const char* label, const char* group, int page, int position, int at, int shift, int most, const char* const* names) { return {id, label, group, static_cast<std::uint8_t>(page), static_cast<std::uint8_t>(position), static_cast<std::uint8_t>(at), How::bits, static_cast<std::uint8_t>(shift), 0, static_cast<std::int16_t>(most), Show::list, names}; }
constexpr Control key(const char* id, const char* label, const char* group, int page, int position, int at) { return {id, label, group, static_cast<std::uint8_t>(page), static_cast<std::uint8_t>(position), static_cast<std::uint8_t>(at), How::byte, 0, 0, 127, Show::note}; }

inline constexpr const char* modeNames[] = {"SINGLE", "DOUBLE", "DRUMS"};
inline constexpr const char* polyNames[] = {"POLY", "MONO"};
inline constexpr const char* offOn[] = {"OFF", "ON"};
inline constexpr const char* octaveNames[] = {"16'", "8'", "4'"};
inline constexpr const char* lfoNames[] = {"TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE"};
inline constexpr const char* forNames[] = {"OFF", "OSC 1", "OSC 2", "BOTH"};
inline constexpr const char* swayNames[] = {"-", "0", "+"};
inline constexpr const char* placementNames[] = {"PARALLEL", "SERIAL"};

/// @brief What the program has once. The first @ref commonFirst can be modulated.
constexpr int commonFirst = 11;
inline constexpr Control common[] = {
    number("pmg.freq", "SPEED", "PITCH MG", 19, 10, 20),
    number("pmg.int", "DEPTH", "PITCH MG", 19, 12, 22),
    number("fmg.freq", "SPEED", "FILTER MG", 20, 10, 24),
    number("fmg.int", "DEPTH", "FILTER MG", 20, 12, 26),
    sign("detune", "DETUNE", "OSC 2", 2, 14, 17, 50),
    number("fx1.1", "1", "EFFECT 1", 24, 0, 0, 500),
    number("fx1.2", "2", "EFFECT 1", 24, 1, 0, 500),
    number("fx1.mix", "MIX", "EFFECT 1", 24, 7, 0, 500),
    number("fx2.1", "1", "EFFECT 2", 26, 0, 0, 500),
    number("fx2.2", "2", "EFFECT 2", 26, 1, 0, 500),
    number("fx2.mix", "MIX", "EFFECT 2", 26, 7, 0, 500),

    {"mode", "OSCILLATORS", "PROGRAM", 0, 8, 10, How::byte, 0, 0, 2, Show::list, modeNames},
    bits("poly", "VOICES", "PROGRAM", 0, 10, 11, 0, 1, polyNames),
    bits("hold", "HOLD", "PROGRAM", 0, 14, 11, 1, 1, offOn),
    sign("interval", "INTERVAL", "OSC 2", 2, 13, 16, 12),
    number("delay", "STARTS LATER", "OSC 2", 2, 15, 18),
    bits("pmg.wave", "WAVE", "PITCH MG", 19, 8, 19, 0, 3, lfoNames),
    number("pmg.delay", "DELAY", "PITCH MG", 19, 11, 21),
    bits("pmg.for", "FOR", "PITCH MG", 19, 13, 19, 5, 3, forNames),
    bits("pmg.sync", "KEY SYNC", "PITCH MG", 19, 14, 19, 7, 1, offOn),
    bits("fmg.wave", "WAVE", "FILTER MG", 20, 8, 23, 0, 3, lfoNames),
    number("fmg.delay", "DELAY", "FILTER MG", 20, 11, 25),
    bits("fmg.for", "FOR", "FILTER MG", 20, 13, 23, 5, 3, forNames),
    bits("fmg.sync", "KEY SYNC", "FILTER MG", 20, 14, 23, 7, 1, offOn),
    sign("touch.pitch", "PITCH", "AFTER TOUCH", 21, 8, 27, 12),
    number("touch.pmg", "PITCH MG", "AFTER TOUCH", 21, 10, 28),
    sign("touch.cutoff", "CUTOFF", "AFTER TOUCH", 21, 11, 29),
    number("touch.fmg", "FILTER MG", "AFTER TOUCH", 21, 12, 30),
    sign("touch.level", "LEVEL", "AFTER TOUCH", 21, 14, 31),
    sign("joy.pitch", "PITCH", "JOYSTICK", 22, 8, 32, 12),
    sign("joy.cutoff", "CUTOFF", "JOYSTICK", 22, 9, 33),
    number("joy.pmg", "PITCH MG", "JOYSTICK", 22, 11, 34),
    number("joy.pmg.freq", "PITCH MG SPEED", "JOYSTICK", 22, 12, 35, 3),
    number("joy.fmg", "FILTER MG", "JOYSTICK", 22, 14, 36),
    number("joy.fmg.freq", "FILTER MG SPEED", "JOYSTICK", 22, 15, 37, 3),
    {"fx1.type", "EFFECT", "EFFECT 1", 23, 9, 38, How::byte, 0, 0, effects - 1, Show::list, effectNames},
    bits("fx1.on", "ON", "EFFECT 1", 23, 13, 46, 0, 1, offOn),
    number("fx1.3", "3", "EFFECT 1", 24, 2, 0, 500),
    number("fx1.4", "4", "EFFECT 1", 24, 3, 0, 500),
    number("fx1.5", "5", "EFFECT 1", 24, 4, 0, 500),
    number("fx1.6", "6", "EFFECT 1", 24, 5, 0, 500),
    number("fx1.7", "7", "EFFECT 1", 24, 6, 0, 500),
    {"fx2.type", "EFFECT", "EFFECT 2", 25, 9, 39, How::byte, 0, 0, effects - 1, Show::list, effectNames},
    bits("fx2.on", "ON", "EFFECT 2", 25, 13, 46, 2, 1, offOn),
    number("fx2.3", "3", "EFFECT 2", 26, 2, 0, 500),
    number("fx2.4", "4", "EFFECT 2", 26, 3, 0, 500),
    number("fx2.5", "5", "EFFECT 2", 26, 4, 0, 500),
    number("fx2.6", "6", "EFFECT 2", 26, 5, 0, 500),
    number("fx2.7", "7", "EFFECT 2", 26, 6, 0, 500),
    bits("fx.placement", "PLACEMENT", "EFFECTS", 27, 8, 46, 4, 1, placementNames),
};
constexpr int commonCount = static_cast<int>(sizeof common / sizeof common[0]);
/// @brief An effect's values stand on its page by number, the last for the last there is (its balance): @ref slotOf.
constexpr bool isSlot(const Control& c) { return c.page == 24 || c.page == 26; }

/// @brief What each oscillator has, its bytes from its own block and the page the first one's is on. The first
///        @ref voiceShown can be modulated. @c wave and @c octave are elsewhere for the second (@ref placeOf).
constexpr int voiceShown = 24;
inline constexpr Control voice[] = {
    number("level", "LEVEL", "OSC", 1, 11, 23),
    number("cutoff", "CUTOFF", "FILTER", 5, 8, 8),
    number("env", "ENVELOPE", "FILTER", 5, 12, 11),
    sign("env.vel", "ENV BY VELOCITY", "FILTER", 7, 8, 14),
    sign("cutoff.key", "CUTOFF BY KEY", "FILTER", 8, 9, 10),
    number("fe.at", "ATTACK", "FILTER ENV", 6, 8, 15),
    sign("fe.al", "ATTACK LEVEL", "FILTER ENV", 6, 9, 16),
    number("fe.dt", "DECAY", "FILTER ENV", 6, 10, 17),
    sign("fe.bp", "BREAK POINT", "FILTER ENV", 6, 11, 18),
    number("fe.st", "SLOPE", "FILTER ENV", 6, 12, 19),
    sign("fe.sl", "SUSTAIN", "FILTER ENV", 6, 13, 20),
    number("fe.rt", "RELEASE", "FILTER ENV", 6, 14, 21),
    sign("fe.rl", "RELEASE LEVEL", "FILTER ENV", 6, 15, 22),
    number("ae.at", "ATTACK", "AMP ENV", 13, 8, 29),
    number("ae.al", "ATTACK LEVEL", "AMP ENV", 13, 9, 30),
    number("ae.dt", "DECAY", "AMP ENV", 13, 10, 31),
    number("ae.bp", "BREAK POINT", "AMP ENV", 13, 11, 32),
    number("ae.st", "SLOPE", "AMP ENV", 13, 12, 33),
    number("ae.sl", "SUSTAIN", "AMP ENV", 13, 13, 34),
    number("ae.rt", "RELEASE", "AMP ENV", 13, 14, 35),
    sign("vel", "BY VELOCITY", "AMP", 14, 8, 26),
    sign("key", "BY KEY", "AMP", 15, 9, 25),
    sign("pe.sl", "START LEVEL", "PITCH ENV", 3, 8, 0),
    sign("pe.al", "ATTACK LEVEL", "PITCH ENV", 3, 10, 2),

    {"wave", "SOUND", "OSC", 1, 8, 12, How::byte, 0, 0, waves - 1, Show::wave},
    {"octave", "OCTAVE", "OSC", 1, 12, 13, How::byte, 0, -1, 2, Show::list, octaveNames},
    number("pe.at", "ATTACK", "PITCH ENV", 3, 9, 1),
    number("pe.dt", "DECAY", "PITCH ENV", 3, 11, 3),
    number("pe.rt", "RELEASE", "PITCH ENV", 3, 12, 4),
    sign("pe.rl", "RELEASE LEVEL", "PITCH ENV", 3, 13, 5),
    sign("pe.level.vel", "LEVEL BY VEL", "PITCH ENV", 3, 14, 7),
    sign("pe.time.vel", "TIME BY VEL", "PITCH ENV", 3, 15, 6),
    key("cutoff.from", "FROM KEY", "FILTER", 8, 8, 9),
    number("fe.key", "TIMES BY KEY", "FILTER ENV", 8, 10, 12),
    number("fe.vel", "TIMES BY VEL", "FILTER ENV", 7, 10, 13),
    key("key.from", "FROM KEY", "AMP", 15, 8, 24),
    number("ae.key", "TIMES BY KEY", "AMP ENV", 15, 10, 27),
    number("ae.vel", "TIMES BY VEL", "AMP ENV", 14, 10, 28),
#define SWAY(id, group, page, at)                                                                                       \
    {id ".a", "ATTACK", group, page, 12, at, How::sway, 0, 0, 2, Show::list, swayNames},                               \
        {id ".d", "DECAY", group, page, 13, at, How::sway, 1, 0, 2, Show::list, swayNames},                            \
        {id ".s", "SLOPE", group, page, 14, at, How::sway, 2, 0, 2, Show::list, swayNames},                            \
        {id ".r", "RELEASE", group, page, 15, at, How::sway, 3, 0, 2, Show::list, swayNames}
    SWAY("fe.key", "FILTER BY KEY", 8, 36),
    SWAY("fe.vel", "FILTER BY VEL", 7, 37),
    SWAY("ae.key", "AMP BY KEY", 15, 38),
    SWAY("ae.vel", "AMP BY VEL", 14, 39),
#undef SWAY
};
constexpr int voiceCount = static_cast<int>(sizeof voice / sizeof voice[0]);

/// @brief One of the program's values as the cell has it: which control, whose (-1: the program's), its page with two
///        oscillators and its first byte.
struct Place {
    const Control* control;
    int voice, page, at;
};
constexpr Place placeOf(const Control& c, int v)
{
    if (v < 0) return {&c, v, c.page, c.at};
    if (c.page == 1 && c.at < 20) return {&c, v, 1 + v, c.at + 2 * v};   // the sound and the octave: before the blocks
    // the second one's pages: after the first one's, each run of them together
    const int page = v == 0 ? c.page : c.page == 1 ? 2 : c.page == 3 ? 4 : c.page <= 8 ? c.page + 4 : c.page + 3;
    return {&c, v, page, voiceFirst + v * voiceSize + c.at};
}

/// @brief The page's number in the mode there is; -1 when it has none. With one oscillator the second one's are left out.
constexpr int pageIn(int mode, int page)
{
    if (mode == twice) return page;
    int n = -1;
    for (int p = 0; p <= page; ++p)
        if (const bool second = p == 2 || p == 4 || (p >= 9 && p <= 12) || (p >= 16 && p <= 18); !second) ++n;
        else if (p == page) return -1;
    return n;
}

/// @brief Which of its effect's values one of the numbered ones is: the last (its balance) for MIX, the others in order.
constexpr const Slot* slotOf(const Control& c, int type)
{
    if (type < 0 || type >= noEffect) return nullptr;
    int n = 0;
    while (n < slots && slotTable[type][n].label) ++n;
    if (c.position == 7) return &slotTable[type][n - 1];
    return c.position < n - 1 ? &slotTable[type][c.position] : nullptr;
}

/// @brief Two effects the OS does not have together ("Can't Select"): its symphonic ensemble or its rotary speaker, and
///        anything else that sweeps.
constexpr bool clash(int a, int b)
{
    const auto big = [](int t) { return t == 23 || t == 24; };
    const auto sweeps = [&](int t) { return big(t) || (t >= 11 && t <= 18) || (t >= 29 && t <= 32); };
    return (big(a) && sweeps(b)) || (big(b) && sweeps(a));
}

// the cell's values: its own that a hand moves, the program's, the rest of its own
enum OwnFirst { oLevel, oBend, oPitchMg, oFilterMg, oTouch, programFirst };
constexpr int programCount = commonCount + voices * voiceCount;
constexpr int lateFirst = programFirst + programCount;
enum OwnLate { lProgram, lChannel, lNote, lVelocity, lHit, lateCount };
constexpr int valueCount = lateFirst + lateCount;

inline constexpr std::array<Place, programCount> places = [] {
    std::array<Place, programCount> p{};
    std::size_t n = 0;
    for (int i = 0; i < commonFirst; ++i) p[n++] = placeOf(common[i], -1);
    for (int v = 0; v < voices; ++v)
        for (int i = 0; i < voiceShown; ++i) p[n++] = placeOf(voice[i], v);
    for (int i = commonFirst; i < commonCount; ++i) p[n++] = placeOf(common[i], -1);
    for (int v = 0; v < voices; ++v)
        for (int i = voiceShown; i < voiceCount; ++i) p[n++] = placeOf(voice[i], v);
    return p;
}();
static_assert(programFirst + commonFirst + voices * voiceShown == 64, "as many as Twonk can modulate");

}  // namespace m1
