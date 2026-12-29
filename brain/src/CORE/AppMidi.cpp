#include "AppParts.hpp"

/// @file AppMidi.cpp
/// @brief The MIDI devices as they come and go, and the clock that comes in.

void App::migrateMidiDevices()
{
    // the per-synth MIDI settings, once, onto CONFIG > MIDI's devices: an EXT port is an enabled
    // output, the control input an enabled input under CONTROL
    if (prefs.get("midi.dev.migrated") == "1")
        return;
    const auto claim = [this](const std::string& name) {
        int free = -1;
        for (int s = 0; s < MidiHub::maxDevices; ++s) {
            const std::string at = prefs.get(MidiHub::deviceKey(s));
            if (at == name) return s;
            if (at.empty() && free < 0) free = s;
        }
        if (free >= 0) prefs.set(MidiHub::deviceKey(free), name);
        return free;
    };
    for (int d = MidiHub::extA; d <= MidiHub::extD; ++d)
        if (const std::string port = prefs.get(MidiHub::prefsKey(d)); !port.empty())
            if (const int s = claim(port); s >= 0) prefs.set(MidiHub::deviceKey(s, ".out"), "1");
    if (const std::string in = prefs.get(Prefs::midiInput); !in.empty())
        if (const int s = claim(in); s >= 0) prefs.set(MidiHub::deviceKey(s, ".in"), "1"), prefs.set(MidiHub::deviceKey(s, ".control"), "1");
    prefs.set("midi.dev.migrated", "1");
}

void App::refreshMidiDevices()
{
    midiHub.refreshDevices();
    nameMidiDestinations();
    listenControls();
    chooseClockIn();
}

void App::nameMidiDestinations()
{
    // the MIDI OUT parameters' option names: a device's name in its slot, an effect's on its line
    std::vector<std::string> names;
    for (int d = 0; d < MidiHub::allDestinations; ++d) names.emplace_back(MidiHub::destinationName(d));
    for (int i = 0; i < params.count(); ++i) {
        Parameter& p = params.at(i);
        const std::string& id = p.id();
        const bool dest = id.size() > 10 && (id.compare(id.size() - 10, 10, ".midi.dest") == 0);
        if (dest && static_cast<int>(p.options().size()) == MidiHub::allDestinations) p.setOptions(names);
    }
}

void App::chooseClockIn()
{
    // the one marked CLOCK IN, while its IN is enabled
    std::string device = prefs.get(MidiHub::clockInKey);
    bool enabled = false;
    for (int s = 0; s < MidiHub::maxDevices && !device.empty() && !enabled; ++s)
        enabled = samePort(prefs.get(MidiHub::deviceKey(s)), device) && prefs.get(MidiHub::deviceKey(s, ".in")) == "1";
    if (!enabled) device.clear();
    const bool other = device != midiClockIn.device();
    midiClockIn.setDevice(device);
    if (device.empty()) {
        transport.setMidiClock(Transport::MidiClock::none);
        if (transport.sync() == Transport::SyncSource::midi) transport.setSyncSource(Transport::SyncSource::internal);
    } else if (other) {   // marked just now: SYNC goes to MIDI with it; at the start, as it was left
        transport.setMidiClock(Transport::MidiClock::waiting);
        if (clockInLoaded) prefs.set("midi.sync", "1");
        if (prefs.get("midi.sync", "1") == "1") transport.setSyncSource(Transport::SyncSource::midi);
        midiSync.begins(midiClockIn.line());
        syncSeen = transport.sync();
    }
    clockInLoaded = true;
}

void App::pollClockIn()
{
    if (midiClockIn.device().empty()) return;
    const ClockFollower::Line line = midiClockIn.line();
    if (transport.sync() != syncSeen) {   // switched on the top bar
        syncSeen = transport.sync();
        prefs.set("midi.sync", syncSeen == Transport::SyncSource::midi ? "1" : "0");
        midiSync.begins(line);
    }
    transport.setMidiClock(line.ticking && line.bpm > 0.0 ? Transport::MidiClock::locked : Transport::MidiClock::waiting);
    if (transport.sync() != Transport::SyncSource::midi) return;
    if (network) {   // in a session someone else leads, theirs is the time
        const NetClient::Status st = network->client().status();
        if (st.state == NetClient::State::online && !st.leader) return;
    }
    const bool leads = midiSync.follow(transport, line, [this](std::chrono::steady_clock::time_point at) {
        return engine.isRunning() ? engine.frameHeardAt(at)
                                  : static_cast<double>(transport.now()) - std::chrono::duration<double>(std::chrono::steady_clock::now() - at).count() * 48000.0;
    });
    // the tempo slider and whoever reads the parameter go along (whole BPM; the transport has the tenths)
    if (leads)
        if (Parameter* t = params.find("transport.tempo"); t && t->intValue() != static_cast<int>(std::lround(std::clamp(transport.tempo(), 40.0, 300.0))))
            t->set(static_cast<float>(std::lround(std::clamp(transport.tempo(), 40.0, 300.0))));
}

std::string App::clockInState() const
{
    if (midiClockIn.device().empty()) return "no device (IN ENABLED, then CLOCK IN on one of them)";
    const std::string name = MidiHub::displayName(midiClockIn.device());
    if (!midiClockIn.connected()) return name + " is not connected";
    const ClockFollower::Line line = midiClockIn.line();
    if (!line.ticking || line.bpm <= 0.0) return "nothing comes from " + name;
    char text[96];
    if (line.running) {
        const int sixteenth = static_cast<int>(line.tick) / 6;
        std::snprintf(text, sizeof text, "%.1f BPM from %%s, playing at %d.%d.%d", line.bpm, sixteenth / 16 + 1, sixteenth / 4 % 4 + 1, sixteenth % 4 + 1);
    } else {
        std::snprintf(text, sizeof text, "%.1f BPM from %%s, stopped", line.bpm);
    }
    std::string out = text;
    out.replace(out.find("%s"), 2, name);
    if (transport.sync() != Transport::SyncSource::midi) out += "   (SYNC is not on MIDI: not followed)";
    return out;
}

void App::pollMidiPorts()
{
    const std::vector<MidiPortWatch::Event> events = midiPorts.poll();
    if (events.empty()) return;
    bool controls = false, came = false;
    for (const MidiPortWatch::Event& e : events) {
        std::printf("midi: %s: %s\n", MidiHub::displayName(e.name).c_str(), MidiPortWatch::describe(e).c_str());
        if (e.plugged) {
            midiHub.portCame(e.name);
            midiClockIn.portCame(e.name);
            came = true;
        } else {
            midiHub.portGone(e.name);
            midiClockIn.portGone(e.name);
            midiThru.portGone(e.name);
            livePlay.portGone(e.name);
        }
        ctrlrView.portChanged(e.name);
        settingsView.midiPortChanged(e);
        for (int s = 0; s < MidiHub::maxDevices; ++s)
            controls = controls || (prefs.get(MidiHub::deviceKey(s, ".control")) == "1" && samePort(prefs.get(MidiHub::deviceKey(s)), e.name));
        const std::string chosen = prefs.get(Prefs::midiInput);
        if (e.plugged && midiControl && !chosen.empty() && samePort(chosen, e.name)) midiControl->openNamed(chosen);
    }
    if (came) midiThru.refresh();
    if (controls) listenControls();
    liveListenAge = 1000;   // the instruments' inputs, on this frame
}
