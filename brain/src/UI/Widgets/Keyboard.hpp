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
    /// @brief The lowest note it can play: a white key, C0 to start with.
    int low = 12, high = 127;  ///< the highest: a white key, G9 to start with
    int whites = 15;           ///< the white keys it shows when there is room (fewer when there isn't)
    int octave = 3;            ///< the lowest C shown: C<octave>; < and > move it
    bool chord = false;        ///< every finger on it plays (else the last one that went down, sliding legato)
    int pointer = -1;          ///< the key played the last frame: the pointer's, or without @ref chord the last finger's
    bool fingerLast = false;   ///< a finger past the first went down on it after the pointer
    int follow = -1;           ///< a note to bring into view, the next frame it is drawn (a controller's)
    std::bitset<128> played;   ///< a controller's notes, the last frame
};

/// @brief What happened on a keyboard this frame.
struct KeyboardResult {
    std::bitset<128> held;   ///< the keys held down on the screen now
    int pressed = -1;        ///< the key the pointer (or that finger) went down on, or slid onto, this frame
    int down = -1;           ///< the key the pointer went down on this frame (not a slide)
    int tapped = -1;         ///< the key a tap was let go on this frame
};

/// @brief Dark bed, white keys with rounded bottoms, black keys over them: @ref Keyboard::whites
///        of them from C<octave> (at least 36 px a key: fewer on a small screen). When the range
///        is wider than that, < and > at the ends move it an octave at a time. Keys in @p lit
///        (a sequencer's note, a MIDI controller's) and those held on the screen are lit.
KeyboardResult keyboard(const char* id, ImVec2 pos, ImVec2 size, Keyboard& kb, const std::bitset<128>& lit);

/// @brief A wheel in a dark well, its ridges moving with the value (0..1), its label under it.
///        @p spring takes it back to the middle when let go. Returns whether it was moved by hand
///        (or sprang back) this frame.
bool wheel(const char* id, ImVec2 pos, ImVec2 size, float& value, bool spring, const char* label,
           ImU32 labelColour = IM_COL32(242, 244, 255, 255));

}  // namespace widgets
