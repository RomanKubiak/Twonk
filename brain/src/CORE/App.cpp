#include "AppParts.hpp"

#include "UI/Widgets/Typing.hpp"

/// @file App.cpp
/// @brief The application: started and stopped, its loop and its frame. The rest of App is in the App*.cpp files beside it.

App::App(Options options)
    : options(std::move(options))
    , cellRack(params)
    , externals(params, engine)
    , video(params, modSources, osc)
    , session(sequencer, params, packs, video, synthPlayer, synthPatches)
    , sessionDialog(session, sessionStore)
    , x0xView(sequencer, params, packs, drumTabs)
    , rollView(transport, synthPlayer, rollNotes, engine, params, packs)
    , tb303View(params, transport)
    , evolverLink(prefs)
    , evolverView(params, evolverLink)
    , looperView(engine, params)
    , chipView(engine, params)
    , rack99View(params, cellRack)
    , polyView(params, cellRack)
    , ctrlrView(params, midiHub)
    , coreModView(engine, params, transport)
    , droneView(engine, params)
    , mixerView(engine, sequencer, params, packs)
    , videoView(video, modSources, grabber)
    , modView(modMatrix)
    , xyPad(params)
    , xyPadView(xyPad, params)
    , stripMixer(engine, sequencer, params, packs)
    , stripDrums(sequencer, params, packs, drumTabs)
    , stripRoutes(modMatrix)
    , stripPad(xyPad, params, 2)
    , settingsView(engine, odyssey, prefs, controlProbe, adcCalibration)
    , transportBar(transport, sequencer, params, sessionDialog, sessionStore, odyssey, arrange)
    , positionBar(sequencer, arrange, [this](double tick) { locate(tick); })
    , menuBar({&x0xView, &acidView, &polyView, &rack99View, &notesView, &ton4bleView, &arrangeView, &chipView, &looperView, &ctrlrView, &coreModView, &droneView, &mixGroup, &videoView, &settingsView})
{
}

App::~App()
{
    shutdown();
}

