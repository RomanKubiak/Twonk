#pragma once

#include "MIDI/LiveKeys.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/Keyboard.hpp"

#include <array>

/// @file EvolverView.hpp
/// @brief The EVO page: the Evolver's front panel.

class EvolverLink;
class Parameters;
class Parameter;

/// @brief The EVO screen: the Mono Evolver keyboard's front panel, for up to four Evolvers.
///
/// The controls sit where the instrument has them - envelope 3, the LFOs, the display, the
/// misc parameters and the modulators on top; the oscillators, noise and input, the lowpass
/// filter, the amplifier, the highpass, feedback, distortion, delay and output hack below -
/// with a keyboard and the two wheels underneath. Like the hardware, the selector buttons
/// choose what the shared knobs edit: which oscillator, LFO, delay tap or modulation slot.
///
/// Every knob is a program parameter of the chosen unit (A and B the Teensy's instances, C
/// and D external Evolvers). A turn sends the Evolver's Program Parameter SysEx; a parameter
/// or edit buffer coming back from the unit moves the knob - see @ref EvolverLink.
class EvolverView : public View {
public:
    /// @brief Over the registry with the units' parameters and the link they are sent by (not owned).
    EvolverView(Parameters& params, EvolverLink& link);

    const char* name() const override { return "EVO"; }
    /// @brief The Evolver's blue.
    TabColours tabColours() const override { return {{IM_COL32(42, 92, 200, 255)}, 1}; }
    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief The sequencer (true) or the keyboard in the bottom part, as the launch options ask.
    void setSequencerShown(bool on) { showSequencer = on; }
    /// @brief Show parameter @p number of @p unit on the display, as one that just changed.
    void showParam(int unit, int number);

private:
    /// @brief Parameter @p number of the chosen unit ("evo.<unit>.<number>"), found once.
    Parameter* param(int number);
    /// @brief The raw value of parameter @p number of the chosen unit.
    int value(int number);
    /// @brief Set parameter @p number of the chosen unit, and show it.
    void set(int number, int raw);

    /// @brief A knob for program parameter @p number, a cell at @p pos of @p size.
    void knob(int number, const char* label, ImVec2 pos, ImVec2 size);
    /// @brief A knob over part of a parameter's range (the amount of a placed or key-synced
    ///        value), shown with @p text: @p get and @p put translate.
    template <typename Get, typename Put>
    void knobPart(const char* id, const char* label, const char* text, int lo, int hi, ImVec2 pos, ImVec2 size, Get get, Put put);
    /// @brief A panel key with its LED beside it; @return whether it was tapped.
    bool key(const char* id, ImVec2 centre, float scale, bool lit, bool blueLed = false);
    /// @brief A box with its title, as the panel's sections are printed.
    void section(ImVec2 p0, ImVec2 p1, const char* title, float scale);

    void drawKeyboard(ImVec2 pos, ImVec2 size, float scale);
    /// @brief The Evolver's four sequences of sixteen steps, in the keyboard's place: each row
    ///        its destination and sixteen bars, rst and off on a tab over each step.
    void drawSequencer(ImVec2 pos, ImVec2 size, float scale);
    /// @brief Step @p step (0 - 63) of the chosen unit's sequencer.
    Parameter* stepParam(int step);

    Parameters& params;
    EvolverLink& link;
    std::array<std::array<Parameter*, 128>, 4> bound{};
    std::array<std::array<Parameter*, 64>, 4> boundSteps{};
    bool showSequencer = false;   ///< the sequencer in the keyboard's place
    bool bindDone = false;

    int unit = 0;              ///< A - D
    int osc = 0;               ///< the oscillator the knobs edit
    int lfo = 0;
    int delayTap = 0;
    int modSlot = 0;           ///< 0 - 3 the general slots; 4 the fixed routes (MISC)
    int fixedRoute = 0;        ///< which fixed route MISC shows
    int misc = 0;              ///< the misc parameter the VALUE knob edits
    int shownUnit = -1, shownParam = -1;
    std::array<int, 4> transpose{};             ///< -2 .. +2 octaves, per unit
    std::array<int, 4> masterVolume{100, 100, 100, 100};
    int heldKey = -1;          ///< the keyboard's sounding note
    float pitchWheel = 0.5f, modWheel = 0.0f;
    widgets::Keyboard keys{12, 127, 22, 2};   ///< C0 - G9, 22 white keys from C2
    live::Follow follow;       ///< the wheels following a MIDI controller
};
