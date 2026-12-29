#pragma once

#include "imgui.h"

class Schaltwerk;

/// @file SchaltwerkView.hpp
/// @brief The Schaltwerk's front panel.

/// @brief The Schaltwerk's front panel (doepfer-schaltwerk-aufmacher.jpg), laid out for
///        the wide screen.
///
/// Its sections as on the panel: the 32 PATTERN buttons, the eight TRACK rows (ON, SELECT and
/// sixteen step buttons, each with its red LED), PATTERN BANK, PATTERN LINK, SONG BANK and SONG
/// NUMBER, the transport (START, STOP, CONT., TEMPO, CLIPBOARD, OK), the 2 x 16 display, the
/// DATA encoder and the sixteen menu buttons. Beside the green display the menu's parameters are
/// set out as the hardware cannot: every one of the group with its value, the one being edited
/// lit (a tap picks one, a drag across it changes it), and for NOTE and VELOC. all sixteen steps'
/// values as bars (a tap picks the step, a drag up or down sets it).
class SchaltwerkView {
public:
    /// @brief The panel of @p sequencer (not owned), Schaltwerk number @p number (from 1).
    SchaltwerkView(Schaltwerk& sequencer, int number) : sw(sequencer), number(number) {}
    /// @brief Draw it and pass on what is pressed. Every frame it is shown.
    void draw(ImVec2 pos, ImVec2 size);

private:
    /// @brief A panel button that lights up itself (@p led: -1 plain black, 0 off, 1 lit red,
    ///        2 dim red), @p capText printed on it, @p playing framed bright (the step the track is
    ///        on); @return whether it was pressed.
    bool button(const char* id, ImVec2 centre, ImVec2 size, int led, bool playing = false, const char* capText = nullptr);
    void drawStatus(ImVec2 a, ImVec2 b);   ///< the pattern, the song, the tempo, running or not
    void label(ImVec2 centre, const char* text, float size, ImU32 colour = 0, bool left = false);
    void section(ImVec2 a, ImVec2 b, const char* title, bool titleBelow = false);
    void screw(ImVec2 c, float r);
    void drawDisplay(ImVec2 a, ImVec2 b);
    void drawEncoder(ImVec2 c, float r);
    bool blink(double hz) const;

    Schaltwerk& sw;
    const int number;   ///< "SCHALTWERK 2"
    ImDrawList* dl = nullptr;
    float encoderAccum = 0.0f, cardAccum = 0.0f, barAccum = 0.0f;
};