bool App::init()
{
    profiling = std::getenv("TWONK_PROFILE") != nullptr;
    profileStart = std::chrono::steady_clock::now();
    nextProfile = profileStart + std::chrono::seconds(10);
    // touch is fed to ImGui in handleTouch(), so no emulated mouse events on top of it
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return false;
    }

    Uint32 windowFlags = SDL_WINDOW_ALLOW_HIGHDPI;
    if (options.fullscreen)
        windowFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    // Up to three displays: the largest is the main screen (the 21" touch monitor), the long
    // one the strip (the 8.8" DSI panel) and the other the second screen beside the controls.
    // One display (or a screenshot): just the main one.
    screens::Roles roles;
    const int displays = options.fullscreen && options.screenshotPath.empty() ? SDL_GetNumVideoDisplays() : 1;
    if (displays > 1) {
        std::vector<screens::Size> sizes;
        for (int d = 0; d < displays; ++d) {
            SDL_Rect r{};
            SDL_GetDisplayBounds(d, &r);   // failed: 0x0, the last one chosen for anything
            sizes.push_back({r.w, r.h});
            std::printf("display %d: %s %dx%d\n", d, SDL_GetDisplayName(d) ? SDL_GetDisplayName(d) : "?", r.w, r.h);
        }
        roles = screens::assign(sizes);
    }
    const int mainDisplay = roles.main;
    window = SDL_CreateWindow("twonk", SDL_WINDOWPOS_CENTERED_DISPLAY(mainDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(mainDisplay),
                              options.width, options.height, windowFlags);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return false;
    }
    renderer = SDL_CreateRenderer(window, -1, options.screenshotPath.empty() ? SDL_RENDERER_PRESENTVSYNC : 0);
    videoView.setRenderer(renderer);
    if (!renderer) {
        std::fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        return false;
    }
    if (options.fullscreen)
        SDL_ShowCursor(SDL_DISABLE);

    SDL_StartTextInput();   // a computer's keyboard, when there is one
    SDL_RendererInfo info;
    SDL_GetRendererInfo(renderer, &info);
    int outputWidth = 0;
    int outputHeight = 0;
    SDL_GetRendererOutputSize(renderer, &outputWidth, &outputHeight);
    std::printf("video %s, renderer %s, %dx%d\n", SDL_GetCurrentVideoDriver(), info.name, outputWidth, outputHeight);

    IMGUI_CHECKVERSION();
    mainContext = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigInputTrickleEventQueue = true;
    if (options.fullscreen)
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;  // else the backend re-shows the cursor every frame

    const float uiScale = options.uiScale > 0.0f ? options.uiScale : uiScaleFor(outputWidth, outputHeight);
    std::printf("main screen: scale %.2f\n", static_cast<double>(uiScale));
    mainScale = uiScale;
    Theme::apply(uiScale);

    loadFonts(Theme::baseFontSize * uiScale);

    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);
    if (std::getenv("TWONK_IDCHECK"))   // report ID conflicts on stderr (src/UI/IdCheck.cpp)
        ImGui::GetCurrentContext()->TestEngineHookItems = true;
    imguiReady = true;
    if (roles.small >= 0 && !openScreen(second, roles.small, "second"))
        std::fprintf(stderr, "second screen: could not open display %d\n", roles.small);
    if (roles.strip >= 0) {
        if (!openScreen(strip, roles.strip, "strip"))
            std::fprintf(stderr, "strip screen: could not open display %d\n", roles.strip);
    } else if (const char* page = std::getenv("TWONK_STRIP"); page && !options.fullscreen) {
        // without the panel: a window of its size, on page 0-4 (a screenshot saves it too)
        if (openScreen(strip, 0, "strip", {480, 1920})) strip.page = std::clamp(std::atoi(page), 0, 3);
    }

    noteSources.setTempo = [this](double bpm) {   // a Schaltwerk's TEMPO, or a pattern's own
        if (Parameter* t = params.find("transport.tempo")) t->set(static_cast<float>(bpm));
        else transport.setTempo(bpm);
    };
    session.setTb303Bank(&tb303Bank);
    session.setMc202(&engine.mc202());
    session.setNoteSources(&noteSources);
    session.setDrumTabs(&drumTabs);
    session.setGroupNames(groupNames.data());
    session.setXyPad(&xyPad);
    tb303View.setBank(&tb303Bank);
    tb303View.setSequencerView(options.tbView);
    evolverView.setSequencerShown(options.evoSequencer);
    if (options.loopDemo)
        looperView.demo();
    if (options.chipDemo)
        chipView.demo();
    if (!second.window)   // (the strip's ROUTES are a page among others: they can stay behind another)
        settingsView.setModView(&modView);   // MOD: on the second screen, or a CONFIG tab without one
    rollView.play = [this](int voice, int note, int velocity, bool down) {   // its keys, on the screen
        if (down) rollNotes.on(voice, note, velocity, 0);
        else rollNotes.off(voice, note, 0);
    };
    // the pickers of values and signals: what the session has, by its path (AppPaths.cpp)
    rollView.events = [this] { return noteEvents(); };
    rollView.where = [this](const Parameter& p) { return parampath::of(p, pathNames()); };
    for (ModView* view : {&modView, &stripRoutes}) {
        view->sources = [this] { return routeSources(); };
        view->targets = [this] { return routeTargets(); };
        view->path = [this](const std::string& key) { return routePath(key); };
        view->meter = [](const std::string& key) { return key.rfind("sig:", 0) == 0 ? ModMatrix::readSignal(key) : 0.0f; };
        view->look = [this] { controlProbe.want(true); };
    }
    videoView.sourceList = [this] { return pictureSources(); };
    videoView.sourcePath = [this](int source) { return parampath::text(sourcePath(modSources.at(source))); };
    session.setStanding([this](const std::string& id) {
        const std::optional<float> held = rollNotes.links.standing(id);
        if (held) return held;
        if (const auto run = runHeld.find(id); run != runHeld.end()) return std::optional<float>(run->second);
        const std::optional<float> curve = arrange.standing(id);
        return curve ? curve : ton4ble.standing(id);
    });
    attachClips();
    attachArrange();
    cellRack.others = [this](std::vector<CellRack::Status>& out) {   // the sequencers, in CONFIG's list of cells
        for (const auto& source : noteSources.all()) {
            const CellHost* host = source->host();
            if (!host) continue;
            CellRack::Status st;
            st.slot = "NOTES " + source->name();
            st.program = source->kind == NoteSource::arp1601 ? "seq1601" : NoteSource::kindWord(source->kind);
            st.live = host->live();
            st.pid = host->pid();
            st.restarts = host->restarts();
            st.late = host->lateBlocks();
            st.synchronous = host->isSynchronous();
            st.event = host->lastEvent();
            out.push_back(std::move(st));
        }
    };
    cellRack.restartOthers = [this] {
        for (const auto& source : noteSources.all())
            if (source->host()) source->restart();
    };
    settingsView.setTab(options.settingsTab);
    if (options.dark)
        Theme::setDark(true);
    if (options.seqNotes)          // for trying the sequencer without reaching the screen
        if (NoteSource* seq = noteSources.find(NoteSource::arp1601, 1)) seq->load("row 0 " + std::to_string(Seq1601::oddy1) + " 0 36 24");
    mixerView.openEffects(options.effects);
    cellRack.setMidiService(&cellMidi);
    for (int k = 0; k < synths::poly; ++k)   // the synths that are cells
        for (int i = 0; i < synths::each; ++i) cellRack.addInstrument(&engine.synth(k, i));
    cellRack.addInstrument(&engine.slicerCell());
    for (InstrumentCell* drum : engine.drumCells()) cellRack.addInstrument(drum);   // each drum voice's model
    cellRack.setPipelinedList(prefs.get(Prefs::cellsPipelined));
    coreModView.setCells(&cellRack);
    engine.setCells(&cellRack);
    cellRack.setPresetShelf(&insertPresets);
    for (MixerView* m : {&mixerView, &stripMixer}) {
        m->setCells(&cellRack);
        m->setExternals(&externals);
        m->setPresets(&stripPresets);
        m->setInsertPresets(&insertPresets);
        m->setGroupNames(groupNames.data());
        m->openRouting = [this] { menuBar.select("ROUTING"); };   // the EXTERNAL's ends are patched there
    }
    for (X0xView* d : {&x0xView, &stripDrums}) d->setGroupNames(groupNames.data());
    mixerView.expandStrip(options.stripExpand);
    if (options.stripPresets >= 0)
        mixerView.openPresets(options.stripPresets);
    if (!options.effectList.empty())
        mixerView.openEffectList(options.effectList);
    // the transport's time is the engine's sample clock, and its line the audio thread's
    transport.setFrameSource([this] { return engine.isRunning() ? static_cast<std::int64_t>(engine.framesRendered()) : std::int64_t{-1}; },
                             [this] { return engine.isRunning() ? static_cast<double>(engine.sampleRate()) : 48000.0; });
    transport.setLine(&engine.transportLine());
    if (options.startPlaying)
        transport.play();
    if (options.videoEdit >= 0)
        videoView.editSlot(options.videoEdit);
    if (options.stepMenuTrack >= 0)
        viewOfTrack(options.stepMenuTrack).openStepMenu(options.stepMenuTrack, options.stepMenuStep);


    // Discover the drum-machine SFZ packs deployed next to the binary (packs/).
    char* packsBase = SDL_GetBasePath();
    // The media folder (the settings' MEDIA STORAGE: a fast drive) holds them when a deploy put
    // them there, else they are read next to the binary. The user's own (SAVE AS PACK on a kit
    // tab) go in its drumpacks/, apart from packs/, which a deploy replaces whole.
    std::string& userPacks = userPacksDir;
    std::string packsDir = std::string(packsBase ? packsBase : "./") + "packs";
    localPacks = packsDir;
    if (options.screenshotPath.empty()) {
        char* pref = SDL_GetPrefPath("twonk", "twonk");
        const std::string dataDir = pref ? pref : "";
        SDL_free(pref);
        Prefs early;   // the settings are read in full later; the folder is needed now
        if (!dataDir.empty())
            early.load(dataDir + "prefs.conf");
        bool missing = false;
        const std::string media = mediaFolder(!options.sessionDir.empty() ? options.sessionDir : early.get(Prefs::sessionsDir), dataDir, missing);
        if (!media.empty()) {
            if (holdsPacks(std::filesystem::path(media) / "packs"))
                packsDir = (std::filesystem::path(media) / "packs").string();
            userPacks = (std::filesystem::path(media) / "drumpacks").string();
        }
    } else if (const char* dir = std::getenv("TWONK_USER_PACKS")) {   // screenshots: the user's packs too
        userPacks = dir;
    }
    packs.load(packsDir, userPacks);
    std::fprintf(stderr, "packs: %zu from %s%s%s\n", packs.machines().size(), packsDir.c_str(), userPacks.empty() ? "" : ", yours from ",
                 userPacks.c_str());
    const X0xView::SavePack savePack = [this](const std::string& title, const std::vector<SoundPick>& picks) {
        if (userPacksDir.empty())
            return std::string("NO SETTINGS FOLDER TO SAVE IN");
        std::string error;
        if (packs.saveUserPack(userPacksDir, title, picks, error) < 0)
            return error.empty() ? std::string("NOT SAVED") : error;
        userPacksAdded();   // the new machine is the last
        return std::string();
    };
    x0xView.setLocks(&paramLocks);
    stripDrums.setLocks(&paramLocks);
    x0xView.setSavePack(savePack);
    stripDrums.setSavePack(savePack);
    // a drum preset tapped in its picker is heard: one hit, a moment later, when its new values
    // have reached the voice (and a cell model's process)
    const auto audition = [this](int track) {
        DrumSynth::Hit hit;
        hit.level = 0.9f;
        engine.drumHit(Sequencer::slotOf(track), hit, 0.25, 0.06);
    };
    x0xView.setAudition(audition);
    stripDrums.setAudition(audition);
    // a sampler track's sound likewise (its machine is loaded already)
    const auto auditionSample = [this](int track) {
        if (engine.isRunning()) triggerSample(track, Track::Step{}, 0.0, 1, 0);
    };
    x0xView.setSampleAudition(auditionSample);
    stripDrums.setSampleAudition(auditionSample);
    const auto levels = [this](int track, bool& clipped) {
        const LevelMeter::Reading r = engine.trackLevels(track);
        clipped = std::max(r.peak[0], r.peak[1]) >= 0.98f;
        return r.peak;
    };
    x0xView.setLevels(levels);
    x0xView.setMachineAudition([this](int track) {
        Track::Step data;
        data.on = true;
        triggerMachine(track, data, 0.0, 1, 0);
    });
    x0xView.setMachinePanel([this](const std::string& prefix, ImVec2 pos, ImVec2 size) {
        CellRack::Panel panel = cellRack.panel(prefix);
        cellpanel::draw(panel, pos, size);
    });
    stripDrums.setLevels(levels);
    {
        // the machines' ROMs: roms/ next to the binary (deployed), or the repo's food/roms
        const std::filesystem::path base(packsBase ? packsBase : "./");
        std::filesystem::path roms = base / "roms";
        for (std::filesystem::path up = base; !std::filesystem::exists(roms) && up.has_parent_path() && up != up.parent_path(); up = up.parent_path())
            if (std::filesystem::exists(up / "resources" / "roms")) roms = up / "resources" / "roms";
        if (!std::filesystem::exists(roms) && std::filesystem::exists("/food/roms")) roms = "/food/roms";   // the build container's
        char* pref = SDL_GetPrefPath("twonk", "twonk");
        chip::setFolders(roms.string(), pref ? pref : "./");
        // the CTRLR page's device files: ctrlr6/ next to the binary (deployed), the repo's, or the container's
        std::filesystem::path devices = base / "ctrlr6";
        for (std::filesystem::path up = base; !std::filesystem::exists(devices) && up.has_parent_path() && up != up.parent_path(); up = up.parent_path())
            if (std::filesystem::exists(up / "ctrlr6")) devices = up / "ctrlr6";
        if (!std::filesystem::exists(devices) && std::filesystem::exists("/ctrlr6")) devices = "/ctrlr6";
        ctrlrDevices = devices.string();
        ctrlrState = options.screenshotPath.empty() && pref ? std::string(pref) + "ctrlr6.json" : std::string();
        schaltwerkState = options.screenshotPath.empty() && pref ? std::string(pref) + "schaltwerk.json" : std::string();
        SDL_free(pref);
    }
    SDL_free(packsBase);
    midiHub.refreshDevices();   // the devices' names, for the MIDI OUT parameters' lists
    registerParameters();
    // the NOTES sequencers register parameters of their own: after the tracks, whose places are counted
    noteSources.added = [this](NoteSource& s) {   // SCHALTWERK 1's memory, kept from the last time as the hardware's is
        if (s.kind != NoteSource::schaltwerk || s.number != 1 || schaltwerkState.empty()) return;
        std::ifstream in(schaltwerkState);
        std::stringstream text;
        text << in.rdbuf();
        if (!text.str().empty()) s.load("memory " + text.str());
    };
    noteSources.addDefaults();
    synths::refresh(params);
    nameMidiDestinations();
    rec::Recorder::get().start = [this] { transport.play(); };
    if (!options.view.empty() && !menuBar.select(options.view.c_str()))
        std::fprintf(stderr, "unknown view %s\n", options.view.c_str());
    if (options.expandTrack >= 0)
        viewOfTrack(options.expandTrack).setExpanded(options.expandTrack, true, false);
    x0xView.setDrumPage(options.synthPage);
    if (const char* steps = std::getenv("TWONK_DRUM_TABS"))   // kit tabs and asks, for screenshots
        x0xView.script(steps);
    pushCoreMods();   // the MOD page's settings as they start
    pushDrones();
    pushMc202();
    pushPartials();
    for (int k = 0; k < synths::poly; ++k)
        for (int i = 0; i < synths::each; ++i) pushSynth(k, i);
    pushOutputs();
    pushTascam();
    tascam.start();   // finds the US-16x08 (now or when plugged in) and sends it all of this
    mixerView.setTascam(&tascam);
    stripMixer.setTascam(&tascam);
    stripMixer.setGlitch(true);   // the strip screen's own look
    routingView.setTascam(&tascam);
    settingsView.setTascam(&tascam);
    network = std::make_unique<Network>(engine, prefs, transport, grabber);
    settingsView.setNetwork(network.get());
    settingsView.setCells(&cellRack);
    transportBar.setNetwork(network.get());
    devices.start();
    qwiic.start();
    pads.start();
    settingsView.setControllers(&bluetooth, &pads);
    settingsView.setHeadphones(&headphones);
    bluetooth.onHeadphones = [this](const Bluetooth::Device& d) { headphones.choose(d.address, d.name, false); };
    if (std::getenv("TWONK_PAD_DEMO")) headphones.demo();
    droneView.setThermal(&qwiic, [this](int way) { prefs.set(Prefs::thermalWay, std::to_string(way)); });
    transportBar.setDevices(&devices);
    routingView.setMixer(&mixerView);
    routingView.setEngine(&engine);
    routingView.setEffects(&cellRack, &externals);
    routingView.setNotes(&noteSources);
    routingView.setDestinationShown([this](int d) { return destinationHere(d); });
    looperView.setStripShown([this](int t) { return t < Sequencer::poolSize ? sequencer.isActive(t) : mixerStripShown(t); });
    // the CTRLR instances' parameters come after every fixed one, so those keep their indexes
    ctrlrView.setup(ctrlrDevices, ctrlrState);
    for (int v = 1; v <= SynthPatches::voiceCount; ++v)   // the board's voices: an ODDY instance each
        ctrlrView.instanceFor("oddy", v);
    pushEngineState();
    activeTracks.clear();
    for (int track = 0; track < static_cast<int>(sequencer.tracks().size()); ++track)
        activeTracks.push_back(sequencer.isActive(track));
    followMachines();
    appliedLayout = sequencer.layoutVersion();  // the start layout; the engine loads its instruments itself

    // Optional OSC link to the ODROID-C2 visualizer. Set TWONK_OSC_TARGET=host:port (the C2's
    // address and c2app's port) to enable it; unset = no-op. Opened even for headless screenshots
    // so the VIDEO view can be captured against a stand-in C2.
    osc.openFromEnv();

    // Audio/MIDI engine + external control. Skipped in headless screenshot runs, which have no audio
    // device and must stay deterministic; a failure to open audio is non-fatal so the UI still comes up.
    if (std::getenv("TWONK_KEY_NAMES")) widgets::keyboardNoteNames = true;   // screenshots: every key named
    if (options.screenshotPath.empty()) {
        char* prefPath = SDL_GetPrefPath("twonk", "twonk");
        prefsDir = prefPath ? prefPath : "";
        engine.setConfigPath(prefsDir + "settings.conf");
        SDL_free(prefPath);
        applyPrefs();
        {   // the sample rate and buffer CONFIG chose
            const int rate = std::atoi(prefs.get("audio.rate", "48000").c_str());
            const int period = std::atoi(prefs.get("audio.period", "0").c_str());
            engine.setStreamFormat(static_cast<unsigned>(rate > 0 ? rate : 48000), static_cast<unsigned>(std::max(0, period)));
        }
        headphones.setLevel(std::clamp(static_cast<float>(std::atof(prefs.get(Prefs::headphonesLevel, "0.5").c_str())), 0.0f, 1.0f));
        headphones.choose(prefs.get(Prefs::headphones), prefs.get(Prefs::headphonesName));
        if (engine.start())
            loadAllTracks();
        else
            std::fprintf(stderr, "engine failed to start; will keep retrying\n");

        // MIDI control: a virtual input port, with default CC bindings for each track's cutoff and
        // decay so an external controller automates the same parameters the UI edits.
        auto midi = std::make_unique<MidiControl>();
        if (midi->open(-1)) {
            const std::string chosen = prefs.get(Prefs::midiInput);
            if (!chosen.empty())
                midi->openNamed(chosen);      // a controller picked in the settings
            midiControl = midi.get();
            const int tracks = std::min<int>(8, static_cast<int>(sequencer.tracks().size()));
            for (int i = 0; i < tracks; ++i) {
                midi->bind(20 + i, "track." + std::to_string(i) + ".sample.cutoff");
                midi->bind(30 + i, "track." + std::to_string(i) + ".sample.decay");
            }
            controls.push_back(std::move(midi));
            refreshMidiDevices();   // and the devices marked CONTROL
        }

        // shader choice + modulation routings, per shader
        video.setConfigPath(prefsDir.empty() ? std::string() : prefsDir + "video.conf");

        // push the current parameter state to every surface once (HUI displays, LEDs, motor faders)
        for (int i = 0; i < params.count(); ++i)
            for (std::unique_ptr<ControlSource>& control : controls)
                control->sync(params.at(i));
    }

    // a headless run asked to sound into nothing (Engine::start, TWONK_AUDIO=null)
    if (!options.screenshotPath.empty() && std::getenv("TWONK_AUDIO") && engine.start()) loadAllTracks();
    // Session files: named saves plus the autosave ring, written on their own thread.
    session.setModMatrix(&modMatrix);   // the MOD routes are part of a session
    // --session-dir wins over the folder chosen in the settings, which wins over the default
    const std::string chosenRoot = mediaChosen();
    const std::string root = mediaFolder(chosenRoot, prefsDir, mediaMissing);
    if (mediaMissing) {
        std::fprintf(stderr, "media: %s is not there (drive not mounted?) - using %s\n", chosenRoot.c_str(), root.c_str());
        startedWithoutMedia = true;
        mediaAwaySince = std::time(nullptr);
    }
    openMedia(root);
    mediaWatch.watch(chosenRoot);
    attachSettings();
    // A restart - a reboot, a crash, a new build deployed - comes back to where it was,
    // synth program, piano roll and 1601 included. A screenshot renders a known state.
    // Nothing to come back to (or --fresh): an empty project - no NOTES tabs, the 303s off.
    // A screenshot keeps the defaults it was made with.
    if (options.screenshotPath.empty() && (options.fresh || !sessionStore.active() || !restoreLastSession())) {
        noteSources.apply("source none 0\n");
        Session::emptyProject(params);
    }
    session.mark();  // the start-up state is not worth a ring slot
    nextAutosave = std::chrono::steady_clock::now() + std::chrono::seconds(options.autosaveSeconds);
    if (options.dialog == "open")
        sessionDialog.show(SessionDialog::Mode::open);
    else if (options.dialog == "save")
        sessionDialog.show(SessionDialog::Mode::save);
    return true;
}

