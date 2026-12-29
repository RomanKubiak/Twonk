#pragma once

#include "imgui.h"

#include <array>

/// @file View.hpp
/// @brief What every page of the menu is.

/// @brief One screen selectable from the bottom menu bar.
class View {
public:
    virtual ~View() = default;

    /// @brief Short name shown on the menu bar tab.
    virtual const char* name() const = 0;

    /// @brief Another name the view answers to (for --view), or nullptr.
    virtual const char* alias() const { return nullptr; }

    /// @brief Colours of a tab: up to five bands drawn side by side, or none for the plain look.
    struct TabColours {
        std::array<ImU32, 5> bands{};  ///< left to right (top to bottom when @ref across)
        int count = 0;                 ///< bands in use; 0 = the plain tab
        bool across = false;           ///< stripes across the tab rather than bands side by side
    };
    /// @brief How the view's tab is coloured.
    virtual TabColours tabColours() const { return {}; }

    /// @brief What a MIDI controller's notes play while the view is shown (see LivePlay).
    struct LiveTarget {
        /// @brief Who plays them.
        enum Kind {
            none,         ///< nothing of its own: the instrument shown before goes on being played
            instrument,   ///< one of the core's engines: @ref target is a Seq1601::Target
            device,       ///< a MIDI destination: @ref destination (MidiHub's) on @ref channel (1-16)
            drums,        ///< the DRUMS page: the notes play the current kit tab's tracks
            taken,        ///< a note sequencer started from the keyboard: the notes play nothing themselves
        } kind = none;   ///< which of these; the members below are for some of them only
        int target = 0;   ///< with instrument: a Seq1601::Target
        /// @brief With device: MidiHub's destination, and the channel, 1-16.
        int destination = 0, channel = 1;   ///< 1-16
    };
    /// @brief What the controllers are to play while this is shown; asked every frame. UI thread.
    virtual LiveTarget liveTarget() const { return {}; }

    /// @brief Draw the view's content.
    /// @param pos  Top-left corner, in screen pixels.
    /// @param size Area available to the view, in pixels.
    virtual void draw(ImVec2 pos, ImVec2 size) = 0;

    /// @brief A view holding others under tabs of its own (MIX, NOTES): show the one called
    ///        @p name (its name or alias), if it holds it. @return whether it did.
    virtual bool selectInside(const char* name) { (void)name; return false; }
    /// @brief The name of what is on screen: this view's, or the one it shows inside it.
    virtual const char* shownName() const { return name(); }
    /// @brief Its tab tapped while it is already showing: back to where the view starts (the MIX
    ///        tab: the mixer, an effects page it had open closed).
    virtual void home() {}
    /// @brief Another view is shown now: whatever a finger still held on this one is let go.
    virtual void left() {}
};
