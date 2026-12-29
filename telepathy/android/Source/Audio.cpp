#include "Audio.hpp"

#include <cmath>

namespace {

/// @brief What JUCE calls Android's Oboe device type: the low-latency one, and the one that names
///        each input (built-in microphone, USB interface, headset...).
const char* const oboe = "Android Oboe";

}  // namespace

AudioEngine::AudioEngine(TelepathyPlugin& p, Logger logTo) : plugin(p), log(std::move(logTo)) {}

AudioEngine::~AudioEngine()
{
    manager.removeAudioCallback(this);
    manager.closeAudioDevice();
}

void AudioEngine::useOboe()
{
    for (auto* type : manager.getAvailableDeviceTypes())
        if (type->getTypeName() == oboe) {
            if (manager.getCurrentAudioDeviceType() != oboe) manager.setCurrentAudioDeviceType(oboe, true);
            return;
        }
    log("no Oboe here: using " + manager.getCurrentAudioDeviceType());
}

void AudioEngine::start(bool withInput, const juce::String& wanted)
{
    inputAllowed = withInput;
    const juce::String error = manager.initialise(withInput ? 2 : 0, 2, nullptr, true);
    if (error.isNotEmpty()) log("audio: " + error);
    useOboe();
    if (withInput && wanted.isNotEmpty() && inputs().contains(wanted)) choose(wanted);
    manager.addAudioCallback(this);
    started = true;
    log("audio: " + describe());
}

juce::StringArray AudioEngine::inputs() const
{
    juce::StringArray names;
    if (auto* type = manager.getCurrentDeviceTypeObject())
        for (const auto& name : type->getDeviceNames(true)) {
            // what a phone lists that is no source of sound to play: the call line, the system's own
            // mix (which an app is not allowed) and the radio
            const auto lower = name.toLowerCase();
            if (lower.endsWith("telephony") || lower.endsWith("remote submix") || lower.endsWith("fm tuner")) continue;
            // two microphones of one product have one name, and a name is all a device is opened by
            names.addIfNotAlreadyThere(name);
        }
    return names;
}

juce::String AudioEngine::input() const
{
    if (!inputAllowed) return {};
    return manager.getAudioDeviceSetup().inputDeviceName;
}

bool AudioEngine::choose(const juce::String& name)
{
    if (!inputAllowed) {
        log("the microphone is not allowed: Android's settings for the app can allow it");
        return false;
    }
    auto setup = manager.getAudioDeviceSetup();
    setup.inputDeviceName = name;
    setup.useDefaultInputChannels = true;
    const juce::String error = manager.setAudioDeviceSetup(setup, true);
    if (error.isNotEmpty()) {
        log("cannot listen to " + name + ": " + error);
        return false;
    }
    log("input: " + describe());
    return true;
}

void AudioEngine::rescan()
{
    const auto setup = manager.getAudioDeviceSetup();
    if (auto* type = manager.getCurrentDeviceTypeObject(); type != nullptr && type->getTypeName() == oboe) {
        manager.closeAudioDevice();
        manager.removeAudioDeviceType(type);
        manager.addAudioDeviceType(std::unique_ptr<juce::AudioIODeviceType>(juce::AudioIODeviceType::createAudioIODeviceType_Oboe()));
        manager.setCurrentAudioDeviceType(oboe, true);
        auto again = manager.getAudioDeviceSetup();
        if (inputs().contains(setup.inputDeviceName)) again.inputDeviceName = setup.inputDeviceName;
        if (auto* fresh = manager.getCurrentDeviceTypeObject();
            fresh != nullptr && fresh->getDeviceNames(false).contains(setup.outputDeviceName))
            again.outputDeviceName = setup.outputDeviceName;
        again.useDefaultInputChannels = again.useDefaultOutputChannels = true;
        const juce::String error = manager.setAudioDeviceSetup(again, true);
        if (error.isNotEmpty()) log("audio: " + error);
    } else {
        manager.getCurrentDeviceTypeObject()->scanForDevices();
    }
    log("inputs: " + inputs().joinIntoString(", "));
    log("audio: " + describe());
}

float AudioEngine::level()
{
    // the meter falls back at its own pace, whatever the device's block size
    const float now = peak.exchange(0.0f, std::memory_order_relaxed);
    shown = juce::jmax(now, shown * 0.82f);
    if (now >= 0.98f) clipHeld = 20;
    else if (clipHeld > 0) --clipHeld;
    clip.store(clipHeld > 0, std::memory_order_relaxed);
    return shown;
}

juce::String AudioEngine::describe() const
{
    auto* device = manager.getCurrentAudioDevice();
    if (device == nullptr) return "no device open";
    const auto setup = manager.getAudioDeviceSetup();
    return (inputAllowed ? (setup.inputDeviceName.isNotEmpty() ? setup.inputDeviceName : juce::String("default input"))
                         : juce::String("no input (microphone not allowed)")) +
           " -> " + (setup.outputDeviceName.isNotEmpty() ? setup.outputDeviceName : juce::String("default output")) + ", " +
           juce::String(device->getCurrentSampleRate(), 0) + " Hz, " + juce::String(device->getCurrentBufferSizeSamples()) +
           " frames, " + juce::String(device->getActiveInputChannels().countNumberOfSetBits()) + " in / " +
           juce::String(device->getActiveOutputChannels().countNumberOfSetBits()) + " out, " +
           juce::String(device->getOutputLatencyInSamples() + device->getInputLatencyInSamples()) + " frames latency";
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    const double rate = device->getCurrentSampleRate() > 0.0 ? device->getCurrentSampleRate() : 48000.0;
    // Android may hand over blocks of any size up to a burst or two: the work buffer is made big
    // enough here, and a larger block is processed in pieces rather than allocated for
    const int block = juce::jmax(1024, device->getCurrentBufferSizeSamples() * 2);
    work.setSize(2, block);
    plugin.setPlayConfigDetails(2, 2, rate, block);
    plugin.prepareToPlay(rate, block);
}

void AudioEngine::audioDeviceStopped() { plugin.releaseResources(); }

void AudioEngine::audioDeviceError(const juce::String& message) { log("audio error: " + message); }

void AudioEngine::audioDeviceIOCallbackWithContext(const float* const* in, int ins, float* const* out, int outs, int frames,
                                                   const juce::AudioIODeviceCallbackContext&)
{
    float loudest = 0.0f;
    for (int done = 0; done < frames;) {
        const int now = juce::jmin(frames - done, work.getNumSamples());
        // what comes in, as two channels: a mono microphone goes to both
        for (int c = 0; c < 2; ++c) {
            if (ins > 0 && in[juce::jmin(c, ins - 1)] != nullptr)
                work.copyFrom(c, 0, in[juce::jmin(c, ins - 1)] + done, now);
            else
                work.clear(c, 0, now);
        }
        for (int c = 0; c < 2; ++c) loudest = juce::jmax(loudest, work.getMagnitude(c, 0, now));

        // the plugin's channels are referred to, not copied: no allocation on this thread
        juce::AudioBuffer<float> block(work.getArrayOfWritePointers(), 2, now);
        noMidi.clear();
        plugin.processBlock(block, noMidi);

        for (int c = 0; c < outs; ++c)
            if (out[c] != nullptr) juce::FloatVectorOperations::copy(out[c] + done, work.getReadPointer(juce::jmin(c, 1)), now);
        done += now;
    }
    if (loudest > peak.load(std::memory_order_relaxed)) peak.store(loudest, std::memory_order_relaxed);
}