void App::shutdown()
{
    // Let go of the synth board first. It is a separate machine and keeps playing
    // whatever it was last told to: a note left gated here sounds until someone
    // power-cycles it, and restarting this service would do exactly that.
    ton4ble.silence();
    arrange.silence();
    noteSources.silence();
    synthPlayer.silence(rollNotes);
    rollNotes.stopped();
    odyssey.allNotesOff();

    qwiic.stop();   // the small display goes dark
    pads.stop();
    headphones.stop();
    bluetooth.stop();
    autosave();
    sessionStore.stop();  // finishes every queued write
    for (int i = 0; i < synths::each; ++i) midiHub.setInternal(MidiHub::synthOut(synths::poly, i), nullptr);
    engine.setCells(nullptr);
    midiHub.setInternal(MidiHub::rackOut, nullptr);
    for (int l = 0; l < fxlines::count; ++l) midiHub.setInternal(MidiHub::fxOut + l, nullptr);
    midiHub.setInternal(MidiHub::vacmodOut, nullptr);   // the hub outlives cellRack: no more MIDI into it
    network.reset();      // the stream ended, the taps off the engine
    engine.stop();
    closeScreen(second);
    closeScreen(strip);
    if (imguiReady) {
        ImGui::SetCurrentContext(mainContext);
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        imguiReady = false;
    }
    if (renderer) gldraw::forget(renderer), SDL_DestroyRenderer(renderer);
    if (window)
        SDL_DestroyWindow(window);
    renderer = nullptr;
    window = nullptr;
    SDL_Quit();
}

