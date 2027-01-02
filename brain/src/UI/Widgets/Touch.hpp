#pragma once

#include "imgui.h"

#include <vector>

/// @file Touch.hpp
/// @brief More than one finger at once on the knobs, faders and sliders.
///
/// ImGui has one pointer, and the first finger on a screen is it. Every other finger goes
/// here: one landing on a knob, a fader or a slider claims that control and drags it as the
/// pointer would, until it lifts - so two faders, or a fader and a knob, move together.
/// A control held or tapped asks @ref hold or @ref button, which take either; the plain widgets' buttons stay the first finger's. Each screen's fingers are kept apart by the ImGui
/// context they belong to.
namespace widgets::touch {

/// @brief One finger past the first.
struct Finger {
    long long id = 0;   ///< SDL's, the same for as long as it is down
    ImGuiContext* context = nullptr;   ///< the screen it is on
    /// @brief Where it is, pixels.
    ImVec2 pos, start;                 ///< where it went down, pixels
    ImVec2 delta;                      ///< how far it moved since the last frame
    ImGuiID owner = 0;                 ///< the control it drags, 0 for none yet
    bool fresh = true;                 ///< went down since the last frame
    bool lifted = false;               ///< came up since the last frame (kept for that frame)
};

// --- the App feeds the fingers in (pixels on the screen's ImGui display) --------------------
void down(ImGuiContext* context, long long id, ImVec2 pos);
void move(ImGuiContext* context, long long id, ImVec2 pos);
void up(ImGuiContext* context, long long id, ImVec2 pos);
/// @brief After a screen's frame: deltas back to 0, lifted fingers let go of their controls.
void endFrame(ImGuiContext* context);

// --- the controls ask -----------------------------------------------------------------------
/// @brief The finger dragging the item just submitted, claiming one that went down on it this
///        frame; nullptr when none is. Call right after the item (its InvisibleButton).
const Finger* drag();
/// @brief What holds an item: the pointer, or a finger past the first.
struct Hold {
    bool held = false;    ///< a finger is on it
    bool began = false;   ///< went down on it this frame
    bool ended = false;   ///< was let go this frame
    ImVec2 pos;           ///< where it is, or was let go, pixels
    ImVec2 delta;         ///< how far it moved since the last frame
};
/// @brief The pointer on the item just submitted, or else the finger @ref drag gives: for a pad, a stick, a button that is
///        held. Call right after the item.
Hold hold();
/// @brief An InvisibleButton that another finger can tap too, while the first holds a key. @return tapped.
bool button(const char* id, ImVec2 size);
/// @brief Every finger on the item just submitted - for a control that takes several at once
///        (a keyboard: a chord), claiming those that went down on it this frame. Lifted ones
///        are left out.
std::vector<const Finger*> dragAll();
/// @brief A value kept for the finger's drag of its item: set to @p value when the finger is
///        fresh, kept from then on - where it started (a fader), or its unrounded value (a knob).
float* kept(const Finger& f, float value);
/// @brief The fingers past the first down on this screen now (for two-finger gestures).
std::vector<const Finger*> down();

}  // namespace widgets::touch
