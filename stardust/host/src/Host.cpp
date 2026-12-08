#include "Host.h"

Host::Host()
{
    formats.addFormat (std::make_unique<juce::VSTPluginFormat>());

    juce::PropertiesFile::Options options;
    options.applicationName = "StardustHost";
    options.filenameSuffix = ".settings";
    options.folderName = "StardustHost";
    options.osxLibrarySubFolder = "Application Support";
    properties.setStorageParameters (options);

    midiIn.reset (sampleRate);
    restore();
    devices.addAudioCallback (this);
    devices.addMidiInputDeviceCallback ({}, &midiIn);
    timerCallback();
    startTimer (2000);
}

Host::~Host()
{
    stopTimer();
    save();
    devices.removeMidiInputDeviceCallback ({}, &midiIn);
    devices.removeAudioCallback (this);
    for (int u = 0; u < units; ++u)
        unload (u);
}

void Host::restore()
{
    auto* settings = properties.getUserSettings();
    std::unique_ptr<juce::XmlElement> audio (settings->getXmlValue ("audio"));
    juce::AudioDeviceManager::AudioDeviceSetup preferred;
    preferred.sampleRate = 48000.0;
    preferred.bufferSize = 128;
    auto error = devices.initialise (channels, channels, audio.get(), true, {}, &preferred);
    if (error.isNotEmpty())
        DBG ("audio: " << error);

    for (int u = 0; u < units; ++u)
    {
        juce::File file (settings->getValue ("unit" + juce::String (u + 1)));
        if (file == juce::File() || ! file.existsAsFile())
            continue;
        juce::String loadError;
        if (! load (u, file, loadError))
            continue;
        juce::MemoryBlock state;
        if (state.fromBase64Encoding (settings->getValue ("unit" + juce::String (u + 1) + ".state")))
            if (auto* p = plugin (u))
                p->setStateInformation (state.getData(), (int) state.getSize());
    }

    // First start: a Stardust*.dll next to the exe goes into every unit.
    bool any = false;
    for (int u = 0; u < units; ++u)
        any = any || plugin (u) != nullptr;
    if (! any)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        for (auto& dll : dir.findChildFiles (juce::File::findFiles, false, "*.dll"))
        {
            if (! dll.getFileName().containsIgnoreCase ("stardust"))
                continue;
            juce::String loadError;
            for (int u = 0; u < units; ++u)
                load (u, dll, loadError);
            break;
        }
    }
}

void Host::save()
{
    auto* settings = properties.getUserSettings();
    if (auto audio = devices.createStateXml())
        settings->setValue ("audio", audio.get());
    for (int u = 0; u < units; ++u)
    {
        auto key = "unit" + juce::String (u + 1);
        settings->setValue (key, pluginFile (u).getFullPathName());
        juce::MemoryBlock state;
        if (auto* p = plugin (u))
            p->getStateInformation (state);
        settings->setValue (key + ".state", state.toBase64Encoding());
    }
    settings->saveIfNeeded();
}

void Host::prepare (Slot& slot)
{
    if (slot.plugin == nullptr)
        return;
    auto& p = *slot.plugin;
    p.setRateAndBufferSizeDetails (sampleRate, blockSize);
    p.prepareToPlay (sampleRate, blockSize);
    slot.buffer.setSize (juce::jmax (2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), blockSize);
    slot.midi.ensureSize (2048);
}

bool Host::load (int unit, const juce::File& dll, juce::String& error)
{
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* format : formats.getFormats())
        format->findAllTypesForFile (types, dll.getFullPathName());
    if (types.isEmpty())
    {
        error = dll.getFileName() + " is not a VST2 plugin this host can open (it must be 32-bit)";
        return false;
    }

    auto instance = formats.createPluginInstance (*types[0], sampleRate, blockSize, error);
    if (instance == nullptr)
        return false;

    instance->enableAllBuses();
    Slot fresh;
    fresh.plugin = std::move (instance);
    fresh.file = dll;
    prepare (fresh);

    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (lock);
        old = std::move (slots[(size_t) unit].plugin);
        slots[(size_t) unit].plugin = std::move (fresh.plugin);
        slots[(size_t) unit].file = dll;
        std::swap (slots[(size_t) unit].buffer, fresh.buffer);
        std::swap (slots[(size_t) unit].midi, fresh.midi);
    }
    if (old != nullptr)
        old->releaseResources();
    return true;
}