void App::handleTouch(const SDL_Event& event)
{
    // On KMS/DRM there is no window under the emulated mouse, so SDL's touch-to-mouse events
    // carry window id 0 and the ImGui backend drops them. Feed the first finger in directly.
    const SDL_TouchFingerEvent& finger = event.tfinger;
    if (event.type == SDL_FINGERDOWN) {   // for SETTINGS > CONTROL: is the panel being heard
        ++touchCount;
        lastTouch = std::chrono::steady_clock::now();
        lastTouchX = finger.x;
        lastTouchY = finger.y;
    }
    // each panel drives its own screen; the second's events go to its own ImGui
    SecondScreen* const on = screenOfTouch(finger.touchId);
    ImGuiContext* const context = on ? on->context : mainContext;
    SDL_FingerID& primary = on ? on->finger : primaryFinger;
    ImVec2 at;
    if (on) {   // where it is on the picture, which may be turned on the panel
        const screens::Size up = on->turn.upright();
        const screens::Point p = on->turn.fromPanel({finger.x * static_cast<float>(on->turn.panel.w), finger.y * static_cast<float>(on->turn.panel.h)});
        ImGui::SetCurrentContext(context);
        const ImVec2 shown = ImGui::GetIO().DisplaySize;
        at = ImVec2(p.x / static_cast<float>(up.w) * shown.x, p.y / static_cast<float>(up.h) * shown.y);
        ImGui::SetCurrentContext(mainContext);
    } else {
        at = ImVec2(finger.x * ImGui::GetIO().DisplaySize.x, finger.y * ImGui::GetIO().DisplaySize.y);
    }
    if (event.type == SDL_FINGERDOWN && primary < 0)
        primary = finger.fingerId;
    if (finger.fingerId != primary) {   // another finger: to the knobs, faders and sliders it lands on
        if (event.type == SDL_FINGERDOWN) widgets::touch::down(context, static_cast<long long>(finger.fingerId), at);
        else if (event.type == SDL_FINGERUP) widgets::touch::up(context, static_cast<long long>(finger.fingerId), at);
        else widgets::touch::move(context, static_cast<long long>(finger.fingerId), at);
        return;
    }

    ImGui::SetCurrentContext(context);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(at.x, at.y);
    if (event.type == SDL_FINGERDOWN) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    } else if (event.type == SDL_FINGERUP) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        primary = -1;
    }
    ImGui::SetCurrentContext(mainContext);
    if (options.debugInput && event.type != SDL_FINGERMOTION)
        std::printf("finger %s %.3f %.3f\n", event.type == SDL_FINGERDOWN ? "down" : "up", finger.x, finger.y);
}

