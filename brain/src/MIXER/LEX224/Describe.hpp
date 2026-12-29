#pragma once

/// @file Describe.hpp
/// @brief What the lex224 cell says it is: its values and meters (the tests have them too).
///
/// The remote's faders are cells in the 224XL's memory, and what one is depends on the program; the names
/// here are the reverbs' own, and panel.lua has each program's (pages.lua). The original 224's controls
/// are the same first ones, on the same 0..255.
#include "runtime/Cell.hpp"

namespace lex {

constexpr int originals = 6;         ///< The 224's programs, the first
constexpr int programCount = 28;     ///< ... then the 224XL's 22
constexpr int startProgram = 2;      ///< Large Hall B

/// @brief A fader: the cell of the XL's memory it is.
struct Fader {
    const char* id;
    const char* label;
    int cell;
};
constexpr Fader faders[] = {
    {"lf", "LF DECAY", 0}, {"mid", "MID DECAY", 1}, {"xover", "CROSSOVER", 2}, {"treble", "TREBLE DECAY", 3},
    {"depth", "DEPTH", 4}, {"predelay", "PREDELAY", 5}, {"lf.stop", "LF STOP", 6}, {"mid.stop", "MID STOP", 7},
    {"chorus", "CHORUS", 8}, {"hf", "HF BANDWIDTH", 9}, {"diffusion", "DIFFUSION", 10}, {"definition", "DEFINITION", 11},
    {"level1", "LEVEL 1", 12}, {"level2", "LEVEL 2", 13}, {"level3", "LEVEL 3", 14},
    {"level4", "LEVEL 4", 15}, {"level5", "LEVEL 5", 16}, {"level6", "LEVEL 6", 17},
    {"delay1", "DELAY 1", 18}, {"delay2", "DELAY 2", 19}, {"delay3", "DELAY 3", 20},
    {"delay4", "DELAY 4", 21}, {"delay5", "DELAY 5", 22}, {"delay6", "DELAY 6", 23},
    {"aux1", "AUX 1", 24}, {"aux2", "AUX 2", 25}, {"aux3", "AUX 3", 26},
    {"aux4", "AUX 4", 27}, {"aux5", "AUX 5", 28}, {"aux6", "AUX 6", 29},
    {"pan1", "PAN 1", 30}, {"pan2", "PAN 2", 31}, {"pan3", "PAN 3", 32},
    {"pan4", "PAN 4", 33}, {"pan5", "PAN 5", 34}, {"pan6", "PAN 6", 35},
    {"extra1", "EXTRA 1", 36}, {"extra2", "EXTRA 2", 37}, {"extra3", "EXTRA 3", 38},
    {"extra4", "EXTRA 4", 39}, {"extra5", "EXTRA 5", 40},
    {"size", "SIZE", 43}, {"size2", "SIZE 2", 44}, {"stop.delay", "STOP DELAY", 45}};
constexpr int faderCount = static_cast<int>(sizeof faders / sizeof faders[0]);

enum ParamId {
    pMix, pInput, pSpace, pDirt, pLevel,
    pFader,                                   ///< The faders, in their table's order
    pRate = pFader + faderCount, pStep, pResponse,
    pProgram, pMotion, pOptimize, pFilters, pDark, pSpill, pSpillTime, pLeft, pRight,
    paramCount
};
enum MeterId { mIn, mOut, mA, mB, mC, mD, meterCount };

constexpr const char* programNames[programCount] = {
    "SMALL HALL B", "VOCAL PLATE", "LARGE HALL B", "ACOUSTIC CHAMBER", "PERC PLATE A", "SMALL HALL A",
    "CONCERT HALL", "BRIGHT HALL", "DARK HALL", "PLATE", "ROOM", "RICH CHAMBER", "SMALL ROOM", "CHAMBER",
    "DARK CHAMBER", "INVERSE ROOM", "SMALL PLATE", "CD PLATE A", "CD PLATE B", "RICH PLATE", "CHORUS+ECHO",
    "RESON. CHORDS", "MULTIBAND DLY", "HALL / HALL", "PLATE / PLATE", "PLATE / HALL", "PLATE / CHORUS", "RICH SPLIT"};

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "lex224");
    d.instances = 1;
    cell::setCategory(d, "reverb");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "mix", "MIX", "INSERT", 0.0f, 1.0f, 0.35f);
    cell::addParam(d, "input", "INPUT", "UNIT", -36.0f, 12.0f, 0.0f);
    cell::addParam(d, "space", "SPACE", "UNIT", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "dirt", "DIRT", "UNIT", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "level", "LEVEL", "INSERT", -24.0f, 24.0f, 0.0f);
    for (const Fader& f : faders) cell::addFollowing(d, f.id, f.label, "FADERS", 255);
    cell::addParam(d, "mod.rate", "MOD RATE", "224", 1.0f, 16.0f, 2.0f);
    cell::addParam(d, "mod.depth", "MOD DEPTH", "224", 1.0f, 16.0f, 1.0f);
    cell::addParam(d, "response", "RESPONSE", "224", 1.0f, 16.0f, 5.0f);
    cell::addParam(d, "program", "PROGRAM", "UNIT", 0.0f, static_cast<float>(programCount - 1), static_cast<float>(startProgram));
    cell::addOption(d, "motion", "MOD ENHANCE", "UNIT", {}, 1, cell::toggle);
    cell::addOption(d, "optimize", "DECAY OPT", "UNIT", {}, 1, cell::toggle);
    cell::addOption(d, "filters", "FILTERS", "UNIT", {"FIXED", "FOLLOW"}, 0, cell::toggle);
    cell::addOption(d, "dark", "DARK HALL", "UNIT", {"STABLE", "RUNAWAY"}, 0, cell::toggle);
    cell::addOption(d, "spill", "SPILLOVER", "INSERT", {}, 0, cell::toggle);
    cell::addParam(d, "spill.time", "SPILL TIME", "INSERT", 0.5f, 10.0f, 3.0f);
    cell::addFollowing(d, "out.l", "LEFT", "UNIT", 3);
    cell::addFollowing(d, "out.r", "RIGHT", "UNIT", 3);
    for (const char* id : {"in", "out", "a", "b", "c", "d"}) cell::addMeter(d, id, cell::level);
}

}  // namespace lex
