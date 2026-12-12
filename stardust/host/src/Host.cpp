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
    devices.addMidiInputDeviceCallback ({}, this);
    timerCallback();
    startTimer (2000);
}

Host::~Host()
{
    stopTimer();
    save();
    devices.removeMidiInputDeviceCallback ({}, this);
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
    juce::String report;
    const auto ccParam = mapCcs (*instance, report);
    log ("unit " + juce::String (unit + 1) + ": " + dll.getFileName() + report);
    Slot fresh;
    fresh.ccParam = ccParam;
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
        slots[(size_t) unit].ccParam = fresh.ccParam;
    }
    if (old != nullptr)
        old->releaseResources();
    return true;
}

std::array<int, Host::mappedCcs> Host::mapCcs (juce::AudioPluginInstance& plugin, juce::String& report)
{
    // CC 1-22's parameters on the plugin's panel, in order (../stardust_cc_mapping.txt)
    static const char* const wanted[mappedCcs] = {
        "Phase Rotator", "Frequency", "Q", "Gain",                                     // bass enhancer
        "Wide Coef", "Delay",                                                          // stereo enhancer
        "Input Gain", "Threshold", "Ratio", "Attack", "Release", "Output Gain",         // multiband compressor
        "Input Gain", "Threshold", "Ratio", "Attack", "Release", "Output Gain",         // wideband compressor
        "Phase Rotator", "Frequency", "Q", "Gain" };                                   // treble enhancer
    std::array<int, mappedCcs> map;
    map.fill (-1);
    const auto& params = plugin.getParameters();
    report << ", " << params.size() << " parameters:";
    for (int i = 0; i < params.size(); ++i)
        report << " " << i << "=" << params[i]->getName (32);
    // each CC takes the next parameter of its name after the one before it took
    int from = 0, found = 0;
    for (int cc = 0; cc < mappedCcs; ++cc)
        for (int i = from; i < params.size(); ++i)
            if (params[i]->getName (64).trim().equalsIgnoreCase (wanted[cc]))
            {
                map[(size_t) cc] = i;
                from = i + 1;
                ++found;
                break;
            }
    report << " | CC -> parameter:";
    for (int cc = 0; cc < mappedCcs; ++cc)
        report << " " << (cc + 1) << ">" << map[(size_t) cc];
    if (found < mappedCcs)
        report << " | " << (mappedCcs - found) << " CCs NOT FOUND";
    return map;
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

float Host::takeLevel (int unit, bool output)
{
    return (output ? meterOut : meterIn)[(size_t) unit].exchange (0.0f, std::memory_order_relaxed);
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
    callbacks.fetch_add (1, std::memory_order_relaxed);
    incoming.clear();
    midiIn.removeNextBlockOfMessages (incoming, numSamples);

    const juce::ScopedTryLock sl (lock);

    for (int u = 0; u < units; ++u)
    {
        const int l = u * 2, r = l + 1;
        if (r >= numOut)
            break;

        auto& slot = slots[(size_t) u];
        // the pair's level coming in and going out: the log's, and the row's meters
        auto measure = [&] (std::array<std::atomic<float>, units>& logPeak, std::array<std::atomic<float>, units>& meter,
                            const float* a, const float* b)
        {
            float v = 0.0f;
            for (const float* ch : { a, b })
                if (ch != nullptr)
                    v = juce::jmax (v, juce::FloatVectorOperations::findMaximum (ch, numSamples),
                                    -juce::FloatVectorOperations::findMinimum (ch, numSamples));
            logPeak[(size_t) u].store (juce::jmax (logPeak[(size_t) u].load (std::memory_order_relaxed), v), std::memory_order_relaxed);
            meter[(size_t) u].store (juce::jmax (meter[(size_t) u].load (std::memory_order_relaxed), v), std::memory_order_relaxed);
        };
        measure (peakIn, meterIn, l < numIn ? in[l] : nullptr, r < numIn ? in[r] : nullptr);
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
            measure (peakOut, meterOut, out[l], out[r]);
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
            if (message.getChannel() != u + 1)
                continue;
            if (message.isController())   // CC 1-22: the parameters, as MiniHost mapped them
            {
                const int cc = message.getControllerNumber();
                const auto& params = slot.plugin->getParameters();
                const int p = cc >= 1 && cc <= mappedCcs ? slot.ccParam[(size_t) (cc - 1)] : -1;
                if (p >= 0 && p < params.size())
                {
                    params[p]->setValue ((float) message.getControllerValue() / 127.0f);
                    ccs[(size_t) u].fetch_add (1, std::memory_order_relaxed);
                    continue;
                }
            }
            message.setChannel (1);
            slot.midi.addEvent (message, meta.samplePosition);
        }

        slot.plugin->processBlock (block, slot.midi);

        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::copy (out[l + c], block.getReadPointer (c), numSamples);
        measure (peakOut, meterOut, out[l], out[r]);
    }

    for (int c = channels; c < numOut; ++c)
        juce::FloatVectorOperations::clear (out[c], numSamples);
}