void App::handleEvent(const SDL_Event& event)
{
    if (event.type == SDL_FINGERDOWN || event.type == SDL_FINGERUP || event.type == SDL_FINGERMOTION) {
        handleTouch(event);
        return;
    }
    ImGui_ImplSDL2_ProcessEvent(&event);
    switch (event.type) {
    case SDL_QUIT:
        quit = true;
        break;
    case SDL_TEXTINPUT:
        if (widgets::typing::wanted()) widgets::typing::give({widgets::typing::Key::text, event.text.text});
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP: handleKey(event.key); break;
    default:
        break;
    }
}

void App::handleKey(const SDL_KeyboardEvent& key)
{
    const bool down = key.state == SDL_PRESSED;
    const auto play = [this](const std::optional<ComputerKeys::Note>& n) {
        if (n) livePlay.hear("computer keys", {static_cast<unsigned char>(n->on ? 0x90 : 0x80), static_cast<unsigned char>(n->note), static_cast<unsigned char>(n->on ? 100 : 0)});
    };
    if (!down) {
        play(computerKeys.up(key.keysym.scancode));   // whatever is on the screen by now
        return;
    }
    const SDL_Keycode k = key.keysym.sym;
    const bool control = (key.keysym.mod & KMOD_CTRL) != 0;
    if (control && k == SDLK_q) {
        quit = true;
        return;
    }
    if (widgets::typing::wanted()) {
        using widgets::typing::Key;
        static constexpr std::pair<SDL_Keycode, Key::Kind> others[] = {{SDLK_BACKSPACE, Key::back}, {SDLK_DELETE, Key::del}, {SDLK_LEFT, Key::left}, {SDLK_RIGHT, Key::right}, {SDLK_HOME, Key::home},
                                                                       {SDLK_END, Key::end}, {SDLK_RETURN, Key::enter}, {SDLK_KP_ENTER, Key::enter}, {SDLK_ESCAPE, Key::escape}};
        for (const auto& [code, kind] : others)
            if (k == code) widgets::typing::give({kind, {}});
        if (control && k == SDLK_v)
            if (char* clip = SDL_GetClipboardText()) widgets::typing::give({Key::text, clip}), SDL_free(clip);
        return;
    }
    if (key.repeat || (key.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) != 0) return;
    if (k == SDLK_SPACE) transport.togglePlay();
    else if (k >= SDLK_F1 && k <= SDLK_F12) menuBar.select(static_cast<std::size_t>(k - SDLK_F1));
    else if (k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) computerKeys.shift(k == SDLK_PAGEUP ? 1 : -1);
    else play(computerKeys.down(key.keysym.scancode));
}

