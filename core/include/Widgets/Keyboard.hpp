#pragma once

#include "imgui.h"

#include <bitset>

/// @file Keyboard.hpp
/// @brief The one music keyboard and the pitch / mod wheels every page uses (the Evolver's look).

namespace widgets {

/// @brief CONFIG > UI: every key shows its note name (else only the Cs, with their octave).
extern bool keyboardNoteNames;

/// @brief A keyboard's range and what it keeps between frames.
struct Keyboard {
    int low = 36, high = 72;   ///< the notes it can play, inclusive (begin and end on white keys)
    bool chord = false;        ///< every finger on it plays (else the pointer only, sliding legato)
    int scroll = 0;            ///< white keys scrolled past by < > when not all of them fit
    int pointer = -1;          ///< the pointer's key the last frame
};

/// @brief What happened on a keyboard this frame.
struct KeyboardResult {
    std::bitset<128> held;   ///< the keys held down on the screen now
    int pressed = -1;        ///< the key the pointer went down on, or slid onto, this frame
    int down = -1;           ///< the key the pointer went down on this frame (not a slide)
    int tapped = -1;         ///< the key a tap was let go on this frame
};

/// @brief Dark bed, white keys with rounded bottoms, black keys over them. When the range is too
///        wide for the room, < and > at the ends scroll it an octave at a time. Keys in @p lit
///        (a sequencer's note, a MIDI controller's) and those held on the screen are lit.
KeyboardResult keyboard(const char* id, ImVec2 pos, ImVec2 size, Keyboard& kb, const std::bitset<128>& lit);

/// @brief A wheel in a dark well, its ridges moving with the value (0..1), its label under it.
///        @p spring takes it back to the middle when let go. Returns whether it was moved by hand
///        (or sprang back) this frame.
bool wheel(const char* id, ImVec2 pos, ImVec2 size, float& value, bool spring, const char* label,
           ImU32 labelColour = IM_COL32(242, 244, 255, 255));

}  // namespace widgets