void Host::unload (int unit)
{
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (lock);
        old = std::move (slots[(size_t) unit].plugin);
        slots[(size_t) unit].file = juce::File();
    }
    if (old != nullptr)
        old->releaseResources();
}

juce::AudioPluginInstance* Host::plugin (int unit) const
{
    return slots[(size_t) unit].plugin.get();
}

juce::File Host::pluginFile (int unit) const
{
    return slots[(size_t) unit].file;
}

double Host::cpu() const
{
    return devices.getCpuUsage();
}

void Host::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const juce::ScopedLock sl (lock);
    sampleRate = device->getCurrentSampleRate();
    blockSize = device->getCurrentBufferSizeSamples();
    midiIn.reset (sampleRate);
    incoming.ensureSize (4096);
    for (auto& slot : slots)
        prepare (slot);
}

void Host::audioDeviceStopped()
{
    const juce::ScopedLock sl (lock);
    for (auto& slot : slots)
        if (slot.plugin != nullptr)
            slot.plugin->releaseResources();
}

void Host::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                             float* const* out, int numOut, int numSamples,
                                             const juce::AudioIODeviceCallbackContext&)
{
    incoming.clear();
    midiIn.removeNextBlockOfMessages (incoming, numSamples);

    const juce::ScopedTryLock sl (lock);

    for (int u = 0; u < units; ++u)
    {
        const int l = u * 2, r = l + 1;
        if (r >= numOut)
            break;

        auto& slot = slots[(size_t) u];
        auto passThrough = [&]
        {
            for (int c : { l, r })
            {
                if (c < numIn && in[c] != nullptr)
                    juce::FloatVectorOperations::copy (out[c], in[c], numSamples);
                else
                    juce::FloatVectorOperations::clear (out[c], numSamples);
            }
        };

        if (! sl.isLocked() || slot.plugin == nullptr)
        {
            passThrough();
            continue;
        }

        if (slot.buffer.getNumSamples() < numSamples)
            slot.buffer.setSize (slot.buffer.getNumChannels(), numSamples, false, false, true);

        juce::AudioBuffer<float> block (slot.buffer.getArrayOfWritePointers(),
                                        slot.buffer.getNumChannels(), numSamples);
        block.clear();
        for (int c = 0; c < 2; ++c)
            if (l + c < numIn && in[l + c] != nullptr)
                block.copyFrom (c, 0, in[l + c], numSamples);

        slot.midi.clear();
        for (const auto meta : incoming)
        {
            auto message = meta.getMessage();
            if (message.getChannel() == u + 1)
            {
                message.setChannel (1);
                slot.midi.addEvent (message, meta.samplePosition);
            }
        }

        slot.plugin->processBlock (block, slot.midi);

        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::copy (out[l + c], block.getReadPointer (c), numSamples);
    }

    for (int c = channels; c < numOut; ++c)
        juce::FloatVectorOperations::clear (out[c], numSamples);
}

void Host::timerCallback()
{
    // Enable every MIDI input once, including ones that show up later (the
    // core's USB MIDI comes and goes with the cable). A port the user turns
    // off in AUDIO SETUP stays off.
    for (auto& info : juce::MidiInput::getAvailableDevices())
    {
        if (midiSeen.contains (info.identifier))
            continue;
        midiSeen.add (info.identifier);
        devices.setMidiInputDeviceEnabled (info.identifier, true);
    }
}
