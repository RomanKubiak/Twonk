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

/// @brief The machines. The number is kept in sessions, so a new one goes before @c machines.
enum Id : int { tr707, hr16b, r100, ry30, machina, machines };

constexpr int most = 5;         ///< Machines there is room for: the TR-707, the HR-16:B, the R-100, the RY30, MACHINA.
constexpr int tracksEach = 24;  ///< Sequencer tracks of each.
constexpr int trackCount = most * tracksEach;   ///< Sequencer tracks of all of them, those to come included.
constexpr int firstOut[most + 1] = {0, 10, 12, 21, 24, 29};   ///< Each one's first mixer strip among the machines', and the end.
constexpr int outCount = firstOut[most];   ///< Mixer strips of all of them.
constexpr int lateOut = firstOut[machina];   ///< From here on the strips come after the 99€ page's, which were there first.

/// @brief One of its sounds: the note its cell plays it at, and which output it comes from (where its panel
///        sets that, as the unit comes).
struct Sound {
    const char* name;   ///< As its track shows it.
    int note;   ///< MIDI.
    int out;   ///< Which of the machine's outputs, from 0.
};
/// @brief One of its outputs: the cell's channel or channels.
struct Out {
    const char* id;     ///< In the strip's values' ids: "tr707.bass.level".
    const char* name;   ///< As its mixer strip shows it.
    /// The cell's output channel ...
    int left, right;    ///< ... and the right one; -1: one channel, in the middle.
};
/// @brief One machine: its names, its sounds and its outputs.
struct Machine {
    const char* id;     ///< The prefix of its values, and its cell's program.
    const char* key;    ///< In its cell's values' ids: "tr707.t7.trim".
    const char* name;   ///< The unit's, on its tab.
    const char* tag;    ///< Short, before its outputs' names: "707 BASS".
    const Sound* sounds;   ///< @c soundCount of them, in the order of its tracks.
    int soundCount;   ///< At most @ref tracksEach.
    const Out* outs;   ///< As many as @ref outsOf says, in the order of its strips.
    bool routed;        ///< Its panel sets which output a sound goes to, as the unit did.
};

/// @name The machines' tables
/// Each one's sounds in the order of its tracks, and its outputs in the order of its strips.
/// @{
inline constexpr Sound tr707Sounds[] = {
    {"BASS 1", 35, 0}, {"BASS 2", 36, 0}, {"SNARE 1", 38, 1}, {"SNARE 2", 40, 1}, {"LOW TOM", 41, 2}, {"MID TOM", 45, 3}, {"HI TOM", 48, 4},
    {"RIM", 37, 5}, {"COWBELL", 56, 5}, {"CLAP", 39, 6}, {"TAMB", 54, 6}, {"HAT", 42, 7}, {"HAT OPEN", 46, 7}, {"CRASH", 49, 8}, {"RIDE", 51, 9}};
inline constexpr Out tr707Outs[] = {{"bass", "BASS", 0, -1}, {"snare", "SNARE", 1, -1}, {"low", "LOW TOM", 2, -1}, {"mid", "MID TOM", 3, -1},
                                    {"hi", "HI TOM", 4, -1}, {"rim", "RIM/COW", 5, -1}, {"clap", "CLAP", 6, -1}, {"hat", "HI-HAT", 7, -1},
                                    {"crash", "CRASH", 8, -1}, {"ride", "RIDE", 9, -1}};

inline constexpr Sound hr16bSounds[] = {
    {"KICK", 35, 0}, {"SNARE", 38, 0}, {"CLOSED", 42, 0}, {"MID HAT", 44, 0}, {"OPEN", 46, 0}, {"CLAPS", 39, 0}, {"TOM 1", 48, 0}, {"TOM 2", 45, 0},
    {"TOM 3", 41, 0}, {"TOM 4", 63, 0}, {"RIDE", 51, 0}, {"CRASH", 49, 0}, {"PERC 1", 65, 0}, {"PERC 2", 62, 0}, {"PERC 3", 67, 0}, {"PERC 4", 68, 0}};
inline constexpr Out hr16bOuts[] = {{"out1", "OUT 1", 0, 1}, {"out2", "OUT 2", 2, 3}};
inline constexpr Sound r100Sounds[] = {
    {"BD 1", 38, 0}, {"SD 1", 40, 1}, {"TOM HI", 45, 2}, {"TOM MID", 48, 3}, {"TOM LO", 52, 4}, {"HH CLOSE", 44, 5}, {"RIDE 1", 54, 6}, {"CRASH 1", 49, 7},
    {"BD 2", 36, 0}, {"SD 2", 41, 1}, {"COWBELL", 65, 2}, {"CLAPS", 42, 3}, {"SHAKER", 60, 4}, {"HH OPEN", 46, 5}, {"RIDE 2", 56, 6}, {"CRASH 2", 51, 7},
    {"BD 3", 37, 0}, {"SD 3", 39, 1}, {"AGOGO", 63, 2}, {"CONGA", 55, 3}, {"TAMB", 72, 4}, {"TIMBALE", 68, 5}, {"CLAVES", 84, 6}, {"CHINA", 58, 7}};
