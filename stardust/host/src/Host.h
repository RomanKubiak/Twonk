#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <memory>

// Up to four Stardust (VST2) instances. Unit N (0-based) takes input
// channels 2N/2N+1, returns on output channels 2N/2N+1, and gets the MIDI
// arriving on channel N+1 (rewritten to channel 1 before it reaches the
// plugin). An empty unit passes its pair through unchanged.
class Host : public juce::AudioIODeviceCallback,
             private juce::Timer
{
public:
    static constexpr int units = 4;
    static constexpr int channels = units * 2;

    Host();
    ~Host() override;

    juce::AudioDeviceManager devices;

    bool load (int unit, const juce::File& dll, juce::String& error);
    void unload (int unit);
    juce::AudioPluginInstance* plugin (int unit) const;
    juce::File pluginFile (int unit) const;

    // %APPDATA%\StardustHost\StardustHost.settings: audio device, plugin
    // paths and plugin state.
    void save();

    double cpu() const;

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                           float* const* out, int numOut, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

private:
    struct Slot
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::File file;
        juce::AudioBuffer<float> buffer;
        juce::MidiBuffer midi;
    };

    void restore();
    void prepare (Slot&);
    void timerCallback() override; // picks up MIDI inputs that appear later

    juce::AudioPluginFormatManager formats;
    juce::ApplicationProperties properties;
    std::array<Slot, units> slots;
    juce::CriticalSection lock;
    juce::MidiMessageCollector midiIn;
    juce::MidiBuffer incoming;
    juce::StringArray midiSeen;
    double sampleRate = 48000.0;
    int blockSize = 512;
};
