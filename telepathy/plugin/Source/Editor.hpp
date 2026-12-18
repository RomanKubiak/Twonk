#pragma once

#include "Neon.hpp"
#include "Plugin.hpp"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <vector>

/// @file Editor.hpp
/// @brief The panel: the GLITCH cell's night sky and neon pixels, over a session.
///
/// There are two panels, not one, and never both at once. Before joining there is nothing worth
/// showing but where to join and as whom, and once in there is nothing worth showing about typing a
/// password again: mixing the two leaves a panel that is mostly disabled controls. @ref View says
/// which one is up, and it follows the session rather than anything the user clicks.
class TelepathyEditor final : public juce::AudioProcessorEditor {
public:
    explicit TelepathyEditor(TelepathyPlugin& plugin);
    ~TelepathyEditor() override;

    /// @brief Takes what has changed and redraws; the processor's timer calls this.
    void refresh();

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    /// @brief Which panel is up.
    enum class View { login, running };

    /// @brief Something that can be pressed; what it does is decided by @ref what.
    struct Button {
        juce::Rectangle<int> area;
        juce::String label;
        juce::Colour colour;
        bool lit = false;
        int what = 0;         ///< @ref Does
        int which = 0;        ///< which slot or which choice, for the ones that need it
        int size = 0;         ///< the pixel size of its label (0: the panel's)
    };

    /// @brief What a press does.
    enum Does { nothing, joinOrLeave, lead, passInput, bars, mute, solo, playStop, slower, faster, alertOk, alertCopy };

    /// @brief What the session says, which is what decides the view.
    View wanted() const;

    void readSettings();
    void writeSettings();
    void style(juce::TextEditor& field, const juce::String& hint, bool secret = false);
    void placeFields();

    void layOut();
    void layOutLogin();
    void layOutRunning();
    void paintLogin(juce::Graphics& g);
    void paintRunning(juce::Graphics& g);
    void paintSlot(juce::Graphics& g, juce::Rectangle<int> area, int index);
    void paintButton(juce::Graphics& g, const Button& b, int dot) const;
    /// @brief The login-failed alert, over everything: the client's report, word for word.
    void paintAlert(juce::Graphics& g);
    /// @brief Shows or hides the text fields: only on the login panel, and never under the alert.
    void showFields();
    juce::String whoText() const;       ///< who we are, where, and who keeps the time
    juce::String statusText() const;    ///< the round trip, the tempo, and the take going out
    juce::String warningText() const;   ///< the host's tempo against the session's, or ""
    /// @brief The width the login's labels take: the longest of them, and room after it.
    int labelWidth() const;
    void paintTitle(juce::Graphics& g, juce::Rectangle<int> area, int size) const;

    TelepathyPlugin& plugin;

    juce::TextEditor hostField, portField, userField, passwordField;

    std::vector<Button> buttons;
    juce::Rectangle<int> loginArea, headArea, slotsArea;
    /// @brief The running panel's rows, worked out with its buttons (@ref layOutRunning).
    juce::Rectangle<int> titleRow, whoArea, statusArea, takeBar, warnArea;
    int statusDot = 2;    ///< the status line's pixel size
    std::array<juce::Rectangle<int>, telepathy::maxSlots> gainBars{};

    TelepathyPlugin::Settings now;
    telepathy::Client::Status session;
    View view = View::login;
    int dot = 2;          ///< the size of a letter's pixel, from the window's size
    int dragging = -1;    ///< the slot whose gain is being dragged

    // the login-failed alert
    bool alertOpen = false;
    std::uint64_t alertSeen = 0;      ///< the client's alert count when it last opened
    juce::String alertText;           ///< what it shows, kept as it was when it opened
    std::vector<Button> alertButtons; ///< OK and COPY, the only things pressable while it is up

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TelepathyEditor)
};
