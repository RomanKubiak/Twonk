#pragma once

#include "UI/View.hpp"

#include <bitset>

/// @file LiveKeys.hpp
/// @brief What the MIDI controllers are playing now, for the keyboards and wheels on screen.
///
/// @ref LivePlay writes it from the MIDI input threads (the notes held, the last pitch bend and
/// mod wheel); the App says every frame which instrument they play (`setShown`). A view
/// lights the keys of its keyboard and moves its wheels when `playing` says the controllers
/// play it. A change of instrument lets go of the notes shown (their note-offs still go where
/// they belong).
namespace live {

/// @brief Whether the controllers play @p target now. UI thread.
bool playing(const View::LiveTarget& target);
/// @brief Whether a controller holds @p note (0-127) down now.
bool held(int note);
/// @brief Every note held now.
std::bitset<128> heldNotes();
/// @brief The last pitch bend, -1..1 (0 the middle).
float bend();
/// @brief The last mod wheel (CC 1), 0..1.
float mod();

/// @brief A view's wheels following the controller's: each count seen, so a wheel moved on the
///        screen stays where it was put until the controller moves again.
struct Follow {
    /// @brief How often the bend had moved when @ref follow last looked.
    unsigned bendSeen = 0, modSeen = 0;   ///< the same of the mod wheel
};
/// @brief When the controllers play @p target and moved a wheel since the last call, put it in
///        @p pitch (0..1, 0.5 the middle) or @p mod (0..1); either may be null. Returns whether
///        the controller's bend is off the middle now (a wheel on screen shouldn't spring back).
bool follow(Follow& f, const View::LiveTarget& target, float* pitch, float* mod);

// --- fed by the App and LivePlay ----------------------------------------------------------------
/// @brief What the controllers play now (App, every frame).
void setShown(const View::LiveTarget& target);
void noteOn(int note);
void noteOff(int note);
void allOff();
void setBend(int value14);   ///< 0..16383
void setMod(int value7);     ///< 0..127

}  // namespace live
