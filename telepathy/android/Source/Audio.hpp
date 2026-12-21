#pragma once

#include "Plugin.hpp"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <functional>

/// @file Audio.hpp
/// @brief The phone's sound: an Android audio device (Oboe) driving the plugin's own processor.
///
/// The session is the plugin's: @ref TelepathyPlugin keeps the slots, fetches and plays the other
/// peers' loops on the bar grid, records the input a whole number of bars at a time and sends it, and
/// keeps a transport of its own that follows the session's leader - all of it exactly as in the VST
/// and the standalone. What is here is only the part a phone has and a plugin host does not: the
/// device, which input it listens to, and how loud that is.
class AudioEngine final : private juce::AudioIODeviceCallback {
public:
    using Logger = std::function<void(const juce::String&)>;

    AudioEngine(TelepathyPlugin& plugin, Logger log);
    ~AudioEngine() override;

    /// @brief Opens the device: with an input when @p withInput (the microphone was allowed), and
    ///        listening to @p input if that is still there, else to the system's default.
    void start(bool withInput, const juce::String& input);

    /// @brief The inputs there are, as Android names them ("<product> built-in microphone", "<product>
    ///        USB device", ...).
    juce::StringArray inputs() const;

    /// @brief The input listened to now; "" when there is none.
    juce::String input() const;

    /// @brief Listens to @p name instead; false (and said in the log) when it cannot.
    bool choose(const juce::String& name);

    /// @brief Looks again for inputs - something plugged in since - and keeps the one in use if it is
    ///        still there. Android's list is read once when the device type is made, so it is made
    ///        again.
    void rescan();

    /// @brief How loud the input is, 0 to 1, falling back slowly; message thread.
    float level();

    /// @brief Whether anything came in in the last moment that was at full scale.
    bool clipped() const { return clip.load(std::memory_order_relaxed); }

    /// @brief The device in a line: input, rate, buffer, channels.
    juce::String describe() const;

    bool hasInput() const { return inputAllowed; }

private:
    void audioDeviceIOCallbackWithContext(const float* const* in, int ins, float* const* out, int outs, int frames,
                                          const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void audioDeviceError(const juce::String& message) override;

    /// @brief Makes the Oboe type the one in use, if there is one.
    void useOboe();

    TelepathyPlugin& plugin;
    Logger log;
    juce::AudioDeviceManager manager;
    bool started = false, inputAllowed = false;

    juce::AudioBuffer<float> work;   ///< what the plugin processes: made before the device starts
    juce::MidiBuffer noMidi;
    std::atomic<float> peak{0.0f};
    std::atomic<bool> clip{false};
    float shown = 0.0f;
    int clipHeld = 0;
};
