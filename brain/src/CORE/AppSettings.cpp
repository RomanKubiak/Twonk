#include "AppParts.hpp"

/// @file AppSettings.cpp
/// @brief The settings and the media drive.

void App::saveHeadphones()
{
    const BtHeadphones::Status s = headphones.status();
    char level[16];
    std::snprintf(level, sizeof level, "%.2f", static_cast<double>(headphones.levelNow()));
    const std::string now = s.address + "|" + s.name + "|" + level;
    if (now == headphonesSaved) return;
    headphonesSaved = now;
    prefs.set(Prefs::headphones, s.address);
    prefs.set(Prefs::headphonesName, s.name);
    prefs.set(Prefs::headphonesLevel, level);
}

void App::applyPrefs()
{
    prefs.load(prefsDir.empty() ? std::string() : prefsDir + "prefs.conf");
    externals.devices().load(prefsDir.empty() ? std::string() : prefsDir + "external-devices.conf");
    stripPresets.load(prefsDir.empty() ? std::string() : prefsDir + "strip-presets.conf");
    insertPresets.load(prefsDir.empty() ? std::string() : prefsDir + "insert-presets.conf");
    Theme::setDark(prefs.get(Prefs::theme) == "dark");
    widgets::keyboardNoteNames = prefs.get(Prefs::keyNames) == "1";
    for (int b = 0; b < TransportBar::blockCount; ++b)
        TransportBar::blockShown[static_cast<std::size_t>(b)] = prefs.get(std::string(Prefs::barBlock) + TransportBar::blockInfo(b).key) != "0";
    qwiic.setWay(std::atoi(prefs.get(Prefs::thermalWay, "0").c_str()));
    SequencerView::pickerByName = prefs.get(Prefs::pickerSort) == "name";
    SequencerView::pickerPrefs = &prefs;
    useFont(prefs.get(Prefs::font));
    if (strip.window) {
        strip.page = std::clamp(std::atoi(prefs.get(Prefs::stripPage, "0").c_str()), 0, 3);
        if ((prefs.get(Prefs::stripTurn) == "270") != (strip.turn.degrees >= 180)) strip.turn.degrees = (strip.turn.degrees + 180) % 360;
        if (stripLight.open())
            if (const std::string light = prefs.get(Prefs::stripLight); !light.empty()) {
                stripLightShown = std::clamp(std::atoi(light.c_str()), 5, 100);
                stripLight.set(stripLightShown);
            }
    }
    odyssey.choosePorts(prefs.get(Prefs::odysseyOut), prefs.get(Prefs::odysseyIn));
    migrateMidiDevices();
    if (network) network->loadPrefs();
    {   // which input pairs are stereo strips (all, unless split in CONFIG > AUDIO)
        const std::string links = prefs.get(Prefs::inputLinks);
        unsigned bits = links.empty() ? 0xFFu : static_cast<unsigned>(std::strtoul(links.c_str(), nullptr, 10));
        if (!(bits & Prefs::inputLinksMixer)) bits |= 0xFF00u;   // saved before the twonk mixer's pairs: those linked
        engine.setInputLinks(bits & 0xFFFFu);
    }
    adcCalibration.load(prefs);
    // the ADS1115's range, as last chosen; the driver comes up at +-2.048 V every boot
    const std::string range = prefs.get(Prefs::adcRange);
    if (!range.empty()) {
        const std::string error = ControlProbe::setAdcRange(std::atof(range.c_str()));
        if (!error.empty())
            std::fprintf(stderr, "ads1115: range %s V not set: %s\n", range.c_str(), error.c_str());
    }
}

std::string App::mediaChosen() const
{
    return !options.sessionDir.empty() ? options.sessionDir : prefs.get(Prefs::sessionsDir);
}

