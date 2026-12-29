#pragma once

#include "Audio.hpp"
#include "Plugin.hpp"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <vector>

/// @file SessionScreen.hpp
/// @brief The phone's main screen once in a session: the eight slots, the transport, and the input.
///
/// Drawn in the plugin's own neon (Neon.hpp), for a finger rather than a mouse: every button is at
/// least a fingertip tall, and the layout is worked out afresh from the width, one column of slots
/// on a phone held upright when they are tall enough to read, two otherwise.
class SessionScreen final : public juce::Component {
public:
    SessionScreen(TelepathyPlugin& plugin, AudioEngine& audio);

    std::function<void()> onLeave;     ///< LEAVE was pressed
    std::function<void()> onLog;       ///< LOG was pressed: show or hide the log
    std::function<void()> onChanged;   ///< a setting changed that should be kept

    /// @brief Whether the log is shown over the slots, which LOG's light follows.
    void setLogShown(bool shown) { logShown = shown; }

    /// @brief Where the log goes when it is shown: over the slots.
    juce::Rectangle<int> logArea() const { return slotsArea; }

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    enum What { leave, log, playStop, followed, slower, faster, lead, bars, source, send, monitor, mute, solo, pick, rescan, close };

    struct Button {
        juce::Rectangle<int> area;
        juce::String label;
        juce::Colour colour;
        bool lit = false;
        What what = leave;
        int which = 0;
    };

    void paintSlot(juce::Graphics& g, juce::Rectangle<int> area, int index);
    void paintPicker(juce::Graphics& g);
    void paintButton(juce::Graphics& g, const Button& b, int size) const;
    void press(const Button& b);
    Button& add(juce::Rectangle<int> area, const juce::String& label, juce::Colour colour, bool lit, What what, int which = 0);

    TelepathyPlugin& plugin;
    AudioEngine& audio;
    std::vector<Button> buttons, pickerButtons;
    std::array<juce::Rectangle<int>, telepathy::maxSlots> gainBars{};
    juce::Rectangle<int> slotsArea;
    int dot = 2, buttonHigh = 40, dragging = -1;
    bool pickerOpen = false, logShown = false;
};