inline constexpr Out r100Outs[] = {
    {"out1", "OUT 1", 0, -1}, {"out2", "OUT 2", 1, -1}, {"out3", "OUT 3", 2, -1}, {"out4", "OUT 4", 3, -1},
    {"out5", "OUT 5", 4, -1}, {"out6", "OUT 6", 5, -1}, {"out7", "OUT 7", 6, -1}, {"out8", "OUT 8", 7, -1},
    {"stereo", "STEREO", 8, 9}};
inline constexpr Sound ry30Sounds[] = {   // two banks of the unit's pads, A to L: any voice can be on any
    {"TOM 1", 47, 0}, {"TOM 2", 45, 0}, {"TOM 3", 43, 0}, {"OPEN", 46, 0}, {"RIDE CUP", 53, 0}, {"SIDE", 37, 0}, {"KICK", 36, 0}, {"SNARE", 38, 0},
    {"TOM 4", 41, 0}, {"CLOSED", 42, 0}, {"CRASH", 49, 0}, {"SHAKER", 82, 0}, {"HEEL", 71, 0}, {"SLAP", 72, 0}, {"CLAVE", 75, 0}, {"BNG HI", 60, 0},
    {"BNG LO", 61, 0}, {"AGO LO", 68, 0}, {"MUTE", 62, 0}, {"CGA HI", 63, 0}, {"CGA LO", 64, 0}, {"TMB LO", 66, 0}, {"TMB HI", 65, 0}, {"AGO HI", 67, 0}};
inline constexpr Out ry30Outs[] = {{"stereo", "STEREO", 0, 1}, {"indiv1", "INDIV 1", 2, -1}, {"indiv2", "INDIV 2", 3, -1}};

inline constexpr Sound machinaSounds[] = {   // sixteen tracks, any drum on any: set on its panel
    {"TRACK 1", 36, 0}, {"TRACK 2", 37, 0}, {"TRACK 3", 38, 0}, {"TRACK 4", 39, 0}, {"TRACK 5", 40, 0}, {"TRACK 6", 41, 0}, {"TRACK 7", 42, 0}, {"TRACK 8", 43, 0},
    {"TRACK 9", 44, 0}, {"TRACK 10", 45, 0}, {"TRACK 11", 46, 0}, {"TRACK 12", 47, 0}, {"TRACK 13", 48, 0}, {"TRACK 14", 49, 0}, {"TRACK 15", 50, 0}, {"TRACK 16", 51, 0}};
inline constexpr Out machinaOuts[] = {{"main", "MAIN", 0, 1}, {"c", "OUT C", 2, -1}, {"d", "OUT D", 3, -1}, {"e", "OUT E", 4, -1}, {"f", "OUT F", 5, -1}};
/// @}

/// @brief The machines, by @c Id.
inline constexpr Machine list[machines] = {
    {"tr707", "t7", "TR-707", "707", tr707Sounds, static_cast<int>(sizeof tr707Sounds / sizeof tr707Sounds[0]), tr707Outs, false},
    {"hr16b", "hr", "HR-16:B", "HR16", hr16bSounds, static_cast<int>(sizeof hr16bSounds / sizeof hr16bSounds[0]), hr16bOuts, true},
    {"r100", "kr", "R-100", "R100", r100Sounds, static_cast<int>(sizeof r100Sounds / sizeof r100Sounds[0]), r100Outs, true},
    {"ry30", "ry", "RY30", "RY30", ry30Sounds, static_cast<int>(sizeof ry30Sounds / sizeof ry30Sounds[0]), ry30Outs, true},
    {"machina", "ma", "MACHINA", "MA", machinaSounds, static_cast<int>(sizeof machinaSounds / sizeof machinaSounds[0]), machinaOuts, true},
};

constexpr int outsOf(int machine) { return firstOut[machine + 1] - firstOut[machine]; }   ///< @brief How many outputs, and so mixer strips, machine @p machine has.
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

/// @brief The machine whose room machine track @p slot (0 to @ref trackCount) is in, one still to come perhaps.
constexpr int machineOfTrack(int slot) { return slot / tracksEach; }
/// @brief The sound machine track @p slot plays; null: it has none so far.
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
/// @brief Whether machine @p machine is there; false for a number that is none. The control thread, only.
inline bool here(int machine) { return machine >= 0 && machine < machines && now()[static_cast<std::size_t>(machine)]; }

/// @brief What its tab's record says it was made from ("cell:tr707"), apart from the sample packs' names.
inline std::string tabMachine(int machine) { return std::string("cell:") + list[machine].id; }
/// @brief The machine a tab's record names, as @ref tabMachine wrote it; -1 when it is none.
inline int ofTab(const std::string& tabMachine) { return tabMachine.rfind("cell:", 0) == 0 ? find(tabMachine.substr(5)) : -1; }

}  // namespace drm