void App::openMedia(const std::string& root)
{
    sessionsRoot = root;
    if (root.empty()) return;
    sessionStore.start(root);
    looperView.setLoopsFolder((std::filesystem::path(root) / "loops").string());
    // the SLICER's kit as it was left (see the frame's autosave)
    const std::string kit = (std::filesystem::path(root) / "slicer").string();
    if (engine.slicer().empty() && std::filesystem::exists(std::filesystem::path(kit) / "kit.json")) {
        std::string error;
        const unsigned int rate = engine.looper().rate() > 0 ? engine.looper().rate() : 48000u;
        if (engine.slicer().load(kit, rate, error)) engine.slicer().markSaved();
        else std::fprintf(stderr, "slicer: %s\n", error.c_str());
    }
}

void App::userPacksAdded()
{
    const float maxMachine = static_cast<float>(packs.machines().size() - 1);
    for (int t = 0; t < Sequencer::poolSize; ++t)
        if (Sequencer::kindOf(t) == Sequencer::Kind::sampler)
            params.at(trackParamIndex(t, pMachine)).setRange(0.0f, maxMachine);
}

void App::pollMedia()
{
    if (startedWithoutMedia && !startSettled) {
        // The effects report their values in the first moments: only after that does "nothing was
        // changed" mean nobody changed anything, and the drive's last session may be opened.
        if (std::time(nullptr) - mediaAwaySince < 5) return;
        startSettled = true;
        if (touchCount == 0 && !transport.isPlaying()) {
            session.mark();
            stateChanged = false;
        }
    }
    const MediaWatch::State now = mediaWatch.state();
    if (now == MediaWatch::State::gone && !mediaMissing) mediaAway();
    else if (now == MediaWatch::State::there && mediaMissing) mediaBack();
}

void App::mediaAway()
{
    namespace fs = std::filesystem;
    const std::string drive = sessionsRoot;
    std::fprintf(stderr, "media: %s went away - using %s until it is back\n", drive.c_str(), prefsDir.c_str());
    mediaMissing = true;
    mediaAwaySince = std::time(nullptr);
    startedWithoutMedia = false;
    sessionStore.stop();   // what was still to be written fails now, and is written below
    auto unwritten = sessionStore.takeUnwritten();
    openMedia(prefsDir);
    if (sessionStore.active()) {
        for (auto& [name, body] : unwritten) sessionStore.save(name, std::move(body));
        // whole, changed or not: the last state is on the drive, and a restart reads this ring
        sessionStore.pushAutosave(session.capture());
        session.mark();
    }
    // The kits playing are in memory. Another one chosen now is read from the copy beside the program.
    packs.follow((fs::path(drive) / "packs").string(), localPacks);
    if (!prefsDir.empty()) {
        userPacksDir = (fs::path(prefsDir) / "drumpacks").string();
        packs.follow((fs::path(drive) / "drumpacks").string(), userPacksDir);   // the user's, where there is a copy
    }
}

void App::mediaBack()
{
    namespace fs = std::filesystem;
    const std::string drive = mediaChosen();
    std::fprintf(stderr, "media: %s is back\n", drive.c_str());
    // the named sessions saved meanwhile go along
    std::vector<std::pair<std::string, std::string>> carried;
    std::string body;
    if (sessionStore.active() && session.captureIfChanged(body)) stateChanged = true;
    sessionStore.stop();   // waits for every queued write
    if (!sessionsRoot.empty())
        for (const SessionStore::Entry& e : sessionStore.sessions())
            if (e.valid && e.time >= mediaAwaySince && SessionStore::read(e.path, body)) carried.emplace_back(e.name, body);
    const std::string away = sessionsRoot;
    mediaMissing = false;
    openMedia(drive);
    for (auto& [name, text] : carried) {
        // one of the same name there is another session: both are kept
        std::string as = name;
        for (int n = 2; sessionStore.exists(as) && n < 100; ++n) as = name.substr(0, 20) + "-" + std::to_string(n);
        sessionStore.save(as, std::move(text));
    }

    std::error_code ec;
    packs.follow(localPacks, (fs::path(drive) / "packs").string());
    userPacksDir = (fs::path(drive) / "drumpacks").string();
    if (!away.empty()) {   // the packs saved meanwhile: beside the others, unless there is one of that name
        const fs::path from = fs::path(away) / "drumpacks";
        for (const Machine& m : packs.machines()) {
            const fs::path dir = fs::path(m.sfzPath).parent_path();
            if (!m.user || dir.parent_path() != from || fs::exists(fs::path(userPacksDir) / dir.filename(), ec)) continue;
            fs::create_directories(userPacksDir, ec);
            fs::copy(dir, fs::path(userPacksDir) / dir.filename(), fs::copy_options::recursive, ec);
            if (ec) std::fprintf(stderr, "media: pack %s not copied: %s\n", m.name.c_str(), ec.message().c_str());
        }
        packs.follow(from.string(), userPacksDir);
    }
    if (packs.addUserPacks(userPacksDir) > 0) userPacksAdded();

    // Started before the drive was there and nothing touched since: now the last session can be
    // read. Otherwise what is on the screen is the newest state, on the drive too.
    if (startedWithoutMedia && !stateChanged && !options.fresh && !transport.isPlaying() && options.screenshotPath.empty()) {
        restoreLastSession();
        session.mark();
    } else {
        sessionStore.pushAutosave(session.capture());
        session.mark();
    }
    startedWithoutMedia = false;
    for (int t = 0; t < Sequencer::poolSize; ++t)   // the kits that could not be read until now
        if (Sequencer::kindOf(t) == Sequencer::Kind::sampler) loadTrackMachine(t);
}

