#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>

// Up to four Stardust (VST2) instances. Unit N (0-based) takes input
// channels 2N/2N+1, returns on output channels 2N/2N+1, and gets the MIDI
// arriving on channel N+1. CC 1-22 on it set the plugin's parameters, as the
// effects stick's MiniHost mapped them (../stardust_cc_mapping.txt): Stardust
// takes no MIDI of its own. Its 32 parameters are not in that order (a
// "Stardust" first, "---" gaps), so each CC is matched to a parameter by name,
// in the mapping's order, when the unit loads (value: CC / 127). The rest
// reaches the plugin rewritten to channel 1. An empty unit passes its pair
// through unchanged.
//
// The core's RESET sends the SysEx F0 7D 47 43 52 F7: the host saves, quits and is started again
// a few seconds later (the core restarts its USB gadget meanwhile). A driver that stops calling
// back (ASIO4ALL losing the USB device) gets its device closed and opened again.
class Host : public juce::AudioIODeviceCallback,
             private juce::MidiInputCallback,
             private juce::Timer
{
public:
    static constexpr int units = 4;
    static constexpr int channels = units * 2;
    static constexpr int mappedCcs = 22;   // CC 1-22, matched to parameters by name (Slot::ccParam)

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

    // unit's loudest sample in (output false) or out since the last call, for its row's meter
    float takeLevel (int unit, bool output);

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
        std::array<int, mappedCcs> ccParam {};   // CC n + 1's parameter index, -1 none
    };
    // the plugin's parameter for each CC, by name in ../stardust_cc_mapping.txt's order; logged
    static std::array<int, mappedCcs> mapCcs (juce::AudioPluginInstance&, juce::String& report);

    void restore();
    void prepare (Slot&);
    void timerCallback() override; // picks up MIDI inputs that appear later; the stall watchdog
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override; // the reset SysEx
    void relaunch();               // save, start a new copy in a few seconds, quit

    std::atomic<std::uint32_t> callbacks { 0 }; // audio callbacks so far
    std::uint32_t callbacksSeen = 0;            // ... at the last watchdog check
    int stalledChecks = 0;
    bool relaunching = false;

    // diagnostics, %APPDATA%\StardustHost\host.log: each unit's peak in and out since the last line
    std::array<std::atomic<float>, units> peakIn {}, peakOut {};
    std::array<std::atomic<float>, units> meterIn {}, meterOut {};
    std::array<std::atomic<std::uint32_t>, units> ccs {};   // parameter changes from CCs, since the last line
    juce::String deviceSeen;
    void log (const juce::String& line);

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
