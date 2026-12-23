#pragma once

#include <array>
#include <string>

/// @file DrumMachines.hpp
/// @brief The DRUMS screen's drum machines: a real unit's sound board as one cell, played by Twonk's steps.
///
/// A machine is there once at most, as a tab of its own: a sequencer track for every sound it has
/// (Sequencer::Kind::machine), all of them played by the one cell, and a mixer strip for every output the
/// unit has at its back. Its cell runs while its tab is there, so an empty project has none.
///
/// The numbers of the tracks and the strips are kept in sessions: each machine has its room in both,
/// also those still to come, so that adding one moves nothing.
namespace drm {

enum Id : int { tr707, machines };

constexpr int most = 4;         ///< Machines there is room for: the TR-707, the HR-16:B, the R-100, the RY30.
constexpr int tracksEach = 24;  ///< Sequencer tracks of each.
constexpr int trackCount = most * tracksEach;
constexpr int firstOut[most + 1] = {0, 10, 12, 21, 24};   ///< Each one's first mixer strip among the machines', and the end.
constexpr int outCount = firstOut[most];

/// @brief One of its sounds: the note its cell plays it at, and which output it comes from.
struct Sound {
    const char* name;
    int note;
    int out;
};
/// @brief One of its outputs: the cell's channel or channels.
struct Out {
    const char* id;     ///< In the strip's values' ids: "tr707.bass.level".
    const char* name;
    int left, right;    ///< Right -1: one channel, in the middle.
};
struct Machine {
    const char* id;     ///< The prefix of its values, and its cell's program.
    const char* key;    ///< In its cell's values' ids: "tr707.t7.trim".
    const char* name;
    const char* tag;    ///< Short, before its outputs' names: "707 BASS".
    const Sound* sounds;
    int soundCount;
    const Out* outs;
};

inline constexpr Sound tr707Sounds[] = {
    {"BASS 1", 35, 0}, {"BASS 2", 36, 0}, {"SNARE 1", 38, 1}, {"SNARE 2", 40, 1}, {"LOW TOM", 41, 2}, {"MID TOM", 45, 3}, {"HI TOM", 48, 4},
    {"RIM", 37, 5}, {"COWBELL", 56, 5}, {"CLAP", 39, 6}, {"TAMB", 54, 6}, {"HAT", 42, 7}, {"HAT OPEN", 46, 7}, {"CRASH", 49, 8}, {"RIDE", 51, 9}};
inline constexpr Out tr707Outs[] = {{"bass", "BASS", 0, -1}, {"snare", "SNARE", 1, -1}, {"low", "LOW TOM", 2, -1}, {"mid", "MID TOM", 3, -1},
                                    {"hi", "HI TOM", 4, -1}, {"rim", "RIM/COW", 5, -1}, {"clap", "CLAP", 6, -1}, {"hat", "HI-HAT", 7, -1},
                                    {"crash", "CRASH", 8, -1}, {"ride", "RIDE", 9, -1}};

inline constexpr Machine list[machines] = {
    {"tr707", "t7", "TR-707", "707", tr707Sounds, static_cast<int>(sizeof tr707Sounds / sizeof tr707Sounds[0]), tr707Outs},
};

constexpr int outsOf(int machine) { return firstOut[machine + 1] - firstOut[machine]; }
/// @brief The machine of strip @p out (0 to @ref outCount) among the machines', and which of its own it is.
constexpr int machineOfOut(int out)
{
    int m = 0;
    while (m + 1 < most && out >= firstOut[m + 1]) ++m;
    return m;
}
/// @brief The machine whose program is @p id, -1: none.
inline int find(const std::string& id)
{
    for (int m = 0; m < machines; ++m)
        if (id == list[m].id) return m;
    return -1;
}

/// @brief The machine and the sound of machine track @p slot (0 to @ref trackCount); null: it has none so far.
constexpr int machineOfTrack(int slot) { return slot / tracksEach; }
constexpr const Sound* soundOf(int slot)
{
    const int m = machineOfTrack(slot), s = slot % tracksEach;
    return slot >= 0 && m < machines && s < list[m].soundCount ? &list[m].sounds[s] : nullptr;
}

/// @brief Which are there: while one of its tracks is in use. The control thread, only.
inline std::array<bool, machines>& now()
{
    static std::array<bool, machines> state{};
    return state;
}
inline bool here(int machine) { return machine >= 0 && machine < machines && now()[static_cast<std::size_t>(machine)]; }

/// @brief What its tab's record says it was made from ("cell:tr707"), apart from the sample packs' names.
inline std::string tabMachine(int machine) { return std::string("cell:") + list[machine].id; }
inline int ofTab(const std::string& tabMachine) { return tabMachine.rfind("cell:", 0) == 0 ? find(tabMachine.substr(5)) : -1; }

}  // namespace drm