void App::drawFrame()
{
    widgets::typing::frame();
    const auto frameStart = std::chrono::steady_clock::now();
    struct FrameEnd {  // the UI's own cost, measured up to the present call (which waits for the display)
        App& app;
        std::chrono::steady_clock::time_point start;
        ~FrameEnd() { app.uiNanos += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count(); ++app.uiFrames; }
    } frameEnd{*this, frameStart};
    if (profiling) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= nextProfile) {
            const double seconds = std::chrono::duration<double>(now - profileStart).count();
            std::printf("load: ui %.1f%% (%.0f fps, render %.1f%%, %lld vertices a frame)  %s\n",
                        static_cast<double>(uiNanos) * 1e-9 / seconds * 100.0, static_cast<double>(uiFrames) / seconds,
                        static_cast<double>(submitNanos) * 1e-9 / seconds * 100.0,
                        static_cast<long long>(uiFrames > 0 ? vertices / uiFrames : 0), engine.loadReport().c_str());
            std::string events;
            for (const auto& [type, count] : eventCounts) {
                char part[32];
                std::snprintf(part, sizeof part, " 0x%x:%d", type, count);
                events += part;
            }
            std::printf("events:%s\n", events.c_str());
            eventCounts.clear();
            uiNanos = 0;
            submitNanos = 0;
            vertices = 0;
            uiFrames = 0;
            profileStart = now;
            nextProfile = now + std::chrono::seconds(10);
        }
    }
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    // screenshots: "x,y>x,y ...", drags on the whole screen from frame 60 on, twelve frames each (a tap: twice the same place;
    // the last with a ! after it: held)
    if (static const char* const drags = options.screenshotPath.empty() ? nullptr : std::getenv("TWONK_DRAG"); drags) {
        const int frame = ImGui::GetFrameCount() - 60;
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        int used = 0, n = 0;
        for (const char* at = drags; frame >= 0 && std::sscanf(at, " %f,%f>%f,%f%n", &x0, &y0, &x1, &y1, &used) == 4; at += used, ++n) {
            if (frame / 12 != n) continue;
            const float t = std::clamp(static_cast<float>(frame % 12 - 2) / 6.0f, 0.0f, 1.0f);
            ImGui::GetIO().AddMousePosEvent(x0 + t * (x1 - x0), y0 + t * (y1 - y0));
            if (frame % 12 == 1) ImGui::GetIO().AddMouseButtonEvent(0, true);
            // "x,y>x,y&x,y>x,y": a second finger with it
            float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
            int more = 0;
            if (std::sscanf(at + used, "&%f,%f>%f,%f%n", &u0, &v0, &u1, &v1, &more) == 4) {
                const ImVec2 second(u0 + t * (u1 - u0), v0 + t * (v1 - v0));
                if (frame % 12 == 2) widgets::touch::down(mainContext, 2, second);
                else if (frame % 12 == 10) widgets::touch::up(mainContext, 2, second);
                else widgets::touch::move(mainContext, 2, second);
            }
            used += more;
            if (frame % 12 == 10 && at[used] != '!') ImGui::GetIO().AddMouseButtonEvent(0, false);
        }
    }
    // the same: "text" typed from frame 60 on, a letter every other frame, \n the ENTER
    if (static const char* const text = options.screenshotPath.empty() ? nullptr : std::getenv("TWONK_TYPE"); text) {
        const int at = ImGui::GetFrameCount() - 60;
        if (at >= 0 && at % 2 == 0 && at / 2 < static_cast<int>(std::strlen(text))) {
            SDL_Event e{};
            const char c = text[at / 2];
            e.type = SDL_KEYDOWN, e.key.state = SDL_PRESSED;
            e.key.keysym.sym = c == '\n' ? SDLK_RETURN : static_cast<SDL_Keycode>(c);
            e.key.keysym.scancode = SDL_GetScancodeFromKey(e.key.keysym.sym);
            handleEvent(e);
            if (c != '\n') e = {}, e.type = SDL_TEXTINPUT, e.text.text[0] = c, handleEvent(e);
        }
    }
    ImGui::NewFrame();

    updateLayout();
    engine.setTb303Transport(transport.isPlaying(), transport.tempo());   // the acid sequencers follow it
    proOneMemory();
    engine.mc202().transportRunning.store(transport.isPlaying(), std::memory_order_relaxed);   // the MC-202 too
    engine.mc202().transportTempo.store(static_cast<float>(transport.tempo()), std::memory_order_relaxed);
    mc202Out();
    rackMidiOut();
    if (const unsigned links = engine.inputLinks(); links != tascamLinksSeen) {   // a pair linked or split: the hardware follows
        tascamLinksSeen = links;
        pushTascam();
    }
    engine.looper().setTransport(transport.isPlaying(), transport.tempo());   // and the looper's beat clock
    {   // the SLICER: its kit to its cell, and onto the media a couple of seconds after it changed
        Slicer& sl = engine.slicer();
        sl.poll();
        static double changedAt = -1.0;
        if (!sl.unsaved() || sl.empty() || sessionsRoot.empty()) {
            changedAt = -1.0;
        } else if (changedAt < 0.0) {
            changedAt = ImGui::GetTime();
        } else if (ImGui::GetTime() - changedAt > 2.0) {
            std::string error;
            if (!sl.save((std::filesystem::path(sessionsRoot) / "slicer").string(), error, sl.sampleUnsaved()))
                std::fprintf(stderr, "slicer: %s\n", error.c_str());
            sl.markSaved();
            changedAt = -1.0;
        }
    }
    chipView.frame();   // a --chip-demo waiting for the restored session
    if (static bool shown = false; !shown && std::getenv("TWONK_TON4BLE") && !options.screenshotPath.empty()) shown = true, ton4bleView.demo();
    if (static bool shown = false; !shown && std::getenv("TWONK_ARRANGE") && !options.screenshotPath.empty()) shown = true, arrangeView.demo();
    {   // the visualizer's touch screen (the C2's) plays the pad too
        static std::uint32_t touchSeen = 0;
        float tx = 0.0f, ty = 0.0f;
        bool tdown = false;
        if (video.remoteTouch(tx, ty, tdown, touchSeen)) {
            modSources.setTouch(tx, ty, tdown);   // TOUCH X / Y / DOWN, for the shaders' routes and the rest
            if (tdown || xyPad.fingerSource() == 1) xyPad.finger(tdown, tx, ty, 1);
        }
        // NEON SIEGE played on the C2: its sounds come from here, on the GAME strip
        for (const VideoControl::Sfx& s : video.takeSfx()) {
            if (s.sound < 0 || s.sound >= arcade::soundCount) continue;
            if (Parameter* on = params.find("game.1.on"); on && !on->boolValue()) on->set(1.0f);
            ArcadeView::play(engine.sfx(), params, static_cast<arcade::Sound>(s.sound), s.pan, s.pitch, s.gain);
        }
    }
    movePad();
    pollPads();
    runModulation();
    pollControls();
    pollMidiPorts();
    liveFrame();
    cellRack.setTransport(transport.tempo(), static_cast<double>(transport.tick()) / 24.0, transport.isPlaying());
    if (!cellsScanned) {   // every cell there is, once (CONFIG > CELLS rescans)
        cellsScanned = true;
        cellRack.catalog().scan();
    }
    if (sequencer.layoutVersion() != drumLayoutSeen) {   // a drum voice's cell runs while its track is in use
        drumLayoutSeen = sequencer.layoutVersion();
        for (int v = 0; v < DrumSynth::voiceCount; ++v)
            engine.setDrumVoiceActive(v, sequencer.isActive(Sequencer::trackOf(Sequencer::Kind::drumSynth, v)));
    }
    if (synths::refresh(params)) {   // a synth came or went: its strip, its MIDI destination
        updateTrackMix();
        nameMidiDestinations();
    }
    followRack();
    externals.poll();
    cellRack.poll(engine.isRunning() ? engine.sampleRate() : 0);   // a cell for each slot whose effect is one
    if (cellRack.linesVersion() != fxLinesSeen) {   // an effect that takes MIDI came or went
        fxLinesSeen = cellRack.linesVersion();
        nameMidiDestinations();
    }
    mxrControl.poll();   // the twonk mixer's settings and meters
    pollEvolvers();
    pollClockIn();
    // the Evolvers set to follow the Core: start, stop and clock with the transport
    const TransportLine::Snapshot line = transport.snapshot();
    const auto anchorTime = heardAt(static_cast<double>(line.anchorFrame));
    evolverLink.follow(transport.isPlaying(), evoWasPaused, transport.tempo(), line.anchorTick, anchorTime);
    // and the MIDI clock for the CTRLR page's instances that take it, then their onTick hooks
    midiHub.follow(transport.isPlaying(), evoWasPaused, transport.tempo(), line.anchorTick, anchorTime);
    if (++clockSkipAge > 60) {   // once a second: the ports the Evolver link clocks itself, and the free clock
        clockSkipAge = 0;
        saveHeadphones();
        std::vector<std::string> skip;
        for (int u = 0; u < EvolverLink::unitCount; ++u)
            if (evolverLink.isSynced(u) && !evolverLink.outPort(u).empty()) skip.push_back(evolverLink.outPort(u));
        midiHub.setClockSkip(skip);
        midiHub.setClockWhileStopped(prefs.get("midi.clockstopped", "1") == "1");
    }
    ctrlrView.frame();
    updateDroneSources();
    // the grabber runs while the VJ page is looked at, and a few seconds after
    // (and while it is streamed)
    if (grabber.running() && ImGui::GetTime() - videoView.lastDrawn() > 3.0 && !(network && network->streamer().running()) && !partialsWantVideo) grabber.stop();
    if (network) network->frame();
    if (const std::uint64_t strips = mixerStripsShown(); strips != lastStripsShown) {   // a solo whose strip went
        lastStripsShown = strips;
        updateTrackMix();
    }
    evoWasPaused = transport.state() == Transport::State::paused;
    transport.update();
    sequencer.update(transport.tick(), transport.isPlaying());
    // what each track's GROOVE is made up for follows its steps
    {
        const std::vector<Track>& tracks = sequencer.tracks();
        grooveGains.resize(tracks.size(), 1.0f);
        bool moved = false;
        for (std::size_t t = 0; t < tracks.size(); ++t) {
            const float gain = tracks[t].grooveGain();
            if (std::fabs(gain - grooveGains[t]) <= 0.001f) continue;
            grooveGains[t] = gain;
            moved = true;
        }
        if (moved) updateTrackMix();
    }
    odyssey.poll(ImGui::GetTime());
    // the board's sound is the CTRLR page's ODDY instances: a board that has just turned up
    // starts from its own defaults, so it is sent everything they hold
    if (odyssey.isOpen() && !boardWasOpen) ctrlrView.sendAllTo(MidiHub::oddy);
    boardWasOpen = odyssey.isOpen();
    for (int v = 0; v < SynthPlayer::voiceCount; ++v) {   // the board has two notes a voice, what is on MIDI its own number
        const Parameter* dest = params.find("synth.v" + std::to_string(v + 1) + ".midi.dest");
        synthPlayer.setPoly(v, dest && dest->intValue() != MidiHub::oddy && dest->intValue() != MidiHub::off);
    }
    if (!noteSources.find(NoteSource::schaltwerk, 1)) schaltwerkSaved = 0;   // another one starts from its own
    if (const NoteSource* sw = noteSources.find(NoteSource::schaltwerk, 1); sw && !schaltwerkState.empty() && SDL_GetTicks() / 1000.0 - schaltwerkSavedAt > 2.0) {
        // SCHALTWERK 1's memory, as the hardware keeps it: written a moment after a change
        schaltwerkSavedAt = SDL_GetTicks() / 1000.0;
        for (const std::string& line : sw->save())
            if (line.rfind("memory ", 0) == 0) {
                const unsigned now = static_cast<unsigned>(std::hash<std::string>{}(line));
                if (now != schaltwerkSaved && schaltwerkSaved != 0) std::ofstream(schaltwerkState) << line.substr(7);
                schaltwerkSaved = now;
            }
    }
    retryEngine();
    pollMedia();
    updateSessions();
    pumpClips();   // first: which sequencers are heard
    pumpArrange();
    triggerSteps();
    playSources();
    pumpArps();
    if (wasPlaying && !transport.isPlaying())
        rollNotes.stopped(), midiHub.allNotesOff();   // nothing hangs on the hardware after STOP
    wasPlaying = transport.isPlaying();
    if (playAgain) playAgain = false, transport.setStart(arrange.on() ? arrange.cursor : 0.0), transport.play();
    decayEnvelopes();
    modSources.update(transport, sequencer, hitEnv, trackEnv, engine.levels());
    tb303Outputs();
    sendOsc();
    partialsVideo();
    video.update();

    const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(displaySize);
    ImGui::Begin("twonk", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);

    float y = 0.0f;
    transportBar.draw(ImVec2(0.0f, y), displaySize.x);
    y += TransportBar::height();
    positionBar.draw(ImVec2(0.0f, y), displaySize.x);
    y += PositionBar::height();
    const float viewHeight = displaySize.y - y - MenuBar::height();
    if (View* const shown = &menuBar.current(); shown != lastShown) {
        if (lastShown) lastShown->left();
        lastShown = shown;
    }
    menuBar.current().draw(ImVec2(0.0f, y), ImVec2(displaySize.x, viewHeight));
    menuBar.draw(ImVec2(0.0f, displaySize.y - MenuBar::height()), displaySize.x);
    sessionDialog.draw(ImVec2(0.0f, 0.0f), displaySize);
    if (network) network->drawAlert(ImVec2(0.0f, 0.0f), displaySize);   // a failed login says why, over everything
    widgets::drawChoicePicker(ImVec2(0.0f, 0.0f), displaySize);  // over everything, dialogs included

    ImGui::End();
    ImGui::Render();
    widgets::touch::endFrame(mainContext);

    const ImGuiIO& io = ImGui::GetIO();
    SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    const ImVec4 clear = ImGui::ColorConvertU32ToFloat4(Theme::background());
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(clear.x * 255.0f), static_cast<Uint8>(clear.y * 255.0f),
                           static_cast<Uint8>(clear.z * 255.0f), 255);
    SDL_RenderClear(renderer);
    const auto submitStart = std::chrono::steady_clock::now();
    gldraw::render(ImGui::GetDrawData(), renderer);
    submitNanos += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - submitStart).count();
    vertices += ImGui::GetDrawData()->TotalVtxCount;
    if (shotNow) {   // a screenshot asked for: the main screen, before the second one is drawn
        shotNow = false;
        if (const char* home = std::getenv("HOME")) saveScreenshotTo(std::string(home) + "/twonk/screen.bmp");
        if (!shotBack.empty()) menuBar.select(shotBack.c_str());
        if (shotTabBack >= 0 && shotMxr) mxrView.setPage(shotTabBack);
        else if (shotTabBack >= 0) settingsView.setTab(shotTabBack);
    }
}

