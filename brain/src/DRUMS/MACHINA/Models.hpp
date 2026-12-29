#pragma once

/// @file Models.hpp
/// @brief The drums the machina cell has and how its values lie, for the cell, its test and the core's parameter locks.

namespace ma {

constexpr int tracks = 16, channels = 6;   ///< MAIN left and right, then C, D, E and F.
constexpr int firstNote = 36;

/// @brief A drum: the number machina::makeDrum has for it (the Machinedrum's), its name, and how many steps of its
///        PTCH knob go to an octave (0: it has no pitch).
struct Model {
    int machine;
    const char* name;
    float octave;
    const char* knobs = "";   ///< Their names, as its panel has them.
};
constexpr Model models[] = {   // kept in sessions: add at the end
    {0, "OFF", 0},
    {1, "GND SN", 16, "PTCH DEC RAMP RDEC"},
    {2, "GND NS", 0, "DEC"},
    {3, "GND IM", 0, "UP UVAL DOWN DVAL"},
    {16, "TRX BD", 64, "PTCH DEC RAMP RDEC STRT NOIS HARM CLIP"},
    {17, "TRX SD", 130, "PTCH DEC BUMP BENV SNAP TONE TUNE CLIP"},
    {18, "TRX XT", 64, "PTCH DEC RAMP RDEC DAMP DIST DTYP"},
    {19, "TRX CP", 0, "CLPY TONE HARD RICH RATE ROOM RSIZ RTUN"},
    {20, "TRX RS", 130, "PTCH DEC DIST"},
    {21, "TRX CB", 430, "PTCH DEC ENH DAMP TONE BUMP"},
    {22, "TRX CH", 0, "GAP DEC HPF LPF MTAL"},
    {23, "TRX OH", 0, "GAP DEC HPF LPF MTAL"},
    {24, "TRX CY", 0, "RICH DEC TOP TTUN SIZE PEAK"},
    {25, "TRX MA", 0, "ATT SUS REV DAMP RATL RTYP TONE HARD"},
    {26, "TRX CL", 85, "PTCH DEC DUAL ENH TUNE CLIC"},
    {27, "TRX XC", 64, "PTCH DEC RAMP RDEC DAMP DIST DTYP"},
    {28, "TRX B2", 64, "PTCH DEC RAMP HOLD TICK NOIS DIRT DIST"},
    {32, "EFM BD", 32, "PTCH DEC RAMP RDEC MOD MFRQ MDEC MFB"},
    {33, "EFM SD", 51.2f, "PTCH DEC NOIS NDEC MOD MFRQ MDEC HPF"},
    {34, "EFM XT", 64, "PTCH DEC RAMP RDEC MOD MFRQ MDEC CLIC"},
    {35, "EFM CP", 23.3f, "PTCH DEC CLPS CDEC MOD MFRQ MDEC HPF"},
    {36, "EFM RS", 32, "PTCH DEC MOD HPF SNAR SPTC SDEC SMOD"},
    {37, "EFM CB", 51.2f, "PTCH DEC SNAP FB MOD MFRQ MDEC"},
    {38, "EFM HH", 51.2f, "PTCH DEC TREM TFRQ MOD MFRQ MDEC FB"},
    {39, "EFM CY", 51.2f, "PTCH DEC FB HPF MOD MFRQ MDEC"}};
constexpr int modelCount = static_cast<int>(sizeof models / sizeof models[0]);

/// @brief A track's values, one track after another behind the trim: its drum, the drum's eight knobs, then the
///        effects in machina::Track's order (the last of them the volume), pan and output.
enum Of { oModel, oSynth, oEffect = oSynth + 8, oPan = oEffect + 10, oOut, perTrack };

}  // namespace ma
