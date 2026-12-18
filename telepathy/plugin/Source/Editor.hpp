#pragma once

#include "LoopPlayer.hpp"
#include "Neon.hpp"
#include "Plugin.hpp"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

/// @file Editor.hpp
/// @brief The panel: the GLITCH cell's night sky and neon pixels, over a session.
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
    /// @brief Something that can be pressed; what it does is decided by @ref what.
    struct Button {
        juce::Rectangle<int> area;
        juce::String label;
        juce::Colour colour;
        bool lit = false;
        int what = 0;         ///< @ref Does
        int which = 0;        ///< the row it belongs to, for the per-peer ones
    };

    /// @brief What a press does.
    enum Does { nothing, joinOrLeave, fetchEverything, sendEverything, lead, passInput, bars, mute, solo };

    void readSettings();
    void writeSettings();
    void layOut();
    void paintServer(juce::Graphics& g, juce::Rectangle<int> area);
    void paintSession(juce::Graphics& g, juce::Rectangle<int> area);
    void paintLoops(juce::Graphics& g, juce::Rectangle<int> area);
    void paintButton(juce::Graphics& g, const Button& b, int dot) const;
    void style(juce::TextEditor& field, const juce::String& hint, bool secret = false);

    TelepathyPlugin& plugin;

    juce::TextEditor hostField, portField, userField, passwordField;
    juce::Label hostLabel, portLabel, userLabel, passwordLabel;

    std::vector<Button> buttons;
    juce::Rectangle<int> serverArea, sessionArea, loopsArea;
    std::array<LoopPlayer::Entry, LoopPlayer::maxLoops> rows{};
    int rowCount = 0;
    std::vector<juce::Rectangle<int>> gainBars;   ///< one per row, dragged to set how loud it is
    int dragging = -1;

    TelepathyPlugin::Settings now;
    telepathy::Client::Status session;
    int dot = 2;   ///< the size of a letter's pixel, from the window's size

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TelepathyEditor)
};