void App::retryEngine()
{
    if (!options.screenshotPath.empty())
        return;
    const auto now = std::chrono::steady_clock::now();

    // A running device that stops asking for audio has gone away (a USB interface dropped off the
    // bus, as on an undervoltage): close it and open it again once it is back.
    if (engine.isRunning()) {
        const std::uint64_t frames = engine.framesRendered();
        if (frames != watchedFrames) {
            watchedFrames = frames;
            lastAudioProgress = now;
            return;
        }
        if (now - lastAudioProgress < audioStallLimit)
            return;
        std::fprintf(stderr, "engine: audio stopped (device lost?), reopening\n");
        engine.stop();
        engineRetries = 0;
        nextEngineRetry = now;
    }

    // At boot, and after a loss, the interface can take a while to appear: try often at first,
    // then every so often for as long as it takes.
    if (now < nextEngineRetry)
        return;
    nextEngineRetry = now + (engineRetries < engineRetryLimit ? engineRetryInterval : engineRetrySlowInterval);
    ++engineRetries;
    if (engine.start()) {
        loadAllTracks();
        watchedFrames = engine.framesRendered();
        lastAudioProgress = now;
    }
}

int App::run()
{
    if (!init())
        return 1;
    for (const std::string& kind : options.addTracks)
        sequencer.addTrack(kind == "midi" ? Sequencer::Kind::midi : kind == "drumsynth" ? Sequencer::Kind::drumSynth
                                                                                         : Sequencer::Kind::sampler);
    for (const std::string& set : options.sets) {   // after init: every parameter exists by now
        const std::size_t eq = set.find('=');
        Parameter* param = eq == std::string::npos ? nullptr : params.find(set.substr(0, eq));
        if (param)
            param->set(std::strtof(set.c_str() + eq + 1, nullptr));
        else if (eq != std::string::npos) {   // a cell's own, perhaps, which come once it is ready
            params.stash(set.substr(0, eq), std::strtof(set.c_str() + eq + 1, nullptr));
            std::fprintf(stderr, "--set %s: no such parameter yet: kept for when there is\n", set.c_str());
        }
    }

    const bool screenshot = !options.screenshotPath.empty();
    if (!screenshot)
        stallwatch::start(5.0);   // a frame taking longer than this: the UI thread's stack to the log
    auto lastInput = std::chrono::steady_clock::now();
    int padFrame = 0, drawn = 0;
    for (int frame = 0; !quit; ++frame) {
        stallwatch::beat();
        SDL_Event event;
        bool input = false;
        while (SDL_PollEvent(&event)) {
            if (profiling) ++eventCounts[event.type];
            handleEvent(event);
            input = true;
        }
        // Idle (no finger down, nothing touched for a second): every other display refresh is
        // enough, and halves the drawing. A touch wakes it at once.
        const auto now = std::chrono::steady_clock::now();
        if (input || primaryFinger >= 0 || xyPad.anyFingerDown())
            lastInput = now;
        // The pad moving by itself (a ball flying, a take) goes on at the full rate, and the routes
        // it drives with it - but only the screens showing it are drawn for it, the main one's
        // frames being half of them or fewer.
        const bool idle = !screenshot && now - lastInput > std::chrono::seconds(1);
        if (idle && xyPad.moving()) {
            const int every = transport.isPlaying() ? 2 : 3;   // 16 ms each
            if (++padFrame % every != 0) {
                movePad();
                runModulation();
                if (second.page == 1) drawSecondScreen();   // its XY PAD; each draws itself every other time it is asked
                if (strip.page == 3) drawStrip();
                if (SDL_WaitEventTimeout(&event, 16)) {
                    if (profiling) ++eventCounts[event.type];
                    handleEvent(event);
                    lastInput = std::chrono::steady_clock::now();
                } else {
                    continue;
                }
            }
        } else
        // Stopped as well: only the meters move, and a frame every ~40 ms is plenty (the UI
        // costs a good share of a core at full rate). A touch still wakes it at once.
        if (!screenshot && !transport.isPlaying() && now - lastInput > std::chrono::seconds(1)) {
            if (SDL_WaitEventTimeout(&event, 40)) {
                if (profiling) ++eventCounts[event.type];
                handleEvent(event);
                lastInput = std::chrono::steady_clock::now();
            }
        } else if (!screenshot && frame % 2 == 1 && now - lastInput > std::chrono::seconds(1)) {
            if (SDL_WaitEventTimeout(&event, 16)) {
                if (profiling) ++eventCounts[event.type];
                handleEvent(event);
                lastInput = std::chrono::steady_clock::now();
            } else {
                continue;
            }
        }
        drawFrame();
        if (!screenshot) screenshotRequest(drawn++);   // by the frames drawn: the idle ones left out may be any
        if (screenshot && strip.window && frame + 3 == options.screenshotFrames)
            strip.shot = options.screenshotPath + ".strip.bmp";   // drawn every other frame: in time for the last
        if (screenshot && frame + 1 >= options.screenshotFrames && std::getenv("TWONK_PATHS")) printPaths();
        if (screenshot && frame + 1 >= options.screenshotFrames)
            return saveScreenshot() ? 0 : 1;
        // before the others are drawn: SDL shows a window only while it is the one last drawn to,
        // and drops the frame without a word otherwise
        SDL_RenderPresent(renderer);
        drawSecondScreen();
        drawStrip();
        if (screenshot) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        } else {   // 60 a second at most: where the vsync does not hold the loop (the brain's KMS), it
                   // ran at 140, sending the visualizer every value as often
            static std::chrono::steady_clock::time_point next = std::chrono::steady_clock::now();
            next += std::chrono::microseconds(16667);
            const auto at = std::chrono::steady_clock::now();
            if (next > at) std::this_thread::sleep_until(next);
            else next = at;
        }
    }
    return 0;
}