void App::moveSessions(const std::string& folder)
{
    mediaWatch.watch(folder);
    startedWithoutMedia = false;   // chosen by hand: what is on the screen goes there
    bool missing = false;
    const std::string root = mediaFolder(folder, prefsDir, missing);
    prefs.set(Prefs::sessionsDir, folder);
    const bool wasMissing = mediaMissing;
    mediaMissing = missing;
    if (root == sessionsRoot && wasMissing == missing)
        return;
    autosave();               // the state so far goes where it was going
    sessionStore.stop();      // waits for every queued write
    if (missing) mediaAwaySince = std::time(nullptr);
    openMedia(root);
}

void App::attachSettings()
{
    SettingsView::Hooks hooks;
    hooks.midiInputs = [this] { return midiControl ? midiControl->inputPorts() : std::vector<std::string>{}; };
    hooks.midiInput = [this] { return midiControl ? midiControl->portName() : std::string(); };
    hooks.setMidiInput = [this](const std::string& port) {
        if (!midiControl)
            return;
        midiControl->openNamed(port);
        prefs.set(Prefs::midiInput, midiControl->portName());
    };
    hooks.fonts = [this] {
        std::vector<std::string> names;
        for (const auto& entry : fonts)
            names.push_back(entry.first);
        return names;
    };
    hooks.setFont = [this](const std::string& file) { useFont(file); };
    hooks.defaultSessionsDir = [this] { return prefsDir; };
    hooks.sessionsDir = [this] { return sessionStore.active() ? sessionsRoot : std::string(); };
    hooks.setSessionsDir = [this](const std::string& folder) { moveSessions(folder); };
    hooks.missingMediaDir = [this] { return mediaMissing ? prefs.get(Prefs::sessionsDir) : std::string(); };
    hooks.touch = [this] {
        SettingsView::TouchSeen seen;
        seen.devices = SDL_GetNumTouchDevices();
        if (seen.devices > 0)
            if (const char* name = SDL_GetTouchName(0)) seen.name = name;
        seen.touches = touchCount;
        if (touchCount > 0)
            seen.secondsAgo = std::chrono::duration<double>(std::chrono::steady_clock::now() - lastTouch).count();
        seen.x = lastTouchX;
        seen.y = lastTouchY;
        return seen;
    };
    hooks.midiDestinationsChanged = [this] { midiHub.reconnect(); };
    hooks.midiDevicesChanged = [this] { refreshMidiDevices(); };
    hooks.midiClockState = [this] { return midiHub.clockState(); };
    hooks.midiClockInState = [this] { return clockInState(); };
    // VACMOD: what is sent there goes to every insert cell that takes MIDI (the VACMODs' APC:
    // notes, bend, the mod wheel), each on the channel it picks
    for (int i = 0; i < synths::each; ++i)
        midiHub.setInternal(MidiHub::synthOut(synths::poly, i), [this, i](const unsigned char* bytes, std::size_t count) { cellRack.polyMidi(i, bytes, count); });
    for (int l = 0; l < fxlines::count; ++l)
        midiHub.setInternal(MidiHub::fxOut + l, [this, l](const unsigned char* bytes, std::size_t count) { cellRack.midiLine(l, bytes, count); });
    midiHub.setInternal(MidiHub::rackOut, [this](const unsigned char* bytes, std::size_t count) { cellRack.polyMidi(CellRack::rack99, bytes, count); });
    // what a value of the core's can be, for the panels that ask: the strips there are, the MIDI destinations
    cellRack.coreChoices = [this](const std::string& id) {
        std::vector<std::pair<int, std::string>> list;
        const auto ends = [&id](const std::string& with) { return id.size() >= with.size() && id.compare(id.size() - with.size(), with.size(), with) == 0; };
        if (ends(".sc.track")) {
            list.emplace_back(0, "OFF");
            for (int t = 0; t < ChannelMixer::trackCount; ++t)
                if (mixerStripShown(t)) {
                    bool stereo = false;
                    const bool input = ChannelMixer::isInputTrack(t) && engine.inputStrip(ChannelMixer::inputOf(t), stereo);
                    list.emplace_back(t + 1, input ? ChannelMixer::inputStripName(ChannelMixer::inputOf(t), stereo) : ChannelMixer::trackName(t));
                }
        } else if (ends(".midi.dest")) {
            const Parameter* now = params.find(id);
            for (int d : MidiHub::outputChoices(now ? now->intValue() : 0))
                if (d != MidiHub::rackOut) list.emplace_back(d, MidiHub::destinationName(d));
        }
        return list;
    };
    midiHub.setInternal(MidiHub::vacmodOut, [this](const unsigned char* bytes, std::size_t count) { cellRack.midiIn(bytes, count); });
    // SCHALTWERK: what is sent there feeds its effects (the arpeggiator, record step, transpose...)
    midiHub.setInternal(MidiHub::schaltwerkIn, [this](const unsigned char* bytes, std::size_t count) {
        if (count >= 2) noteSources.midiIn(bytes[0], bytes[1], count >= 3 ? bytes[2] : 0);
    });
    // DRONE: channel 1 plays the grain drone, channel 2 the SWARM (its external trigger and pitch),
    // channel 3 PARTIALS
    midiHub.setInternal(MidiHub::droneOut, [this](const unsigned char* bytes, std::size_t count) {
        if (count < 3) return;
        const int status = bytes[0] & 0xf0, channel = bytes[0] & 0x0f;
        if (channel == Engine::droneCount + 1) {
            if (status == 0x90 && bytes[2] > 0) engine.partials().noteOn(bytes[1], bytes[2]);
            else if (status == 0x80 || status == 0x90) engine.partials().noteOff(bytes[1]);
            else if (status == 0xb0 && (bytes[1] == 123 || bytes[1] == 120)) engine.partials().allNotesOff();
            return;
        }
        if (channel == Engine::droneCount) {
            if (status == 0x90) engine.swarm().noteEvent(bytes[1], bytes[2]);
            else if (status == 0x80) engine.swarm().noteEvent(bytes[1], 0);
            return;
        }
        if (channel >= Engine::droneCount) return;
        if (status == 0x90) engine.drone(channel).noteEvent(bytes[1], bytes[2]);
        else if (status == 0x80) engine.drone(channel).noteEvent(bytes[1], 0);
    });
    // the synths that come and go: notes on any channel, the pitch wheel, the mod wheel where there is one
    for (int k = 0; k < synths::poly; ++k)
        for (int i = 0; i < synths::each; ++i)
            midiHub.setInternal(MidiHub::synthOut(k, i), [this, k, i](const unsigned char* bytes, std::size_t count) {
                if (count < 2) return;
                InstrumentCell& synth = engine.synth(k, i);
                const int status = bytes[0] & 0xf0, d1 = bytes[1], d2 = count >= 3 ? bytes[2] : 0;
                if (status == 0x90 && d2 > 0) synth.noteOn(d1, d2);
                else if (status == 0x80 || status == 0x90) synth.noteOff(d1);
                else if (status == 0xe0 && k != synths::pif) synth.control(cell::ctlBend, static_cast<float>((d2 << 7 | d1) - 8192) / 8192.0f);   // the PIF has no bend
                else if (status == 0xb0 && d1 == 1 && (k == synths::proOne || k == synths::lama || k == synths::vcs3 || k == synths::mangler || k == synths::avr)) {   // the monk's is his vibrato, the VCS3's its stick, up and down, the MANGLER's its P, the AVR's its first knob
                    if (Parameter* w = params.find(synths::owner(k, i) + (k == synths::lama ? ".vibdepth" : k == synths::vcs3 ? ".sticky" : k == synths::mangler ? ".p" : k == synths::avr ? ".a0" : ".wheel"))) w->set(static_cast<float>(d2) / 127.0f);
                } else if (status == 0xb0 && (d1 == 123 || d1 == 120)) synth.allNotesOff();
            });
    // MC-202: notes on any channel play its synth live
    midiHub.setInternal(MidiHub::mc202Out, [this](const unsigned char* bytes, std::size_t count) {
        if (count < 2) return;
        const int status = bytes[0] & 0xf0, d1 = bytes[1], d2 = count >= 3 ? bytes[2] : 0;
        Mc202& m = engine.mc202();
        if (status == 0x90 && d2 > 0) m.noteOn(d1, d2);
        else if (status == 0x80 || status == 0x90) m.noteOff(d1);
    });
    midiHub.setInternal(MidiHub::slicerOut, [this](const unsigned char* bytes, std::size_t count) {   // the LOOP page's SLICER
        if (count < 2) return;
        const int status = bytes[0] & 0xf0, d1 = bytes[1], d2 = count >= 3 ? bytes[2] : 0;
        SlicerCell& s = engine.slicerCell();
        if (status == 0x90 && d2 > 0) s.noteOn(d1, d2);
        else if (status == 0x80 || status == 0x90) s.noteOff(d1);
        else if (status == 0xe0) s.control(cell::ctlBend, static_cast<float>((d2 << 7 | d1) - 8192) / 8192.0f);
        else if (status == 0xb0 && (d1 == 123 || d1 == 120)) s.allNotesOff();
    });
    midiHub.setInternal(MidiHub::chip, [this](const unsigned char* bytes, std::size_t count) {
        if (count < 3) return;
        const int slot = (bytes[0] & 0x0f) % ChipRack::slots, status = bytes[0] & 0xf0;
        if (status == 0x90) engine.chips().note(slot, bytes[1], bytes[2]);
        else if (status == 0x80) engine.chips().note(slot, bytes[1], 0);
    });
    hooks.evolverPortsChanged = [this] { evolverLink.reconnect(); };
    // the roll's and the 1601's notes: to the board, or to the voice's MIDI OUT
    odyssey.setNoteRoute([this](int voice, int note, int velocity) {
        const std::pair<int, int> key{voice, note};
        if (velocity == 0) {   // an end: where its start went
            const auto it = routedNotes.find(key);
            if (it == routedNotes.end())
                return false;   // it started on the board
            midiHub.noteOff(it->second.first, it->second.second, note);
            routedNotes.erase(it);
            return true;
        }
        const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
        const Parameter* dest = params.find(p + ".dest");
        const Parameter* channel = params.find(p + ".channel");
        const int d = dest ? dest->intValue() : MidiHub::oddy;
        if (d == MidiHub::oddy)
            return false;
        if (d != MidiHub::off) {
            const int ch = channel ? channel->intValue() : 1;
            midiHub.noteOn(d, ch, note, velocity);
            routedNotes[key] = {d, ch};
        }
        return true;   // OFF: silent
    });
    settingsView.attach(std::move(hooks));
}