void Host::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    static const juce::uint8 reset[] = { 0x7D, 0x47, 0x43, 0x52 }; // F0 7D 'G' 'C' 'R' F7
    if (! message.isSysEx() || message.getSysExDataSize() != (int) sizeof reset
        || std::memcmp (message.getSysExData(), reset, sizeof reset) != 0)
        return;
    juce::MessageManager::callAsync ([this] { relaunch(); });
}

void Host::relaunch()
{
    if (relaunching)
        return;
    relaunching = true;
    save();
    // a new copy once this one has gone and the core's gadget is back: cmd waits ~6 s, then starts it
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    juce::ChildProcess starter;
    starter.start ("cmd.exe /c ping -n 7 127.0.0.1 >nul & start \"\" \"" + exe + "\"", 0);
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}

void Host::log (const juce::String& line)
{
    auto file = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                    .getChildFile ("StardustHost").getChildFile ("host.log");
    if (file.getSize() > 2 * 1024 * 1024)
        file.moveFileTo (file.withFileExtension ("old.log"));
    file.appendText (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S ") + line + "\r\n", false, false, nullptr);
}

void Host::timerCallback()
{
    // the log: the device and its channels when they change, then levels every two seconds
    if (auto* device = devices.getCurrentAudioDevice())
    {
        const auto ins = device->getInputChannelNames(), outs = device->getOutputChannelNames();
        const auto activeIn = device->getActiveInputChannels(), activeOut = device->getActiveOutputChannels();
        juce::StringArray usedIn, usedOut;
        for (int c = 0; c < ins.size(); ++c) if (activeIn[c]) usedIn.add (ins[c]);
        for (int c = 0; c < outs.size(); ++c) if (activeOut[c]) usedOut.add (outs[c]);
        const auto seen = device->getTypeName() + ": " + device->getName() + " @ " + juce::String (device->getCurrentSampleRate())
                          + " Hz, " + juce::String (device->getCurrentBufferSizeSamples()) + " smp | IN " + usedIn.joinIntoString (", ")
                          + " | OUT " + usedOut.joinIntoString (", ");
        if (seen != deviceSeen)
        {
            deviceSeen = seen;
            log ("device " + seen);
        }
        juce::String levels = "callbacks " + juce::String ((juce::int64) callbacks.load (std::memory_order_relaxed));
        for (int u = 0; u < units; ++u)
        {
            const auto db = [] (float v) { return v > 1.0e-6f ? juce::String (juce::Decibels::gainToDecibels (v), 1) : juce::String ("-inf"); };
            levels << "  U" << (u + 1) << " in " << db (peakIn[(size_t) u].exchange (0.0f)) << " out " << db (peakOut[(size_t) u].exchange (0.0f));
            if (const auto n = ccs[(size_t) u].exchange (0); n > 0)
                levels << " cc " << (int) n;
        }
        log (levels);
    }
    else if (deviceSeen.isNotEmpty())
    {
        deviceSeen = {};
        log ("device none");
    }

    // the watchdog: an open device whose callbacks have stopped for two checks (~4 s) is
    // closed and opened again
    if (auto* device = devices.getCurrentAudioDevice(); device != nullptr && device->isPlaying())
    {
        const auto now = callbacks.load (std::memory_order_relaxed);
        stalledChecks = now == callbacksSeen ? stalledChecks + 1 : 0;
        callbacksSeen = now;
        if (stalledChecks >= 2)
        {
            stalledChecks = 0;
            devices.closeAudioDevice();
            devices.restartLastAudioDevice();
        }
    }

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
