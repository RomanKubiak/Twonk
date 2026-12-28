#pragma once

/// @file Describe.hpp
/// @brief What the machina cell says it is: its sixteen tracks, their values, outputs and meters (its test has them too).
#include <cstdio>

#include "Cell.hpp"

namespace ma {

constexpr int tracks = 16, channels = 6;   ///< MAIN left and right, then C, D, E and F.
constexpr int firstNote = 36;

/// @brief A drum: the number machina::makeDrum has for it (the Machinedrum's), its name, and how many steps of its
///        PTCH knob go to an octave (0: it has no pitch).
struct Model {
    int machine;
    const char* name;
    float octave;
};
constexpr Model models[] = {   // kept in sessions: add at the end
    {0, "OFF", 0},
    {1, "GND SN", 16}, {2, "GND NS", 0}, {3, "GND IM", 0},
    {16, "TRX BD", 64}, {17, "TRX SD", 130}, {18, "TRX XT", 64}, {19, "TRX CP", 0}, {20, "TRX RS", 130}, {21, "TRX CB", 430}, {22, "TRX CH", 0},
    {23, "TRX OH", 0}, {24, "TRX CY", 0}, {25, "TRX MA", 0}, {26, "TRX CL", 85}, {27, "TRX XC", 64}, {28, "TRX B2", 64},
    {32, "EFM BD", 32}, {33, "EFM SD", 51.2f}, {34, "EFM XT", 64}, {35, "EFM CP", 23.3f}, {36, "EFM RS", 32}, {37, "EFM CB", 51.2f},
    {38, "EFM HH", 51.2f}, {39, "EFM CY", 51.2f}};
constexpr int modelCount = static_cast<int>(sizeof models / sizeof models[0]);

/// @brief A track's values, one track after another behind the trim: its drum, the drum's eight knobs, then the
///        effects in machina::Track's order (the last of them the volume), pan and output.
enum Of { oModel, oSynth, oEffect = oSynth + 8, oPan = oEffect + 10, oOut, perTrack };
enum ParamId { pTrim, pTrack, paramCount = pTrack + tracks * perTrack };
constexpr int at(int track, int of) { return pTrack + track * perTrack + of; }

/// @brief The kit it comes with: a model by its place in the list, its knobs and its pan.
struct Start {
    int model;
    float knob[8];
    float pan;
};
constexpr Start kit[tracks] = {
    {4, {58, 72, 20, 40, 32, 0, 0, 0}, 0},     // TRX BD
    {5, {64, 60, 24, 48, 24, 64, 64, 0}, 0},   // TRX SD
    {7, {64, 64, 0, 64, 64, 32, 64, 64}, 0},   // TRX CP
    {8, {80, 40, 0, 0, 0, 0, 0, 0}, -12},      // TRX RS
    {10, {40, 24, 32, 100, 24, 0, 0, 0}, 10},  // TRX CH
    {11, {64, 40, 32, 100, 24, 0, 0, 0}, 10},  // TRX OH
    {12, {64, 64, 64, 64, 64, 64, 0, 0}, -14}, // TRX CY
    {9, {64, 40, 20, 0, 64, 0, 0, 0}, 16},     // TRX CB
    {6, {24, 64, 12, 48, 20, 0, 0, 0}, 20},    // TRX XT
    {6, {52, 60, 12, 48, 20, 0, 0, 0}, 0},
    {6, {78, 56, 12, 48, 20, 0, 0, 0}, -20},
    {14, {64, 40, 0, 32, 64, 0, 0, 0}, -24},   // TRX CL
    {13, {0, 40, 32, 64, 0, 0, 64, 0}, 24},    // TRX MA
    {17, {36, 72, 32, 32, 40, 32, 48, 0}, 0},  // EFM BD
    {18, {64, 56, 90, 52, 32, 64, 40, 20}, 0}, // EFM SD
    {23, {90, 24, 0, 0, 64, 64, 64, 0}, 12},   // EFM HH
};
constexpr float outputGain = 1.4f;   ///< A TRX bass drum at velocity 100 peaks at about -3 dBFS.

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "machina");
    d.instances = 1;
    cell::setCategory(d, "drum machine");
    cell::setAudio(d, 0, channels, 0, 0);
    cell::setMidi(d, cell::midiNote, 0);
    cell::addParam(d, "trim", "TRIM", "OUTPUT", -24.0f, 12.0f, 0.0f);
    static constexpr const char* effects[10][2] = {{"amd", "AMD"}, {"amf", "AMF"}, {"eqf", "EQF"}, {"eqg", "EQG"}, {"fltf", "FLTF"},
                                                   {"fltw", "FLTW"}, {"fltq", "FLTQ"}, {"srr", "SRR"}, {"dist", "DIST"}, {"vol", "VOL"}};
    static constexpr float plain[10] = {0, 0, 64, 64, 0, 127, 0, 0, 0, 127};
    for (int t = 0; t < tracks; ++t) {
        char id[24], group[24], label[8];
        const auto name = [&](const char* what) {
            std::snprintf(id, sizeof id, "t%d.%s", t + 1, what);
            return id;
        };
        std::snprintf(group, sizeof group, "TRACK %d", t + 1);
        const Start& s = kit[t];
        cell::addParam(d, name("model"), "DRUM", group, 0.0f, static_cast<float>(modelCount - 1), static_cast<float>(s.model), cell::slider);
        for (int k = 0; k < 8; ++k) {
            char what[8];
            std::snprintf(what, sizeof what, "s%d", k + 1);
            std::snprintf(label, sizeof label, "SYN %d", k + 1);
            cell::addParam(d, name(what), label, group, 0.0f, 127.0f, s.knob[k]);
        }
        for (int e = 0; e < 10; ++e) cell::addParam(d, name(effects[e][0]), effects[e][1], group, 0.0f, 127.0f, plain[e]);
        cell::addParam(d, name("pan"), "PAN", group, -64.0f, 63.0f, s.pan);
        cell::addOption(d, name("out"), "OUTPUT", group, {"MAIN", "C", "D", "E", "F"}, 0);
    }
    for (int t = 0; t < tracks; ++t) {
        char id[24];
        std::snprintf(id, sizeof id, "t%d", t + 1);
        cell::addMeter(d, id, cell::level);
    }
}

}  // namespace ma
