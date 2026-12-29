#include "GlDraw.hpp"
#include "App.hpp"
#include "SampleCc.hpp"

#include "CellPanelView.hpp"

#include "NoteRecorder.hpp"
#include "ProOneSession.hpp"

#include "ModEngine.hpp"
#include "NoteSampler.hpp"
#include "Widgets/Glitch.hpp"
#include "Widgets/Touch.hpp"

#include "ChannelMixer.hpp"
#include "DrumPresets.hpp"
#include "StallWatch.hpp"
#include "Effects.hpp"
#include "MidiControl.hpp"
#include "MidiNames.hpp"
#include "Prefs.hpp"
#include "Theme.hpp"
#include "Tb303.hpp"
#include "Tb303Bank.hpp"
#include "TrackParams.hpp"
#include "Widgets/Button.hpp"
#include "Widgets/Choice.hpp"
#include "Widgets/Keyboard.hpp"
#include "LiveKeys.hpp"

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include "imgui_internal.h"
#include "ProgramSpec.hpp"

#include <optional>
#include <algorithm>
#include <memory>
#include <unordered_map>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

using namespace trackparams;

namespace {

/// @brief The media folder for the one @p chosen ("" = @p dataDir, the app's data folder). One
///        that is not there - its drive not mounted - gives @p dataDir too, with @p missing set:
///        nothing is written into an empty mount point on the SD card.
std::string mediaFolder(const std::string& chosen, const std::string& dataDir, bool& missing)
{
    missing = false;
    if (chosen.empty())
        return dataDir;
    if (MediaWatch::usable(chosen))
        return chosen;
    missing = true;
    return dataDir;
}

/// @brief Whether @p dir holds a pack (a folder) at all.
bool holdsPacks(const std::filesystem::path& dir)
{
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec))
            return true;
    return false;
}

/// @brief Millimetres one design pixel should be on a panel: a 34 px button is then about 9 mm,
///        a comfortable finger. The 5" panel cannot afford that (its 800x480 is the whole
///        layout), so its scale stops at what fits; a big monitor gets it, and with it the room.
constexpr float mmPerDesignPixel = 0.265f;

/// @brief The panel's own size, from its EDID: the scale that makes a design pixel
///        @ref mmPerDesignPixel on the monitor whose native mode is @p width x @p height, or 0
///        when no connected monitor has that native mode (a forced mode, a window).
float physicalScale(int width, int height)
{
    std::error_code ec;
    for (std::filesystem::directory_iterator it("/sys/class/drm", ec), end; !ec && it != end; it.increment(ec)) {
        std::ifstream file(it->path() / "edid", std::ios::binary);
        std::vector<unsigned char> e((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (e.size() < 128)
            continue;
        const unsigned char* d = e.data() + 54;   // the first detailed timing: the native mode
        const int w = d[2] | (d[4] & 0xF0) << 4;
        const int h = d[5] | (d[7] & 0xF0) << 4;
        const int mm = d[12] | (d[14] & 0xF0) << 4;
        if (w == width && h == height && mm > 0)
            return static_cast<float>(width) / static_cast<float>(mm) * mmPerDesignPixel;
    }
    return 0.0f;
}

/// @brief The UI scale for a screen of @p width x @p height: the panel's physical scale, but no
///        more than fits the 800x480 layout (a smaller panel keeps its whole layout), and never
///        below 0.75, where text would be too small to read.
float uiScaleFor(int width, int height)
{
    const float fit = std::min(width / Theme::designWidth, height / Theme::designHeight);
    const float physical = physicalScale(width, height);
    if (physical > 0.0f)
        return std::max(0.75f, std::min(fit, physical));
    // No size from the display (no EDID - a monitor forced on without hot-plug): a large one
    // is a desk monitor at about the HD design's density, so the design size rather than the
    // small panel's layout blown up to fill it.
    return width >= 1600 ? std::min(fit, 1.0f) : fit;
}
// MIDI CCs the sample engine listens on for live filter/envelope control (must match the _oncc
// numbers baked into the generated SFZ by samples/tools/build_packs.py and writeTrackSfz()).
constexpr int kCcRelease = samplecc::release, kCcReso = samplecc::reso, kCcAttack = samplecc::attack, kCcCutoff = samplecc::cutoff, kCcDecay = samplecc::decay, kCcSustain = samplecc::sustain;
/// Per-step hit level (amplitude) on sample tracks. writeTrackSfz() maps it with amplitude_oncc76
/// (defaulting to full) - the MIDI velocity is not used for level since it picks the variation.
constexpr int kCcLevel = samplecc::level;

/// The kit every track starts on: its machine, and each track's sound (matching Sequencer's demo pattern).
constexpr const char* defaultMachine = "tr808";
constexpr const char* defaultSounds[] = {"kick", "snare", "clap", "closedhat", "openhat", "lotom", "hitom", "cowbell"};

constexpr auto engineRetryInterval = std::chrono::seconds(2);  ///< Between attempts to open the audio device.
constexpr int engineRetryLimit = 60;                           ///< Quick attempts before slowing down.
constexpr auto engineRetrySlowInterval = std::chrono::seconds(10);  ///< Between attempts after that.
constexpr auto audioStallLimit = std::chrono::milliseconds(1500);   ///< No audio this long: the device is gone.

/// @brief A normalized value in [0, 1] as a MIDI CC value.
int toCc(float normalized) { return samplecc::from(normalized); }

/// @brief A real/normalized parameter as a MIDI CC value in [0, 127].
int toCc(const Parameter& param) { return toCc(param.normalized()); }
}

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
    , transportBar(transport, sequencer, params, sessionDialog, sessionStore, odyssey)
    , positionBar(sequencer)
    , menuBar({&x0xView, &acidView, &polyView, &rack99View, &notesView, &chipView, &looperView, &ctrlrView, &coreModView, &droneView, &mixGroup, &videoView, &settingsView})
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
    if (std::getenv("TWONK_IDCHECK"))   // report ID conflicts on stderr (src/IdCheck.cpp)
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
    session.setStanding([this](const std::string& id) { return rollNotes.links.standing(id); });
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

App::SecondScreen* App::screenOfTouch(SDL_TouchID device)
{
    const auto known = touchScreens.find(device);
    if (known != touchScreens.end())
        return known->second;
    // the small panel's controller is the QDtech MPI5001, the DSI strip's a Goodix; anything else
    // is the main monitor's
    std::string name;
    for (int i = 0; i < SDL_GetNumTouchDevices(); ++i)
        if (SDL_GetTouchDevice(i) == device && SDL_GetTouchName(i))
            name = SDL_GetTouchName(i);
    const bool small = name.find("QDtech") != std::string::npos || name.find("MPI") != std::string::npos;
    const bool goodix = name.find("Goodix") != std::string::npos;
    SecondScreen* const screen = small && second.window ? &second : goodix && strip.window ? &strip : nullptr;
    std::printf("touch: %s -> %s screen\n", name.empty() ? "?" : name.c_str(), screen ? screen->name : "main");
    return touchScreens[device] = screen;
}

bool App::openScreen(SecondScreen& screen, int display, const char* name, screens::Size size)
{
    screen.name = name;
    SDL_Rect bounds{0, 0, size.w, size.h};
    Uint32 flags = SDL_WINDOW_ALLOW_HIGHDPI;
    if (size.w == 0) {
        SDL_GetDisplayBounds(display, &bounds);
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    screen.window = SDL_CreateWindow((std::string("twonk ") + name).c_str(), SDL_WINDOWPOS_CENTERED_DISPLAY(display),
                                     SDL_WINDOWPOS_CENTERED_DISPLAY(display), bounds.w, bounds.h, flags);
    if (!screen.window) {
        std::fprintf(stderr, "%s screen: %s\n", name, SDL_GetError());
        return false;
    }
    // no vsync here: the main screen paces the frames, and waiting for two displays' blanks in
    // turn could halve the rate
    screen.renderer = SDL_CreateRenderer(screen.window, -1, 0);
    if (!screen.renderer) {
        std::fprintf(stderr, "%s screen: %s\n", name, SDL_GetError());
        closeScreen(screen);
        return false;
    }
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(screen.renderer, &w, &h);
    screen.turn = screens::Turn{0, {w, h}};
    if (&screen == &strip) {
        // laid out 1920x480 whichever way it scans; 400 design pixels high, which is the small
        // panel's size of everything on the 8.8" one (a button 4.6 mm on both)
        screen.turn.degrees = h > w ? 90 : 0;   // or the other way up: applyPrefs
        screen.scale = static_cast<float>(std::min(w, h)) / 400.0f;
    } else {
        screen.scale = uiScaleFor(w, h);
    }

    screen.context = ImGui::CreateContext();
    ImGui::SetCurrentContext(screen.context);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigInputTrickleEventQueue = true;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    Theme::apply(screen.scale);
    char* basePath = SDL_GetBasePath();
    const std::filesystem::path dir = std::filesystem::path(basePath ? basePath : "./") / "fonts";
    SDL_free(basePath);
    if (!io.Fonts->AddFontFromFileTTF((dir / defaultFont).string().c_str(), Theme::baseFontSize * screen.scale))
        io.Fonts->AddFontDefault();
    screen.mono = io.Fonts->AddFontFromFileTTF((dir / "Cousine-Regular.ttf").string().c_str(), Theme::baseFontSize * screen.scale);
    ImGui_ImplSDL2_InitForSDLRenderer(screen.window, screen.renderer);
    ImGui_ImplSDLRenderer2_Init(screen.renderer);
    ImGui::SetCurrentContext(mainContext);
    Theme::setScale(mainScale);
    std::printf("%s screen: display %d, %dx%d, scale %.2f, turned %d\n", name, display, w, h, static_cast<double>(screen.scale),
                screen.turn.degrees);
    return true;
}

void App::closeScreen(SecondScreen& screen)
{
    if (screen.context) {
        ImGui::SetCurrentContext(screen.context);
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext(screen.context);
        ImGui::SetCurrentContext(mainContext);
    }
    if (screen.renderer) gldraw::forget(screen.renderer), SDL_DestroyRenderer(screen.renderer);
    if (screen.window)
        SDL_DestroyWindow(screen.window);
    screen = SecondScreen{};
}

ImVec2 App::beginScreen(SecondScreen& screen)
{
    ImGui::SetCurrentContext(screen.context);
    Theme::apply(screen.scale);   // its own style, every frame: follows the theme when it changes
    std::swap(Theme::mono, screen.mono);
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    if (screen.turn.degrees != 0) {   // laid out upright; the backend only knows the panel
        const screens::Size up = screen.turn.upright();
        ImGui::GetIO().DisplaySize = ImVec2(static_cast<float>(up.w), static_cast<float>(up.h));
        ImGui::GetIO().DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    }
    ImGui::NewFrame();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin(screen.name, nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    return size;
}

void App::endScreen(SecondScreen& screen)
{
    widgets::drawChoicePicker(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize);   // its lists open over it, not on the main screen
    ImGui::End();
    ImGui::Render();
    widgets::touch::endFrame(screen.context);
    ImDrawData* data = ImGui::GetDrawData();
    if (screen.turn.degrees != 0) {
        // the triangles are turned rather than the finished picture: no second pass over it for
        // the GPU, and the text stays sharp (a quarter turn puts pixels on pixels)
        const auto turned = [&](float x, float y) {
            const screens::Point p = screen.turn.toPanel({x, y});
            return ImVec2(p.x, p.y);
        };
        for (ImDrawList* list : data->CmdLists) {
            for (ImDrawVert& v : list->VtxBuffer) v.pos = turned(v.pos.x, v.pos.y);
            for (ImDrawCmd& c : list->CmdBuffer) {
                const ImVec2 a = turned(c.ClipRect.x, c.ClipRect.y), b = turned(c.ClipRect.z, c.ClipRect.w);
                c.ClipRect = ImVec4(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y));
            }
        }
        data->DisplaySize = ImVec2(static_cast<float>(screen.turn.panel.w), static_cast<float>(screen.turn.panel.h));
    }
    SDL_RenderSetScale(screen.renderer, data->FramebufferScale.x, data->FramebufferScale.y);
    const ImVec4 clear = ImGui::ColorConvertU32ToFloat4(Theme::background());
    SDL_SetRenderDrawColor(screen.renderer, static_cast<Uint8>(clear.x * 255.0f), static_cast<Uint8>(clear.y * 255.0f),
                           static_cast<Uint8>(clear.z * 255.0f), 255);
    SDL_RenderClear(screen.renderer);
    gldraw::render(data, screen.renderer);
    if (!screen.shot.empty()) {
        saveScreenshotTo(screen.shot, screen.renderer);
        screen.shot.clear();
    }
    SDL_RenderPresent(screen.renderer);
    std::swap(Theme::mono, screen.mono);
    ImGui::SetCurrentContext(mainContext);
    Theme::setScale(mainScale);
}

float App::drawScreenTabs(SecondScreen& screen, const std::vector<const char*>& names)
{
    const float pad = Theme::px(6.0f), tabW = Theme::px(110.0f);
    float x = pad;
    for (int p = 0; p < static_cast<int>(names.size()); ++p) {
        ImGui::SetCursorScreenPos(ImVec2(x, pad));
        ImGui::PushID(p);
        if (widgets::button("page", names[static_cast<std::size_t>(p)], ImVec2(tabW, Theme::px(30.0f)), screen.page == p)) screen.page = p;
        ImGui::PopID();
        x += tabW + Theme::px(4.0f);
    }
    return x;
}

void App::drawSecondScreen()
{
    // every other frame: 30 a second is plenty for the routes, and the Pi has two screens to fill
    if (!second.window || ++second.frame % 2 != 0)
        return;
    const ImVec2 size = beginScreen(second);
    // its pages: the MOD routes (next to the joystick, faders and NeoSlider they mostly route)
    // and the X/Y pad, which is a source for them
    const float pad = Theme::px(6.0f);
    drawScreenTabs(second, {"ROUTES", "XY PAD"});
    const ImVec2 body(pad, pad + Theme::px(34.0f));
    const ImVec2 bodySize(size.x - 2.0f * pad, size.y - body.y - pad);
    if (second.page == 1)
        xyPadView.draw(ImVec2(body.x + Theme::px(6.0f), body.y + Theme::px(6.0f)), ImVec2(bodySize.x - Theme::px(12.0f), bodySize.y - Theme::px(12.0f)));
    else
        modView.draw(body, bodySize);
    endScreen(second);
}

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

void App::drawStrip()
{
    // every other frame, the ones the small panel leaves out
    if (!strip.window || ++strip.frame % 2 != 1)
        return;
    const ImVec2 size = beginScreen(strip);
    const float pad = Theme::px(6.0f), gap = Theme::px(4.0f), tabH = Theme::px(30.0f);
    const int page = strip.page;
    // the MIXER, the XY PAD and the GAME are in the glitch look, the tabs over them too
    std::optional<Theme::PaletteScope> glitchLook;
    if (page == 0 || page == 3) {
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), size, widgets::glitch::plate);
        glitchLook.emplace(widgets::glitch::inkColour(), widgets::glitch::plateColour());
    }
    drawScreenTabs(strip, {"MIXER", "DRUMS", "ROUTES", "XY PAD"});
    if (strip.page != page) prefs.set(Prefs::stripPage, std::to_string(strip.page));
    // at the right end: the panel's light, and the picture the other way up (the touch goes with it)
    float x = size.x - pad - Theme::px(80.0f);
    bool flip = false;
    ImGui::SetCursorScreenPos(ImVec2(x, pad));
    if (widgets::button("flip", "FLIP", ImVec2(Theme::px(80.0f), tabH), false)) flip = true;
    if (stripLight.present()) {
        x -= Theme::px(110.0f) + gap;
        ImGui::SetCursorScreenPos(ImVec2(x, pad));
        const std::string label = "LIGHT " + std::to_string(stripLightShown) + "%";
        if (widgets::button("light", label.c_str(), ImVec2(Theme::px(110.0f), tabH), false)) {
            stripLightShown = stripLightShown <= 10 ? 100 : stripLightShown <= 25 ? 10 : stripLightShown <= 50 ? 25 : 50;
            stripLight.set(stripLightShown);
            prefs.set(Prefs::stripLight, std::to_string(stripLightShown));
        }
    }
    const ImVec2 body(pad, pad + tabH + gap);
    const ImVec2 bodySize(size.x - 2.0f * pad, size.y - body.y - pad);
    switch (strip.page) {
    case 1: stripDrums.draw(body, bodySize); break;
    case 2: stripRoutes.draw(body, bodySize); break;
    case 3: stripPad.draw(body, bodySize); break;
    default: stripMixer.draw(body, bodySize); break;
    }
    endScreen(strip);
    if (flip) {
        strip.turn.degrees = (strip.turn.degrees + 180) % 360;
        prefs.set(Prefs::stripTurn, strip.turn.degrees >= 180 ? "270" : "90");
    }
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
    case SDL_KEYDOWN:
        if (event.key.keysym.sym == SDLK_ESCAPE)
            quit = true;
        else if (event.key.keysym.sym == SDLK_SPACE)
            transport.togglePlay();
        break;
    default:
        break;
    }
}

void App::drawFrame()
{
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
    triggerSteps();
    playSources();
    pumpArps();
    if (wasPlaying && !transport.isPlaying())
        rollNotes.stopped(), midiHub.allNotesOff();   // nothing hangs on the hardware after STOP
    wasPlaying = transport.isPlaying();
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

double App::secondsUntilHeard(double frame) const
{
    if (!engine.isRunning())
        return 0.0;
    const double s = std::chrono::duration<double>(engine.heardAt(frame) - std::chrono::steady_clock::now()).count();
    return std::max(0.0, s);
}

std::chrono::steady_clock::time_point App::heardAt(double frame) const
{
    if (engine.isRunning())
        return engine.heardAt(frame);
    const TransportLine::Snapshot line = transport.snapshot();
    return std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                                  std::chrono::duration<double>((frame - static_cast<double>(transport.now())) / line.rate));
}

void App::triggerSteps()
{
    // Control-thread producer, a window ahead of the audio: every step whose tick falls in the
    // next stretch of the sample clock is queued with the frame it falls on, and the engine plays
    // it on that very sample. The UI's frame rate (half of it when idle) no longer moves a note;
    // it only has to come round before the window runs out.
    const std::uint64_t rendered = engine.framesRendered();
    // steps that missed their frame (the UI held up longer than the window): said in the log
    {
        const auto t = std::chrono::steady_clock::now();
        if (t >= nextLateReport) {
            nextLateReport = t + std::chrono::seconds(10);
            std::uint32_t frames = 0;
            if (const std::uint32_t late = engine.takeLateEvents(frames))
                std::printf("timing: %u events reached the audio after their frame (up to %.1f ms late)\n", late,
                            static_cast<double>(frames) * 1000.0 / std::max(1u, engine.sampleRate()));
        }
    }
    // the hits now being heard: their envelopes, for the screens and the visualizer
    if (!pendingHits.empty()) {
        std::size_t kept = 0;
        for (const PendingHit& h : pendingHits) {
            if (h.frame <= rendered) {
                if (h.track >= 0 && static_cast<std::size_t>(h.track) < trackEnv.size())
                    trackEnv[static_cast<std::size_t>(h.track)] = h.level;
                hitEnv = std::max(hitEnv, h.level);
            } else {
                pendingHits[kept++] = h;
            }
        }
        pendingHits.resize(kept);
    }
    if (!engine.isRunning())
        return;

    const TransportLine::Snapshot line = transport.snapshot();
    if (!line.running) {
        scheduling = false;
        return;
    }
    const std::int64_t now = static_cast<std::int64_t>(rendered);
    if (!scheduling) {   // a start (from tick 0) or a resume (from the tick it paused on)
        nextTick = static_cast<std::int64_t>(std::ceil(std::max(line.anchorTick, line.tickAt(now))));
        schedulingStart = nextTick;   // the steps within half a step of it are caught up there
        scheduling = true;
    }
    const std::int64_t horizon = now + static_cast<std::int64_t>(lookaheadSeconds * line.rate);
    const std::int64_t last = static_cast<std::int64_t>(std::floor(line.tickAt(horizon)));
    // after a stall longer than the window, the steps long gone are dropped, not played in a heap
    const std::int64_t oldest = static_cast<std::int64_t>(std::ceil(line.tickAt(now - static_cast<std::int64_t>(0.05 * line.rate))));
    nextTick = std::max(nextTick, oldest);

    std::vector<Track>& tracks = sequencer.tracks();
    if (trackEnv.size() != tracks.size())
        trackEnv.assign(tracks.size(), 0.0f);
    const double ticksPerFrame = line.ticksPerFrame();
    for (; nextTick <= last; ++nextTick) {
        const std::int64_t tick = nextTick;
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            const int ticksPerStep = Track::divisions[static_cast<std::size_t>(tracks[i].division())].ticksPerStep;
            // a step is looked at half a step before its own tick, so a nudge can put it early:
            // the step whose tick is half a step on - and, at the start, those already that close
            const std::int64_t half = ticksPerStep / 2;
            std::int64_t boundaries[8];
            int boundaryCount = 0;
            if ((tick + half) % ticksPerStep == 0) boundaries[boundaryCount++] = tick + half;
            if (tick == schedulingStart)
                for (std::int64_t b = tick; b < tick + half && boundaryCount < 8; ++b)
                    if (b % ticksPerStep == 0) boundaries[boundaryCount++] = b;
            for (int bi = 0; bi < boundaryCount; ++bi) {
            const std::int64_t boundary = boundaries[bi];
            const int step = static_cast<int>((boundary / ticksPerStep) % std::max(1, tracks[i].length()));
            const bool locked = std::any_of(tracks[i].locks().begin(), tracks[i].locks().end(),
                                            [&](const plock::Lane& l) { return l.step[static_cast<std::size_t>(step)].on; });
            if ((!tracks[i].step(step) && !locked) || tracks[i].isMuted() || !sequencer.isActive(static_cast<int>(i)))
                continue;

            const int track = static_cast<int>(i);
            const Track::Step data = tracks[i].playing(step, boundary);   // with its GROOVE
            // where a step sounds: its nudge, and SWING on every second step
            const auto placeOf = [&](const Track::Step& s, int which, std::int64_t tickOfIt) {
                float offset = s.nudge;
                if (which % 2 == 1) offset += static_cast<float>(tracks[i].swing() - 50) / 50.0f;
                const float limit = static_cast<float>(half) / static_cast<float>(std::max(1, ticksPerStep));
                offset = std::clamp(offset, -limit, 0.5f);
                return line.frameAt(static_cast<double>(tickOfIt) + static_cast<double>(offset) * ticksPerStep);
            };
            const auto whole = [](double f) { return f <= 0.0 ? std::uint64_t{0} : static_cast<std::uint64_t>(std::llround(f)); };
            const double at = placeOf(data, step, boundary);
            const std::uint64_t frame = whole(at);
            // through an effect on the desk it comes back late: played as much ahead, it is heard in time
            const bool ofMachine = Sequencer::kindOf(track) == Sequencer::Kind::machine;
            if (ofMachine && !machineTrackHeard(track)) continue;
            const std::uint64_t ahead = externals.earlyFrames(ofMachine ? machineStrip(track) : track);
            const std::uint64_t played = frame > ahead ? frame - ahead : 0;
            if (locked) {   // the parameter locks, before the hit: until the next step's place
                const std::int64_t after = boundary + ticksPerStep;
                const int next = static_cast<int>((after / ticksPerStep) % std::max(1, tracks[i].length()));
                const std::uint64_t end = whole(placeOf(tracks[i].playing(next, after), next, after));
                paramLocks.play(tracks[i], track, step, played, end > ahead ? end - ahead : 0);
            }
            if (!tracks[i].step(step)) continue;
            // a ratcheted step splits its length into equal sub-hits, each on its own sample
            const double stepSeconds = static_cast<double>(ticksPerStep) / Clock::ppqn * 60.0 / std::max(1.0, line.bpm);
            const double stepFrames = static_cast<double>(ticksPerStep) / ticksPerFrame;
            const int hits = std::clamp(data.ratchet, 1, Track::maxRatchet);

            float level = data.level;
            triggerMidi(track, data, stepSeconds, hits, secondsUntilHeard(at));   // its MIDI OUT, when it has one
            if (ofMachine) {
                pendingHits.push_back({frame, track, triggerMachine(track, data, stepFrames, hits, played, step)});
                continue;
            }
            if (Sequencer::kindOf(track) == Sequencer::Kind::midi) {
                pendingHits.push_back({frame, track, level});
                continue;
            }
            if (data.inputMod != 0)
                engine.inputMod(track, data.inputMod, data.inputModDepth, stepSeconds, played);
            if (Sequencer::kindOf(track) == Sequencer::Kind::sampler) {
                level = triggerSample(track, data, stepFrames, hits, played, step);
                if (level < 0.0f)
                    continue;
            } else {
                triggerDrum(track, data, stepSeconds, stepFrames, hits, played);
            }
            pendingHits.push_back({frame, track, level});
            }
        }
        if (tick % (Clock::ppqn / 4) == 0)   // a 16th: the 303s' MIDI OUT, from their patterns
            schedule303Midi(tick / (Clock::ppqn / 4), line);
    }
}

void App::playSources()
{
    // the 1601s, the Schaltwerks, the HIVEs and the Dark Times: their cells play the same stretch
    // of the transport the steps above were queued for, and say what sounds on which frame
    SeqWindow w;
    w.line = transport.snapshot();
    w.atOnce = !engine.isRunning();
    w.now = w.atOnce ? transport.now() : static_cast<std::int64_t>(engine.framesRendered());
    w.horizon = w.atOnce ? w.now : w.now + static_cast<std::int64_t>(lookaheadSeconds * w.line.rate);
    noteSources.play(w);
}

void App::schedule303Midi(std::int64_t n, const TransportLine::Snapshot& line)
{
    // What the voice's own sequencer plays on 16th n, worked out from the same pattern the same
    // way (step n % LENGTH, SHUFFLE on the odd ones), so its MIDI leaves with its sound instead
    // of a UI frame after it.
    for (int v = 0; v < Engine::tb303Count; ++v) {
        const std::string p = "tb303." + std::to_string(v + 1);
        const Parameter* dest = params.find(p + ".midi.dest");
        const Parameter* power = params.find(p + ".power");
        if (!dest || dest->intValue() == MidiHub::off || (power && !power->boolValue()))
            continue;
        const Parameter* channel = params.find(p + ".midi.channel");
        const auto knob = [&](int which) {
            const Parameter* q = params.find(p + "." + Tb303::key(which));
            return q ? Tb303::toUnits(which, q->value()) : Tb303::toUnits(which, Tb303::defaultPosition(which));
        };
        const int length = std::clamp(static_cast<int>(knob(Tb303::length)), 1, Tb303::steps);
        const double swing = knob(Tb303::shuffle);
        const int transpose = static_cast<int>(knob(Tb303::transpose));
        const int s = static_cast<int>(n % length), after = (s + 1) % length;
        const auto field = [&](int stepIndex, const char* name) {
            const Parameter* q = params.find(p + ".step." + std::to_string(stepIndex + 1) + "." + name);
            return q ? q->intValue() : 0;
        };
        if (!field(s, "gate") || field(s, "tie"))
            continue;   // a rest, or the note before held on through it
        const bool slides = field(s, "slide") && field(after, "gate");
        const double stepSeconds = 60.0 / std::max(20.0, line.bpm) / 4.0 * (n % 2 == 0 ? 1.0 + swing : 1.0 - swing);
        const double at = line.frameAt(6.0 * (static_cast<double>(n) + (n % 2 != 0 ? swing : 0.0)));
        const int note = std::clamp(48 + field(s, "key") + 12 * field(s, "oct") + transpose, 0, 127);
        midiHub.note(dest->intValue(), channel ? channel->intValue() : 1, note, field(s, "accent") ? 127 : 96, secondsUntilHeard(at),
                     stepSeconds * (slides ? 1.05 : 0.5));
    }
}

int App::machineStrip(int track) const
{
    const int slot = Sequencer::slotOf(track);
    const drm::Sound* sound = drm::soundOf(slot);
    return sound ? ChannelMixer::machineTrack(drm::machineOfTrack(slot), sound->out) : 0;
}

bool App::machineTrackHeard(int track)
{
    // its sounds share strips, so a solo among them is one of steps
    if (params.at(trackParamIndex(track, pSolo)).boolValue()) return true;
    const int machine = drm::machineOfTrack(Sequencer::slotOf(track));
    for (int t : sequencer.lane(Sequencer::Kind::machine))
        if (drm::machineOfTrack(Sequencer::slotOf(t)) == machine && params.at(trackParamIndex(t, pSolo)).boolValue()) return false;
    return true;
}

float App::triggerMachine(int track, const Track::Step& data, double stepFrames, int hits, std::uint64_t frame, int step)
{
    const int slot = Sequencer::slotOf(track);
    const drm::Sound* sound = drm::soundOf(slot);
    if (!sound) return 0.0f;
    const Parameter& hard = params.at(trackParamIndex(track, pMachineVelocity));
    const Track& steps = sequencer.tracks()[static_cast<std::size_t>(track)];
    float level = 0.0f;
    for (int h = 0; h < hits; ++h) {
        const float hit = ParamLocks::at(steps, step, hard, static_cast<double>(h) / hits).value_or(hard.value()) / 127.0f * data.level;
        level = std::max(level, hit);
        cellRack.machineNote(drm::machineOfTrack(slot), sound->note, std::clamp(static_cast<int>(std::lround(hit * 127.0f)), 1, 127),
                             frame + static_cast<std::uint64_t>(std::llround(stepFrames * h / hits)),
                             {static_cast<float>(data.pitch), data.decay, data.cutoff, data.reso});
    }
    return level;
}

float App::triggerSample(int track, const Track::Step& data, double stepFrames, int hits, std::uint64_t frame, int step)
{
    auto offset = [&](float base, float delta) { return std::clamp(base + delta, 0.0f, 1.0f); };

    // The track's sound; the track velocity picks the variation (via the SFZ velocity layers),
    // default 127 = the top variation.
    const int machine = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
    const int soundIdx = machine < 0
        ? -1 : packs.clampSound(machine, params.at(trackParamIndex(track, pSound)).intValue());
    if (soundIdx < 0)
        return -1.0f;
    const Track& steps = sequencer.tracks()[static_cast<std::size_t>(track)];
    const Parameter& hard = params.at(trackParamIndex(track, pVelocity));
    const Parameter& which = params.at(trackParamIndex(track, pSound));
    const int slot = Sequencer::slotOf(track);
    // The step's tone goes out as the track's controllers before the hit (they are per track in
    // the SFZ synth, so every hit restates them and an untouched step plays the plain track
    // sound): level, cutoff, resonance, decay and pitch bend.
    // all on the step's own frame, so a step queued ahead does not retune the one still ringing
    engine.sampleCc(slot, kCcLevel, toCc(data.level), frame);
    engine.sampleCc(slot, kCcCutoff, toCc(offset(params.at(trackParamIndex(track, pCutoff)).normalized(), data.cutoff)), frame);
    engine.sampleCc(slot, kCcReso, toCc(offset(params.at(trackParamIndex(track, pReso)).normalized(), data.reso)), frame);
    engine.sampleCc(slot, kCcDecay, toCc(offset(params.at(trackParamIndex(track, pEnvD)).normalized(), data.decay)), frame);
    engine.samplePitchBend(slot, 8192 + static_cast<int>(std::lround(data.pitch / 12.0f * 8191.0f)), frame);
    int loudest = 0;
    for (int h = 0; h < hits; ++h) {   // the locks of what a hit takes with it: looked up for each
        const double phase = static_cast<double>(h) / hits;
        const auto sound = ParamLocks::at(steps, step, which, phase);
        const int note = packs.machines()[static_cast<std::size_t>(machine)]
                             .sounds[static_cast<std::size_t>(sound ? packs.clampSound(machine, static_cast<int>(*sound)) : soundIdx)].note;
        const int velocity = static_cast<int>(ParamLocks::at(steps, step, hard, phase).value_or(hard.value()));
        loudest = std::max(loudest, velocity);
        engine.sampleNoteOnAt(slot, note, velocity, frame + static_cast<std::uint64_t>(std::llround(stepFrames * h / hits)));
    }
    return static_cast<float>(loudest) / 127.0f * data.level;
}

void App::triggerMidi(int track, const Track::Step& data, double stepSeconds, int hits, double delay)
{
    auto P = [&](int which) -> const Parameter& { return params.at(trackParamIndex(track, which)); };
    const int destination = P(pMidiDest).intValue();
    if (destination == MidiHub::off)
        return;
    const int channel = P(pMidiChannel).intValue();
    const bool midiTrack = Sequencer::kindOf(track) == Sequencer::Kind::midi;
    const std::size_t t = static_cast<std::size_t>(track);
    if (midiCutoff.size() != sequencer.tracks().size()) {
        midiCutoff.assign(sequencer.tracks().size(), -1);
        midiReso.assign(sequencer.tracks().size(), -1);
    }
    // A MIDI track's CUT and RESO offsets go out as the usual brightness and resonance
    // controllers, around their middle; a step without them puts back the middle, but only if
    // an earlier step moved it, so a synth's own knob is left alone otherwise.
    if (midiTrack) {
        auto tone = [&](int number, float offset, std::vector<int>& last) {
            const int value = std::clamp(64 + static_cast<int>(std::lround(offset * 63.0f)), 0, 127);
            if (offset != 0.0f || (last[t] >= 0 && last[t] != value)) {
                if (value != last[t])
                    midiHub.controller(destination, channel, number, value, delay);
                last[t] = value;
            }
        };
        tone(74, data.cutoff, midiCutoff);
        tone(71, data.reso, midiReso);
    }
    // the step's level scales the velocity: a MIDI track's own, a sampler track's, else 100
    const int base = midiTrack ? P(pMidiVelocity).intValue()
                     : Sequencer::kindOf(track) == Sequencer::Kind::sampler ? params.at(trackParamIndex(track, pVelocity)).intValue()
                     : Sequencer::kindOf(track) == Sequencer::Kind::machine ? params.at(trackParamIndex(track, pMachineVelocity)).intValue() : 100;
    const int velocity = std::clamp(static_cast<int>(std::lround(static_cast<float>(base) * data.level)), 1, 127);
    const int key = P(pMidiNote).intValue() + data.pitch;
    // the gate is a share of the (sub-)step; the step's DECAY lengthens or shortens it
    const float gate = std::clamp((midiTrack ? P(pMidiGate).value() : 0.5f) * (1.0f + data.decay), 0.05f, 1.0f);
    const double sub = stepSeconds / hits;
    for (int h = 0; h < hits; ++h)
        midiHub.note(destination, channel, key, velocity, delay + sub * h, sub * gate);
}

void App::playHit(const Seq1601::NoteSink::Hit& h)
{
    int index = 0;
    const std::uint64_t frame = std::max<std::uint64_t>(1, h.frame);
    Track::Step data;
    data.on = true;
    data.level = static_cast<float>(h.velocity) / 127.0f;
    switch (HiveView::targetKind(h.target, index)) {
    case HiveView::sampler: {   // the sampler track's sound, the velocity as the hit's level
        const int track = Sequencer::trackOf(Sequencer::Kind::sampler, index);
        const float level = triggerSample(track, data, h.stepFrames, 1, frame);
        if (level >= 0.0f) pendingHits.push_back({frame, track, level});
        break;
    }
    case HiveView::drum: {
        const int track = Sequencer::trackOf(Sequencer::Kind::drumSynth, index);
        triggerDrum(track, data, h.stepSeconds, h.stepFrames, 1, frame);
        pendingHits.push_back({frame, track, data.level});
        break;
    }
    case HiveView::synth:   // a note on that engine, GATE of the step long
        seqNotes.noteOnAt(index, h.note, h.velocity, frame);
        seqNotes.noteOffAt(index, h.note, frame + static_cast<std::uint64_t>(std::llround(std::max(1.0, h.stepFrames * static_cast<double>(h.gate)))));
        break;
    default: break;
    }
}

void App::tb303Outputs()
{
    for (int v = 0; v < Engine::tb303Count && v < ModSources::tb303Voices; ++v) {
        const Tb303::Status st = engine.tb303Status(v);
        modSources.setTb303(v, st.note, st.gate, st.accent, st.slide);
        // a new step: out to the voice's MIDI OUT, if it has one; a tie or a slide holds on into
        // the next step, as the voice itself plays it
        // (its MIDI OUT goes from schedule303Midi, ahead, with the sound)
    }
}

void App::triggerDrum(int track, const Track::Step& data, double stepSeconds, double stepFrames, int hits, std::uint64_t frame)
{
    DrumSynth::Hit hit;
    hit.level = data.level;
    hit.pitch = static_cast<float>(data.pitch);
    hit.cutoff = data.cutoff;
    hit.reso = data.reso;
    hit.decay = data.decay;
    for (int h = 0; h < hits; ++h)
        engine.drumHitAt(Sequencer::slotOf(track), hit, stepSeconds / hits, frame + static_cast<std::uint64_t>(std::llround(stepFrames * h / hits)));
}

void App::decayEnvelopes()
{
    // Decay the trigger envelopes once per frame so the stateless shader gets a smooth,
    // self-resetting value without needing feedback buffers of its own. ~0.90/frame at the
    // UI frame rate falls to a few percent in ~0.3 s - a snappy, musical attack-release.
    constexpr float decay = 0.90f;
    hitEnv *= decay;
    for (float& e : trackEnv)
        e *= decay;
}

void App::sendOsc()
{
    if (!osc.active())
        return;

    osc.sendFloat("/u_hit", hitEnv);                 // any-track trigger (global flash)
    // the visualizer has eight lanes; every track whose number ends in the same place shares one
    for (int lane = 0; lane < Sequencer::groupSize; ++lane) {
        float env = 0.0f;
        for (std::size_t t = static_cast<std::size_t>(lane); t < trackEnv.size(); t += Sequencer::groupSize)
            env = std::max(env, trackEnv[t]);
        osc.sendFloat("/u_trk" + std::to_string(lane), env);
    }
    osc.sendFloat("/u_bpm", static_cast<float>(transport.tempo()));
    osc.sendFloat("/u_play", transport.isPlaying() ? 1.0f : 0.0f);
}

void App::partialsVideo()
{
    Additive& a = engine.partials();
    const Parameter* on = params.find("partials.1.on");
    const Parameter* fb = params.find("partials.1.feedback");
    const bool sounding = on && on->boolValue();
    const double now = ImGui::GetTime();
    constexpr int n = Additive::videoPartials;

    // to the C2: the first 32 partials' levels, as uniform float u_part[32], -60..0 dB as 0..1
    // like the SPECTRUM - each when it moves, all of them twice a second (a C2 that restarted
    // gets them again)
    if (osc.active()) {
        const bool all = now - partialsSentAt > 0.5;
        for (int k = 0; k < n; ++k) {
            const float lv = sounding ? a.partialShown(k) : 0.0f;
            const float v = lv > 0.001f ? std::clamp(1.0f + 20.0f * std::log10(lv) / 60.0f, 0.0f, 1.0f) : 0.0f;
            float& last = partialsSent[static_cast<std::size_t>(k)];
            if (all || std::fabs(v - last) > 0.004f) {
                osc.sendFloat("/u_part[" + std::to_string(k) + "]", v);
                last = v;
            }
        }
        const float f0 = a.fundamentalShown();   // the colours: a partial's pitch class
        if (f0 > 0.0f && (all || std::fabs(f0 - partialsF0Sent) > 0.5f)) {
            osc.sendFloat("/u_f0", f0);
            partialsF0Sent = f0;
        }
        if (all) partialsSentAt = now;
    }

    // the levels from outside: the thermal camera's picture, or
    const Parameter* source = params.find("partials.1.source");
    const bool thermalSource = source && source->intValue() == 1;
    if (sounding && fb && fb->value() > 0.001f && thermalSource) {
        partialsWantVideo = false;
        partialsThermal();
        return;
    }
    // back from the grabber: each partial's spot on the picture, brightest one 1
    partialsWantVideo = sounding && fb && fb->value() > 0.001f;
    if (!partialsWantVideo) {
        if (partialsOutside) {
            for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, 1.0f);
            partialsOutside = false;
        }
        return;
    }
    if (!grabber.running()) grabber.start();
    const VideoCapture::Status st = grabber.status();
    if (!st.open || st.width <= 0 || st.height <= 0) return;
    const float aspect = video.pictureAspect();   // the C2's picture, however the grabber squeezes it
    std::vector<float> xy(static_cast<std::size_t>(2 * n));
    for (int k = 0; k < n; ++k)
        Additive::videoSpot(k + 1, aspect, 0.0f, xy[static_cast<std::size_t>(2 * k)], xy[static_cast<std::size_t>(2 * k + 1)]);
    grabber.setProbes(xy);
    if (!grabber.probes(partialsProbe, partialsSeen) || partialsProbe.size() != static_cast<std::size_t>(n)) return;
    const float most = *std::max_element(partialsProbe.begin(), partialsProbe.end());
    // the floor: black and the faint spiral (which runs through every spot) read up to ~0.04
    constexpr float black = 0.05f;
    if (most < 0.12f) {   // no dot anywhere (silent, black, no signal): the partials as they are
        if (partialsOutside) for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, 1.0f);
        partialsOutside = false;
        return;
    }
    for (int k = 0; k < n; ++k) {
        float& v = partialsProbe[static_cast<std::size_t>(k)];
        v = std::clamp((v - black) / (most - black), 0.0f, 1.0f);
        a.setExternal(k, v);
    }
    if (!partialsOutside) partialsOnSince = now, partialsLogged = false;
    if (!partialsLogged && now - partialsOnSince > 2.0) {   // for the log: what the picture gives back, once a loop
        partialsLogged = true;
        std::string line;
        for (int k = 0; k < n; ++k) line += " " + std::to_string(static_cast<int>(100.0f * partialsProbe[static_cast<std::size_t>(k)]));
        std::printf("partials: video feedback on, brightest %.2f, partials 1-32 at%s %%\n", static_cast<double>(most), line.c_str());
    }
    partialsOutside = true;   // the partials past the 32nd stay as they are (1)
}

void App::partialsThermal()
{
    Additive& a = engine.partials();
    ThermalPartials::Picture p;
    std::uint64_t seen = thermalSeen;
    const double now = ImGui::GetTime();
    if (!qwiic.picture(p, seen)) {   // no camera: the partials as they are
        if (partialsOutside) for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, 1.0f);
        partialsOutside = false;
        thermalPartials.reset();
        return;
    }
    if (seen != thermalSeen) {
        thermalPartials.picture(p, std::clamp(static_cast<float>(now - thermalAt), 0.0f, 1.0f));
        thermalSeen = seen;
        thermalAt = now;
    }
    thermalPartials.step(std::min(0.1f, ImGui::GetIO().DeltaTime));
    for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, thermalPartials.level(k));   // past the 64th: silent
    partialsOutside = true;
}

void App::registerParameters()
{
    params.add("transport.tempo", "Tempo", ParamKind::integer, 40, 300, 1, transport.tempo(),
               ParamRole::tempo, -1);
    const int tracks = static_cast<int>(sequencer.tracks().size());
    const float maxMachine = packs.empty() ? 0.0f : static_cast<float>(packs.machines().size() - 1);
    const int startMachine = std::max(0, packs.findMachine(defaultMachine));
    constexpr int defaultSoundCount = static_cast<int>(sizeof defaultSounds / sizeof defaultSounds[0]);
    for (int i = 0; i < tracks; ++i) {
        const std::string p = "track." + std::to_string(i);
        // Order must match the layout in TrackParams.hpp.
        const Track& track = sequencer.tracks()[static_cast<std::size_t>(i)];
        params.add(p + ".length", "Length", ParamKind::integer, 1, Track::maxSteps, 1,
                   static_cast<float>(track.length()), ParamRole::trackLength, i);
        params.add(p + ".division", "Division", ParamKind::integer, 0,
                   static_cast<float>(Track::divisions.size() - 1), 1, static_cast<float>(track.division()),
                   ParamRole::trackDivision, i);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, track.isMuted() ? 1.0f : 0.0f,
                   ParamRole::trackMute, i);
        params.add(p + ".output", "Out", ParamKind::integer, 1, 8, 1, static_cast<float>(track.output()),
                   ParamRole::trackOutput, i);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::trackLevel, i);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::trackPan, i);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::trackSolo, i);
        // MIDI OUT: where the steps also go as notes. Off on the audio tracks until chosen; a
        // MIDI track starts on EXT A. A drum synth track's note starts on its voice's GM-ish key.
        {
            const Sequencer::Kind kind = Sequencer::kindOf(i);
            std::vector<std::string> destinations;
            for (int d = 0; d < MidiHub::allDestinations; ++d)
                destinations.emplace_back(MidiHub::destinationName(d));
            params.add(p + ".midi.dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1,
                       kind == Sequencer::Kind::midi ? static_cast<float>(MidiHub::extA) : 0.0f, ParamRole::none, i, destinations);
            params.add(p + ".midi.channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, i);
            const drm::Sound* const ofMachine = kind == Sequencer::Kind::machine ? drm::soundOf(Sequencer::slotOf(i)) : nullptr;
            const float key = ofMachine ? static_cast<float>(ofMachine->note) : kind == Sequencer::Kind::midi ? 60.0f : static_cast<float>(36 + Sequencer::slotOf(i) % 16);
            params.add(p + ".midi.note", "MIDI Note", ParamKind::integer, 0, 127, 1, key, ParamRole::none, i);
            if (kind == Sequencer::Kind::machine) {
                params.add(p + ".velocity", "Velocity", ParamKind::integer, 1, 127, 1, 100, ParamRole::none, i);
                continue;
            }
            if (kind == Sequencer::Kind::midi) {
                params.add(p + ".midi.velocity", "Velocity", ParamKind::integer, 1, 127, 1, 100, ParamRole::none, i);
                params.add(p + ".midi.gate", "Gate", ParamKind::real, 0.05f, 1.0f, 0.05f, 0.5f, ParamRole::none, i);
                continue;
            }
        }

        if (Sequencer::kindOf(i) == Sequencer::Kind::drumSynth) {
            const int voice = Sequencer::slotOf(i);
            const int presetIndex = DrumPresets::defaultFor(voice);
            params.add(p + ".synth.preset", "Preset", ParamKind::integer, 0, static_cast<float>(DrumPresets::count() - 1), 1,
                       static_cast<float>(presetIndex), ParamRole::drumPreset, i);
            const DrumPreset& preset = DrumPresets::at(presetIndex);
            for (int s = 0; s < DrumSynth::paramCount; ++s) {
                const DrumSynth::ParamInfo& info = DrumSynth::info(s);
                params.add(p + ".synth." + info.id, info.label, info.kind, info.min, info.max,
                           info.kind == ParamKind::real ? 0.02f : 1.0f, preset.values[static_cast<std::size_t>(s)],
                           ParamRole::drumSound, voice * DrumSynth::paramCount + s, info.options);
            }
            continue;
        }

        // Machine + sound pick the note; velocity picks the variation.
        params.add(p + ".sample.machine", "Machine", ParamKind::integer, 0, maxMachine, 1,
                   static_cast<float>(startMachine), ParamRole::trackMachine, i);
        const int startSound = std::max(0, packs.findSound(startMachine, defaultSounds[Sequencer::slotOf(i) % defaultSoundCount]));
        params.add(p + ".sample.sound", "Sound", ParamKind::integer, 0,
                   static_cast<float>(std::max(0, packs.soundCount(startMachine) - 1)), 1,
                   static_cast<float>(startSound), ParamRole::trackSound, i);
        params.add(p + ".sample.velocity", "Velocity", ParamKind::integer, 0, 127, 1, 127, ParamRole::trackVelocity, i);
        params.add(p + ".sample.filter", "Filter", ParamKind::option, 0, 3, 1, 0, ParamRole::trackFilter, i,
                   {"OFF", "LP", "HP", "BP"});
        params.add(p + ".sample.cutoff", "Cutoff", ParamKind::real, 0, 1, 0.02f, 1.0f, ParamRole::trackCutoff, i);
        params.add(p + ".sample.reso", "Reso", ParamKind::real, 0, 1, 0.02f, 0.0f, ParamRole::trackReso, i);
        params.add(p + ".sample.attack", "Attack", ParamKind::real, 0, 1, 0.02f, 0.0f, ParamRole::trackEnvA, i);
        params.add(p + ".sample.decay", "Decay", ParamKind::real, 0, 1, 0.02f, 1.0f, ParamRole::trackEnvD, i);
        params.add(p + ".sample.sustain", "Sustain", ParamKind::real, 0, 1, 0.02f, 1.0f, ParamRole::trackEnvS, i);
        params.add(p + ".sample.release", "Release", ParamKind::real, 0, 1, 0.02f, 0.1f, ParamRole::trackEnvR, i);
    }
    // the views find a track's parameters by counting (TrackParams.hpp): anything registered before
    // these would have them read and write another track's
    for (int i = 0; i < tracks; ++i)
        if (params.at(trackParamIndex(i, pLength)).id() != "track." + std::to_string(i) + ".length") {
            std::fprintf(stderr, "twonk: the track parameters are not where TrackParams.hpp counts them (track %d: %s)\n", i,
                         std::string(params.at(trackParamIndex(i, pLength)).id()).c_str());
            std::abort();
        }
    registerMixerParameters(tracks);
    // the visualizer's own parameters (shader, slot bases, route amounts) go last, so the track
    // layout above stays index-stable; the mod sources then list every non-video parameter
    video.registerParameters();
    modSources.build(params, tracks);
    registerModSignals();
    registerEvolverParameters();   // after the mod sources: a SysEx stream per frame is no modulation target
    appliedGen.assign(static_cast<std::size_t>(params.count()), 0);
    modSourcesFrom = params.count();   // what is added from here on (the CTRLR instances) is a mod source again
}

void App::pollControls()
{
    for (std::unique_ptr<ControlSource>& control : controls)
        control->poll(params);
    // parameters added since (a CTRLR instance's): taken as applied - they start where they
    // are - and offered as mod sources
    for (std::size_t i = appliedGen.size(); i < static_cast<std::size_t>(params.count()); ++i)
        appliedGen.push_back(params.at(static_cast<int>(i)).generation());
    if (params.count() > modSourcesFrom) {
        modSources.addParams(params, modSourcesFrom);
        modSourcesFrom = params.count();
    }
    // Apply whatever changed since last frame, whoever changed it (UI, MIDI, I2C-HUI). There are thousands: looked
    // through only when one has been set.
    const std::uint64_t now = Parameter::changes();
    if (now == appliedChanges) return;
    appliedChanges = now;
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        const std::uint64_t gen = param.generation();
        if (gen != appliedGen[static_cast<std::size_t>(i)] && !param.retired()) {
            appliedGen[static_cast<std::size_t>(i)] = gen;
            applyParameter(param);
        }
    }
}

void App::applyParameter(const Parameter& param)
{
    const int track = param.index();
    std::vector<Track>& tracks = sequencer.tracks();
    const bool validTrack = track >= 0 && track < static_cast<int>(tracks.size());

    switch (param.role()) {
    case ParamRole::tempo:
        if (!transport.tempoFollows()) transport.setTempo(param.value());   // else the clock coming in has it
        break;
    case ParamRole::ctrlrParam:
    case ParamRole::ctrlrProgram:   // a CTRLR instance's control: sent to where that instance sends
        ctrlrView.apply(param);
        break;
    case ParamRole::trackMachine:
        if (validTrack)
            loadTrackMachine(track);
        break;
    case ParamRole::trackFilter:
        // The filter type (OFF/LP/HP/BP) is baked into the SFZ, so switching it reloads the track.
        if (validTrack)
            loadTrackMachine(track);
        break;
    case ParamRole::trackCutoff:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcCutoff, toCc(param));
        break;
    case ParamRole::trackReso:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcReso, toCc(param));
        break;
    case ParamRole::trackEnvA:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcAttack, toCc(param));
        break;
    case ParamRole::trackEnvD:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcDecay, toCc(param));
        break;
    case ParamRole::trackEnvS:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcSustain, toCc(param));
        break;
    case ParamRole::trackEnvR:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcRelease, toCc(param));
        break;
    case ParamRole::trackLength:
        if (validTrack)
            tracks[track].setLength(param.intValue());
        break;
    case ParamRole::trackSwing:
        if (validTrack)
            tracks[track].setSwing(param.intValue());
        break;
    case ParamRole::trackGroove: {
        const int owner = param.index() / groove::fieldCount;
        if (owner >= 0 && owner < static_cast<int>(tracks.size()))
            tracks[static_cast<std::size_t>(owner)].groove().v[static_cast<std::size_t>(param.index() % groove::fieldCount)] = param.value();
        break;
    }
    case ParamRole::trackDivision:
        if (validTrack)
            tracks[track].setDivision(param.intValue());
        break;
    case ParamRole::trackMute:
        if (validTrack)
            tracks[track].setMuted(param.boolValue());
        updateTrackMix();
        break;
    case ParamRole::trackLevel:
    case ParamRole::trackPan:
    case ParamRole::trackSolo:
        updateTrackMix();
        break;
    case ParamRole::trackOutput:
        if (validTrack)
            tracks[track].setOutput(param.intValue());
        break;
    case ParamRole::drumSound:
    case ParamRole::fxType:
    case ParamRole::fxParam:
    case ParamRole::fxEnable:
    case ParamRole::trackTrim:
    case ParamRole::trackSend:
    case ParamRole::busLevel:
    case ParamRole::inputMix:
    case ParamRole::inputSend:
    case ParamRole::masterLevel:
    case ParamRole::tb303Knob:
    case ParamRole::tb303Step:
    case ParamRole::tb303Mix:
    case ParamRole::externalParam:
    case ParamRole::cellParam:
    case ParamRole::evolverParam:
    case ParamRole::evolverStep:
    case ParamRole::loopMix:
    case ParamRole::chipType:
    case ParamRole::chipParam:
    case ParamRole::chipMix:
    case ParamRole::inputTrackMix:
    case ParamRole::coreMod:
    case ParamRole::droneParam:
    case ParamRole::droneMix:
    case ParamRole::synthParam:
    case ParamRole::synthMix:
    case ParamRole::mc202Param:
    case ParamRole::mc202Mix:
    case ParamRole::partialsParam:
    case ParamRole::partialsMix:
    case ParamRole::tascamParam:
    case ParamRole::outputRoute:
        sendToEngine(param);
        break;
    default:
        break;  // the sound and variation are read when a step triggers; nothing to apply here
    }

    // Sync the change out to the control surfaces (HUI displays, motor faders, LEDs).
    for (std::unique_ptr<ControlSource>& control : controls)
        control->sync(param);
}

void App::loadTrackMachine(int track)
{
    const int m = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
    if (m < 0)
        return;
    // bound the sound selector to this machine's sounds
    params.at(trackParamIndex(track, pSound)).setRange(0.0f, static_cast<float>(std::max(0, packs.soundCount(m) - 1)));
    if (!engine.isRunning() || !sequencer.isActive(track))  // a track out of use holds no instrument
        return;
    // Load the machine wrapped with the track's current filter type, then push the filter/
    // envelope CCs so the freshly loaded synth matches the sliders.
    const int filterType = params.at(trackParamIndex(track, pFilter)).intValue();
    const int slot = Sequencer::slotOf(track);
    if (loadedSfz.size() != static_cast<std::size_t>(Sequencer::samplerCapacity))
        loadedSfz.assign(Sequencer::samplerCapacity, {-1, -1});
    std::pair<int, int>& loaded = loadedSfz[static_cast<std::size_t>(slot)];
    if (loaded != std::make_pair(m, filterType)) {   // not when the slot holds it already
        const std::string path = writeTrackSfz(slot, m, filterType);
        if (!path.empty()) {
            engine.loadSfz(slot, path);
            loaded = {m, filterType};
        }
    }
    sendTrackSampleCc(track);
}

bool App::destinationHere(int destination)
{
    const auto shown = [this](int track) { return mixerStripShown(track); };
    switch (destination) {
    case MidiHub::oddy: return odyssey.isOpen();
    case MidiHub::evo:
        for (int u = 0; u < EvolverLink::unitCount; ++u)
            if (evolverLink.isConnected(u)) return true;
        return false;
    case MidiHub::chip:
        for (int s = 0; s < ChannelMixer::chipTracks; ++s)
            if (shown(ChannelMixer::chipTrack(s))) return true;
        return false;
    case MidiHub::droneOut: return shown(ChannelMixer::droneTrack(0)) || shown(ChannelMixer::droneTrack(1)) || shown(ChannelMixer::partialsTrack());
    case MidiHub::schaltwerkIn:
        for (const auto& s : noteSources.all())
            if (s->kind == NoteSource::schaltwerk) return true;
        return false;
    case MidiHub::mc202Out: return shown(ChannelMixer::mc202Track());
    case MidiHub::rackOut: return e99::now().here;
    case MidiHub::slicerOut: return shown(ChannelMixer::slicerTrack());
    default: {
        const synths::Id synth = MidiHub::synthOf(destination);
        return synth.kind < 0 || synths::here(synth.kind, synth.index);
    }
    }
}

bool App::mixerStripShown(int track)
{
    if (ChannelMixer::isGroupTrack(track)) {   // a group while a track is in it
        const int g = track - ChannelMixer::groupTrack(0) + 1;
        for (int t = 0; t < ChannelMixer::trackCount; ++t)
            if (const Parameter* q = params.find(mixerTrackOwner(t) + ".group"); q && q->intValue() == g) return true;
        return false;
    }
    // as MixerView lists them: the 303s always, a rack while it is there, a CHIP slot with a chip in it
    if (ChannelMixer::isLoopTrack(track)) {
        const int r = track - ChannelMixer::loopTrack(0);
        return engine.looper().rackActive(r) || (engine.noteSampler().used >> r & 1u) != 0;   // or used by the roll's notes
    }
    if (ChannelMixer::isChipTrack(track)) return engine.chips().type(track - ChannelMixer::chipTrack(0)) != chip::Type::none;
    if (const synths::Id synth = ChannelMixer::synthOf(track); synth.kind >= 0) return synths::here(synth.kind, synth.index);
    if (const int o = ChannelMixer::rackOutOf(track); o >= 0) return e99::now().here && e99::now().out[static_cast<std::size_t>(o)];   // the 99€ rack's outputs with a cable in
    if (const int out = track - ChannelMixer::machineTrack(0, 0); out >= 0) return drm::here(ChannelMixer::machineOf(track));   // a drum machine's outputs while it is there
    if (ChannelMixer::isSlicerTrack(track)) return !engine.slicer().empty();   // the SLICER while it has a sample
    if (ChannelMixer::isGameTrack(track)) {   // the strip's GAME once it is played
        const Parameter* on = params.find(mixerTrackOwner(track) + ".on");
        return on && on->boolValue();
    }
    if (ChannelMixer::isPartialsTrack(track)) {   // PARTIALS while it is on
        const Parameter* on = params.find("partials.1.on");
        return on && on->boolValue();
    }
    if (ChannelMixer::isMc202Track(track)) {   // the MC-202 while it is on
        const Parameter* on = params.find("mc202.1.on");
        return on && on->boolValue();
    }
    if (ChannelMixer::isDroneTrack(track)) {   // a drone while it is on
        const Parameter* on = params.find("drone." + std::to_string(track - ChannelMixer::droneTrack(0) + 1) + ".on");
        return on && on->boolValue();
    }
    if (ChannelMixer::isInputTrack(track)) {   // an input channel starting a strip, as the links have it
        bool stereo = false;
        return engine.inputStrip(ChannelMixer::inputOf(track), stereo);
    }
    return true;
}

std::uint64_t App::mixerStripsShown()
{
    std::uint64_t mask = 0;
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t)   // more of them than a word has bits: hashed
        if (mixerStripShown(t)) mask ^= 0xD6E8FEB86659FD93ull * static_cast<std::uint64_t>(t + 977);
    for (int t = 0; t < static_cast<int>(sequencer.tracks().size()); ++t)   // and the tracks in use
        if (sequencer.isActive(t)) mask ^= (0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>(t + 1));
    return mask;
}

void App::updateTrackMix()
{
    const int count = static_cast<int>(sequencer.tracks().size());
    // a solo counts only while its strip is on the mixer; one whose source has gone (a track or
    // a rack removed, a CHIP slot emptied) is let go - else nothing else would sound, with no
    // strip left to take the solo off, and the source would come back soloed
    bool anySolo = false;
    for (int t = 0; t < count; ++t) {
        Parameter& solo = params.at(trackParamIndex(t, pSolo));
        if (sequencer.isActive(t)) anySolo = anySolo || solo.boolValue();
        else if (solo.boolValue()) solo.set(0.0f);
    }
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t)
        if (Parameter* solo = params.find(mixerTrackOwner(t) + ".solo")) {
            if (mixerStripShown(t)) anySolo = anySolo || solo->boolValue();
            else if (solo->boolValue()) solo->set(0.0f);
        }
    // a group soloed lets its tracks through, and a track soloed in a group its group
    std::vector<char> soloed(static_cast<std::size_t>(ChannelMixer::trackCount), 0);
    for (int t = 0; t < count && t < Sequencer::poolSize; ++t) soloed[static_cast<std::size_t>(t)] = params.at(trackParamIndex(t, pSolo)).boolValue();
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t)
        if (const Parameter* solo = params.find(mixerTrackOwner(t) + ".solo")) soloed[static_cast<std::size_t>(t)] = solo->boolValue();
    for (int t : sequencer.lane(Sequencer::Kind::machine))   // a drum machine's sound soloed: through the strip it comes out of
        if (params.at(trackParamIndex(t, pSolo)).boolValue()) soloed[static_cast<std::size_t>(machineStrip(t))] = 1;
    std::vector<char> heard = soloed;
    for (int t = 0; t < ChannelMixer::trackCount; ++t) {
        const Parameter* g = params.find(mixerTrackOwner(t) + ".group");
        if (!g || g->intValue() <= 0) continue;
        const std::size_t group = static_cast<std::size_t>(ChannelMixer::groupTrack(g->intValue() - 1));
        if (soloed[group]) heard[static_cast<std::size_t>(t)] = 1;
        if (soloed[static_cast<std::size_t>(t)]) heard[group] = 1;
    }
    for (int v = 0; v < Engine::tb303Count; ++v)   // a 303 switched off is not run at all
        if (const Parameter* power = params.find("tb303." + std::to_string(v + 1) + ".power"))
            engine.setTb303Enabled(v, power->boolValue());
    // the 303s and the racks: their level, pan and mute are their strips' fader, pan and cut
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t) {
        const std::string p = mixerTrackOwner(t);
        const Parameter* level = params.find(p + ".level");
        const Parameter* pan = params.find(p + ".pan");
        const Parameter* mute = params.find(p + ".mute");
        const Parameter* solo = params.find(p + ".solo");
        if (!level || !pan || !mute || !solo)
            continue;
        const bool audible = !mute->boolValue() && (!anySolo || heard[static_cast<std::size_t>(t)]);
        const float gain = audible && level->value() > level->min() + 0.05f ? std::pow(10.0f, level->value() / 20.0f) : 0.0f;
        engine.setTrackMix(t, gain * std::min(1.0f, 1.0f - pan->value()), gain * std::min(1.0f, 1.0f + pan->value()));
    }
    for (int t = 0; t < count && t < Sequencer::poolSize; ++t) {   // the drum machines' tracks have no strip of their own
        const Parameter& level = params.at(trackParamIndex(t, pLevel));
        const bool audible = sequencer.isActive(t) && !params.at(trackParamIndex(t, pMute)).boolValue() &&
                             (!anySolo || heard[static_cast<std::size_t>(t)]);
        // the bottom of the fader is off; the track keeps playing silently, so it is in time when raised
        const float makeup = static_cast<std::size_t>(t) < grooveGains.size() ? grooveGains[static_cast<std::size_t>(t)] : 1.0f;
        const float gain = audible && level.value() > level.min() + 0.05f ? makeup * std::pow(10.0f, level.value() / 20.0f) : 0.0f;
        const float pan = params.at(trackParamIndex(t, pPan)).value();
        const float left = gain * std::min(1.0f, 1.0f - pan);
        const float right = gain * std::min(1.0f, 1.0f + pan);
        engine.setTrackMix(t, left, right);
    }
}

void App::updateLayout()
{
    if (sequencer.layoutVersion() == appliedLayout)
        return;
    appliedLayout = sequencer.layoutVersion();
    if (activeTracks.size() != sequencer.tracks().size())
        activeTracks.assign(sequencer.tracks().size(), false);
    for (int t = 0; t < static_cast<int>(activeTracks.size()); ++t) {
        const bool active = sequencer.isActive(t);
        if (active == activeTracks[static_cast<std::size_t>(t)])
            continue;
        activeTracks[static_cast<std::size_t>(t)] = active;
        const bool sampler = Sequencer::kindOf(t) == Sequencer::Kind::sampler;
        if (active) {
            if (sampler)
                loadTrackMachine(t);
        } else {
            // a track taken out of use starts afresh when it is added again
            resetTrack(t);
            if (sampler && engine.isRunning()) {
                engine.unloadSfz(Sequencer::slotOf(t));
                if (static_cast<std::size_t>(Sequencer::slotOf(t)) < loadedSfz.size())
                    loadedSfz[static_cast<std::size_t>(Sequencer::slotOf(t))] = {-1, -1};
            }
        }
    }
    followMachines();
    updateTrackMix();
}

void App::followMachines()
{
    // a drum machine is there while one of its tracks is; gone, all of it is as new
    std::array<bool, drm::machines> now{};
    for (int t : sequencer.lane(Sequencer::Kind::machine))
        if (const int m = drm::machineOfTrack(Sequencer::slotOf(t)); m < drm::machines) now[static_cast<std::size_t>(m)] = true;
    for (int m = 0; m < drm::machines; ++m) {
        const bool here = now[static_cast<std::size_t>(m)];
        const std::string prefix = std::string(drm::list[m].id) + ".";
        if (!here && drm::here(m))
            for (int i = 0; i < params.count(); ++i)
                if (Parameter& q = params.at(i); q.id().rfind(prefix, 0) == 0 && !q.retired() && q.value() != q.defaultValue()) q.set(q.defaultValue());
        if (Parameter* q = params.find(prefix + "here"); q && q->boolValue() != here) q->set(here ? 1.0f : 0.0f);
    }
    drm::now() = now;
}

void App::followRack()
{
    const std::string p = std::string(e99::prefix) + ".", cell = p + e99::key + ".";
    const auto on = [this](const std::string& id) {
        const Parameter* q = params.find(id);
        return q && !q->retired() && q->value() > 0.5f;
    };
    e99::Now next;
    next.here = on(p + "here");
    if (e99::now().here && !next.here)   // switched off: its values, its strips' and their effects back to where they started
        for (int i = 0; i < params.count(); ++i)
            if (Parameter& q = params.at(i); q.id().rfind(p, 0) == 0 && !q.retired() && q.value() != q.defaultValue()) q.set(q.defaultValue());
    if (next.here) {
        next.in = on(cell + "io1.at");
        next.midiOut = on(cell + "cm1.at");
        for (int o = 0; o < e99::outs; ++o) {
            const std::string jack = cell + "io1.o" + std::to_string(o + 1);
            next.out[static_cast<std::size_t>(o)] = next.in && (on(jack + "l.from") || on(jack + "r.from"));
        }
    }
    if (next == e99::now()) return;
    e99::now() = next;
    for (int o = 0; o < e99::outs; ++o) engine.setRackOut(o, next.out[static_cast<std::size_t>(o)]);
    updateTrackMix();
    nameMidiDestinations();
}

void App::rackMidiOut()
{
    // each message at the moment its frame is heard, on the MIDI OUT its panel picks, from its channel on
    const Parameter* dest = params.find("e99.midi.dest");
    const Parameter* channel = params.find("e99.midi.channel");
    const int to = dest && e99::now().here ? dest->intValue() : 0, first = channel ? std::clamp(channel->intValue(), 1, 16) - 1 : 0;
    const auto letGo = [this] {   // what is held ends where it began
        for (std::size_t k = 0; k < rackHeld.size(); ++k)
            for (; rackHeld[k] > 0; --rackHeld[k])
                if (rackDest > 0) midiHub.send(rackDest, {static_cast<unsigned char>(0x80 | (k / 128)), static_cast<unsigned char>(k % 128), 64});
    };
    if (to != rackDest) letGo(), rackDest = to;
    cell::MidiEvent e{};
    while (cellRack.rackMidi(e)) {
        if (to <= 0) continue;
        const std::uint64_t now = engine.framesRendered();   // the event has the frame's low half
        const double frame = static_cast<double>(static_cast<std::int64_t>(now) + static_cast<std::int32_t>(e.frame - static_cast<std::uint32_t>(now)));
        const unsigned status = e.bytes[0] & 0xF0u, ch = (static_cast<unsigned>(first) + (e.bytes[0] & 0x0Fu)) % 16u;
        const std::size_t k = ch * 128u + (e.bytes[1] & 127u);
        if (status == 0x90 && e.bytes[2] > 0) ++rackHeld[k];
        else if (status == 0x80 || status == 0x90) rackHeld[k] = std::max(0, rackHeld[k] - 1);
        midiHub.send(to, {static_cast<unsigned char>(status | ch), e.bytes[1], e.bytes[2]}, secondsUntilHeard(frame));
    }
}

void App::resetTrack(int track)
{
    const std::string prefix = "track." + std::to_string(track) + ".";
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        if (param.id().compare(0, prefix.size(), prefix) == 0 && param.value() != param.defaultValue())
            param.set(param.defaultValue());
    }
}

void App::loadAllTracks()
{
    loadedSfz.assign(Sequencer::samplerCapacity, {-1, -1});   // the engine may have been restarted: load all
    for (int t : sequencer.lane(Sequencer::Kind::sampler))
        loadTrackMachine(t);
}

void App::pushEngineState()
{
    for (int i = 0; i < params.count(); ++i)
        sendToEngine(params.at(i));
}

void App::sendToEngine(const Parameter& param)
{
    const int index = param.index();
    switch (param.role()) {
    case ParamRole::drumSound:
        engine.setDrumParam(index / DrumSynth::paramCount, index % DrumSynth::paramCount, param.value());
        break;
    case ParamRole::fxType:
        engine.setInsertType(index, param.intValue());
        break;
    case ParamRole::fxParam:
        engine.setInsertParam(index / fx::paramsPerSlot, index % fx::paramsPerSlot, param.value());
        break;
    case ParamRole::fxEnable:
        engine.setInsertType(index, param.boolValue() ? ChannelMixer::stripType(index) : fx::none);
        break;
    case ParamRole::trackTrim: {
        const Parameter* trim = params.find(mixerTrackOwner(index) + ".trim");
        const Parameter* phase = params.find(mixerTrackOwner(index) + ".phase");
        const float gain = trim ? std::pow(10.0f, trim->value() / 20.0f) : 1.0f;
        engine.setTrackTrim(index, phase && phase->boolValue() ? -gain : gain);
        break;
    }
    case ParamRole::trackSend:
        engine.setSend(index / ChannelMixer::busCount, index % ChannelMixer::busCount, param.value() * param.value());
        break;
    case ParamRole::busLevel:
        engine.setBusLevel(index, param.value() > param.min() + 0.05f ? std::pow(10.0f, param.value() / 20.0f) : 0.0f);
        break;
    case ParamRole::inputMix: {
        // the three are one stereo gain pair: whichever moved, work it out from all of them
        const Parameter* level = params.find("input.level");
        const Parameter* pan = params.find("input.pan");
        const Parameter* mute = params.find("input.mute");
        if (!level || !pan || !mute)
            break;
        const float gain = mute->boolValue() || level->value() <= level->min() + 0.05f
                               ? 0.0f : std::pow(10.0f, level->value() / 20.0f);
        engine.setInputMix(gain * std::min(1.0f, 1.0f - pan->value()), gain * std::min(1.0f, 1.0f + pan->value()));
        break;
    }
    case ParamRole::inputSend:
        engine.setInputSend(index, param.value() * param.value());   // the same curve as the tracks' sends
        break;
    case ParamRole::masterLevel:
        engine.setMasterLevel(param.value() > param.min() + 0.05f ? std::pow(10.0f, param.value() / 20.0f) : 0.0f);
        break;
    case ParamRole::tb303Knob:
        engine.setTb303Param(index / Tb303::paramCount, index % Tb303::paramCount,
                             Tb303::toUnits(index % Tb303::paramCount, param.value()));
        break;
    case ParamRole::tb303Step: {
        // a step is six parameters; whichever moved, send the step whole
        const int voice = index / (Tb303::steps * 6);
        const int step = (index / 6) % Tb303::steps;
        const std::string q = "tb303." + std::to_string(voice + 1) + ".step." + std::to_string(step + 1);
        const Parameter* key = params.find(q + ".key");
        const Parameter* oct = params.find(q + ".oct");
        const Parameter* accent = params.find(q + ".accent");
        const Parameter* slide = params.find(q + ".slide");
        const Parameter* gate = params.find(q + ".gate");
        const Parameter* tie = params.find(q + ".tie");
        if (key && oct && accent && slide && gate)
            engine.setTb303Step(voice, step, key->intValue(), oct->intValue(), accent->boolValue(), slide->boolValue(),
                                gate->boolValue(), tie && tie->boolValue());
        break;
    }
    case ParamRole::externalParam:
        externals.apply(index, param.value());
        break;
    case ParamRole::cellParam:   // index: slot * cell::maxParams + the slot's own
        cellRack.setParam(index / cell::maxParams, index % cell::maxParams, param.value());
        break;
    case ParamRole::evolverParam:
        evolverLink.sendParam(index / evolver::spec::paramCount, index % evolver::spec::paramCount, param.intValue());
        break;
    case ParamRole::evolverStep:
        evolverLink.sendStep(index / EvolverLink::steps, index % EvolverLink::steps, param.intValue());
        break;
    case ParamRole::tb303Mix:
    case ParamRole::loopMix:
    case ParamRole::chipMix:
    case ParamRole::inputTrackMix:
        updateTrackMix();
        break;
    case ParamRole::coreMod:
        pushCoreMods();   // the MOD page's LFOs, envelopes and routes, into the engine
        break;
    case ParamRole::droneParam:
        pushDrones();
        updateTrackMix();   // a drone switched on or off shows or hides its strip
        break;
    case ParamRole::synthParam:   // one of an ACID synth that comes and goes: the index says which
        pushSynth(param.index() / synths::each, param.index() % synths::each);
        break;
    case ParamRole::synthMix:
        updateTrackMix();
        break;
    case ParamRole::mc202Param:
        pushMc202();
        updateTrackMix();   // switched on or off: its strip shows or hides
        break;
    case ParamRole::mc202Mix:
        updateTrackMix();
        break;
    case ParamRole::partialsParam:
        pushPartials();
        updateTrackMix();   // switched on or off: its strip shows or hides
        break;
    case ParamRole::partialsMix:
        updateTrackMix();
        break;
    case ParamRole::tascamParam:
        pushTascam();
        break;
    case ParamRole::outputRoute:
        pushOutputs();
        if (param.id().size() > 6 && param.id().compare(param.id().size() - 6, 6, ".group") == 0)
            updateTrackMix();   // a track into or out of a group: the solos count the group in
        break;
    case ParamRole::droneMix:
        updateTrackMix();   // a 303's, a rack's or a chip's fader, pan, cut or solo: its strip, and every solo with it
        break;
    case ParamRole::chipType: {
        // the knobs take the chip's ranges (their values are the session's, or the screen's
        // defaults, set after the type)
        const chip::Type type = static_cast<chip::Type>(param.intValue());
        engine.chips().setType(index, type);
        const std::vector<chip::ParamSpec>& specs = chip::params(type);
        for (int k = 0; k < chip::maxParams; ++k)
            if (Parameter* knob = params.find("chip." + std::to_string(index + 1) + ".p" + std::to_string(k))) {
                if (k < static_cast<int>(specs.size())) knob->setRange(static_cast<float>(specs[static_cast<std::size_t>(k)].min),
                                                                       static_cast<float>(specs[static_cast<std::size_t>(k)].max));
                knob->setSection(k < static_cast<int>(specs.size()) ? specs[static_cast<std::size_t>(k)].group : "");
                engine.chips().setParam(index, k, knob->intValue());
            }
        break;
    }
    case ParamRole::chipParam:
        engine.chips().setParam(index / chip::maxParams, index % chip::maxParams, param.intValue());
        break;
    default:
        break;
    }
}

void App::registerMixerParameters(int tracks)
{
    std::vector<std::string> typeNames;
    for (int type = 0; type < fx::typeCount; ++type)
        typeNames.push_back(fx::typeInfo(type).name);
    auto inserts = [&](const std::string& owner, int firstSlot) {
        for (int i = 0; i < ChannelMixer::insertCount; ++i) {
            const std::string p = owner + ".fx" + std::to_string(i + 1);
            const int slot = firstSlot + i;
            Parameter& type = params.add(p + ".type", "FX", ParamKind::option, 0, static_cast<float>(fx::typeCount - 1), 1, 0,
                                         ParamRole::fxType, slot, typeNames);
            cellRack.addSlot(slot, p, &type);   // its effect's cell, whose values are its own
            externals.addSlot(slot, p, &type);
        }
    };
    // the pool's tracks, then the 303s'
    std::vector<int> mixerTracks;
    for (int t = 0; t < tracks && t < Sequencer::poolSize; ++t)
        mixerTracks.push_back(t);
    for (int v = 0; v < ChannelMixer::tb303Tracks; ++v)
        mixerTracks.push_back(ChannelMixer::tb303Track(v));
    for (int r = 0; r < ChannelMixer::loopTracks; ++r) {   // the looper's racks: a strip each, as a track has
        mixerTracks.push_back(ChannelMixer::loopTrack(r));
        const std::string p = mixerTrackOwner(ChannelMixer::loopTrack(r));
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::loopMix, r);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::loopMix, r);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::loopMix, r);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::loopMix, r);
    }
    for (int c = 0; c < ChannelMixer::inputStrips; ++c) {   // the audio inputs, then the twonk mixer's: a strip per channel or linked pair
        mixerTracks.push_back(ChannelMixer::inputTrack(c));
        const std::string p = mixerTrackOwner(ChannelMixer::inputTrack(c));
        // OFF to start: the codec's input and output are one device, and a cable from one to the
        // other would feed back the moment the app started
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, -60, ParamRole::inputTrackMix, c);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::inputTrackMix, c);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::inputTrackMix, c);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::inputTrackMix, c);
    }
    // each track's SWING (kept apart from the per-track layout, which TrackParams.hpp fixes)
    for (int i = 0; i < static_cast<int>(sequencer.tracks().size()); ++i)
        params.add("track." + std::to_string(i) + ".swing", "Swing", ParamKind::integer, 50, 75, 1, 50, ParamRole::trackSwing, i);
    // and its GROOVE; each track starts with its own unevenness
    {
        std::vector<std::string> presets, loops(groove::loopNames, groove::loopNames + groove::loopCount);
        for (int p = 0; p < groove::presetCount(); ++p) presets.emplace_back(groove::presetName(p));
        for (int i = 0; i < static_cast<int>(sequencer.tracks().size()); ++i)
            for (int f = 0; f < groove::fieldCount; ++f) {
                const groove::FieldInfo& g = groove::info(f);
                const bool option = f == groove::preset || f == groove::loop;
                const ParamKind kind = option ? ParamKind::option : f == groove::makeup ? ParamKind::boolean : f == groove::seed ? ParamKind::integer : ParamKind::real;
                params.add("track." + std::to_string(i) + ".groove." + g.key, g.label, kind, g.min, g.max, g.step, f == groove::seed ? static_cast<float>(i) : g.def,
                           ParamRole::trackGroove, i * groove::fieldCount + f,
                           f == groove::preset ? presets : f == groove::loop ? loops : std::vector<std::string>{});
            }
    }
    // where audio leaves: the master's two pairs, every strip's and bus's output, and the
    // US-16x08's hardware - its strips (on the input strips), its master and its line outs' routes
    {
        const std::vector<std::string> pairs = {"1/2", "3/4", "5/6", "7/8"};
        params.add("out.main", "Main Out", ParamKind::option, 0, 3, 1, 0, ParamRole::outputRoute, 0, pairs);
        // the US-16x08's PHONES are outputs 1/2, in the hardware: with MAIN elsewhere, the master
        // can go there as well so the headphones hear it
        params.add("out.phonesmaster", "Master On Phones", ParamKind::boolean, 0, 1, 1, 1, ParamRole::outputRoute, 1);
        {   // the master on a pair of the twonk mixer's channels as well
            std::vector<std::string> mxr = {"OFF"};
            for (int k = 0; k < ChannelMixer::mxrOutputs / 2; ++k) mxr.emplace_back(ChannelMixer::outName(ChannelMixer::mxrPairCode + k));
            params.add("out.mixermaster", "Master On Mixer", ParamKind::option, 0, static_cast<float>(mxr.size() - 1), 1, 0, ParamRole::outputRoute, 2, mxr);
        }
        for (int k = 0; k < ChannelMixer::maxOutputs / 2; ++k) {   // the output strips: a pair each
            const std::string q = "out." + std::to_string(k + 1);
            params.add(q + ".level", "Output Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::outputRoute, 10 + k);
            params.add(q + ".mute", "Output Cut", ParamKind::boolean, 0, 1, 1, 0, ParamRole::outputRoute, 20 + k);
        }
        std::vector<std::string> outs;
        for (int k = 0; k < ChannelMixer::outCodes; ++k) outs.emplace_back(ChannelMixer::outName(k));
        for (int t = 0; t < ChannelMixer::trackCount; ++t)
            params.add(mixerTrackOwner(t) + ".out", "Output", ParamKind::option, 0, static_cast<float>(ChannelMixer::outCodes - 1), 1, 0,
                       ParamRole::outputRoute, t, outs);
        // the group each strip is summed into (NONE: its own output)
        std::vector<std::string> groups = {"NONE"};
        for (int g = 0; g < ChannelMixer::groupTracks; ++g) groups.push_back("GROUP " + std::to_string(g + 1));
        for (int t = 0; t < ChannelMixer::trackCount; ++t)
            if (!ChannelMixer::isGroupTrack(t))
                params.add(mixerTrackOwner(t) + ".group", "Group", ParamKind::option, 0, static_cast<float>(ChannelMixer::groupTracks), 1, 0,
                           ParamRole::outputRoute, t, groups);
        for (int b = 0; b < ChannelMixer::busCount; ++b)
            params.add(std::string("bus.") + static_cast<char>('a' + b) + ".out", "Output", ParamKind::option, 0,
                       static_cast<float>(ChannelMixer::outCodes - 1), 1, 0, ParamRole::outputRoute, ChannelMixer::trackCount + b, outs);
        for (int c = 0; c < Tascam::channels; ++c)
            for (int f = 0; f < Tascam::fieldCount; ++f) {
                const Tascam::Field field = static_cast<Tascam::Field>(f);
                const Tascam::Range r = Tascam::range(field);
                params.add("in." + std::to_string(c + 1) + ".hw." + Tascam::fieldKey(field), Tascam::fieldName(field), ParamKind::integer,
                           static_cast<float>(r.min), static_cast<float>(r.max), 1, static_cast<float>(r.def), ParamRole::tascamParam,
                           c * Tascam::fieldCount + f);
            }
        // the hardware mix's levels in dB, as the mixer's faders (-60: off), into its steps
        for (int c = 0; c < Tascam::channels; ++c)
            params.add("in." + std::to_string(c + 1) + ".mon", "Monitor Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::tascamParam, 3000 + c);
        for (int c = 0; c < Tascam::channels; ++c)   // the monitor mixer's SOLO (the core's: the unit has none)
            params.add("in." + std::to_string(c + 1) + ".monsolo", "Monitor Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tascamParam, 3200 + c);
        params.add("tascam.mon", "Monitor Mix Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::tascamParam, 3100);
        static constexpr const char* masterKeys[Tascam::masterCount] = {"master", "mastermute", "bypass", "bussout"};
        for (int m = 0; m < Tascam::masterCount; ++m) {
            const Tascam::Range r = Tascam::masterRange(static_cast<Tascam::Master>(m));
            params.add(std::string("tascam.") + masterKeys[m], Tascam::masterName(static_cast<Tascam::Master>(m)), ParamKind::integer,
                       static_cast<float>(r.min), static_cast<float>(r.max), 1, static_cast<float>(r.def), ParamRole::tascamParam, 1000 + m);
        }
        std::vector<std::string> routes;
        for (int k = 0; k < Tascam::routeCount; ++k) routes.emplace_back(Tascam::routeName(k));
        for (int o = 0; o < Tascam::outputs; ++o)   // each line out: the core's channel of the same number
            params.add("tascam.route." + std::to_string(o + 1), "Line Out " + std::to_string(o + 1), ParamKind::option, 0,
                       static_cast<float>(Tascam::routeCount - 1), 1, static_cast<float>(o + 2), ParamRole::tascamParam, 2000 + o, routes);
    }
    // the ACID page's synths that come and go: a strip each, whether it is there, its power, its panel
    const auto addSynth = [this, &mixerTracks](int kind, int index, int count, const auto& specOf) {
        mixerTracks.push_back(ChannelMixer::synthTrack(kind, index));
        const std::string p = synths::owner(kind, index);
        const int which = kind * synths::each + index;
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::synthMix, which);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::synthMix, which);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::synthMix, which);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::synthMix, which);
        params.add(p + ".here", "Here", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, which);
        params.add(p + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, ParamRole::synthParam, which);
        for (int c = 0; c < count; ++c) {
            const auto& sp = specOf(c);
            if (sp.positions > 0)
                params.add(p + "." + sp.key, sp.name, ParamKind::integer, 0, static_cast<float>(sp.positions - 1), 1, sp.def, ParamRole::synthParam, which);
            else
                params.add(p + "." + sp.key, sp.name, ParamKind::real, 0, 1, 0.005f, sp.def, ParamRole::synthParam, which);
        }
    };
    for (int i = 0; i < synths::each; ++i) {
        addSynth(synths::proOne, i, ProOne::controlCount, [](int c) -> const ProOne::Spec& { return ProOne::spec(c); });
        addSynth(synths::wasp, i, Wasp::controlCount, [](int c) -> const Wasp::Spec& { return Wasp::spec(c); });
        addSynth(synths::pif, i, Pif::controlCount, [](int c) -> const Pif::Spec& { return Pif::spec(c); });
        addSynth(synths::laika, i, Laika::controlCount, [](int c) -> const Laika::Spec& { return Laika::spec(c); });
        addSynth(synths::lama, i, Lama::controlCount, [](int c) -> const Lama::Spec& { return Lama::spec(c); });
        // the Pro-One's memory: the sequencer's 40 notes (-1 a rest) and its two banks' lengths, as the factory left them
        const std::string p = synths::owner(synths::proOne, i);
        const auto role = ParamRole::synthParam;
        const int which = synths::proOne * synths::each + i;
        std::array<int, ProOne::memorySize> notes{};
        int l1 = 0, l2 = 0;
        engine.proOne(i).memory(notes, l1, l2);
        params.add(p + ".seq1", "Seq 1 Length", ParamKind::integer, 0, ProOne::memorySize, 1, static_cast<float>(l1), role, which);
        params.add(p + ".seq2", "Seq 2 Length", ParamKind::integer, 0, ProOne::memorySize, 1, static_cast<float>(l2), role, which);
        for (int k = 0; k < ProOne::memorySize; ++k)
            params.add(p + ".mem" + std::to_string(k + 1), "Seq Note " + std::to_string(k + 1), ParamKind::integer, -1, 127, 1,
                       static_cast<float>(notes[static_cast<std::size_t>(k)]), role, which);
    }
    {   // PARTIALS: a strip and its controls
        mixerTracks.push_back(ChannelMixer::partialsTrack());
        const std::string p = mixerTrackOwner(ChannelMixer::partialsTrack());
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::partialsMix, 0);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::partialsMix, 0);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::partialsMix, 0);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::partialsMix, 0);
        params.add(p + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, ParamRole::partialsParam, 0);
        for (int k = 0; k < Additive::knobCount; ++k)
            params.add(p + "." + Additive::spec(k).key, Additive::spec(k).name, ParamKind::real, 0, 1, 0.005f, Additive::spec(k).def, ParamRole::partialsParam, 0);
        params.add(p + ".source", "Levels From", ParamKind::option, 0, 1, 1, 0, ParamRole::partialsParam, 0, {"VIDEO", "THERMAL"});
    }
    {   // the SLICER's strip
        const int t = ChannelMixer::slicerTrack();
        mixerTracks.push_back(t);
        const std::string p = mixerTrackOwner(t);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 400);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 400);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 400);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 400);
    }
    {   // the MC-202: a strip, the panel's controls, CH-2's MIDI OUT
        mixerTracks.push_back(ChannelMixer::mc202Track());
        const std::string p = mixerTrackOwner(ChannelMixer::mc202Track());
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::mc202Mix, 0);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::mc202Mix, 0);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::mc202Mix, 0);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::mc202Mix, 0);
        const auto role = ParamRole::mc202Param;
        params.add(p + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, role, 0);
        for (int c = 0; c < Mc202::controlCount; ++c) {
            const Mc202::Spec& sp = Mc202::spec(c);
            if (sp.positions > 0)
                params.add(p + "." + sp.key, sp.name, ParamKind::integer, 0, static_cast<float>(sp.positions - 1), 1, sp.def, role, 0);
            else
                params.add(p + "." + sp.key, sp.name, ParamKind::real, 0, 1, 0.005f, sp.def, role, 0);
        }
        std::vector<std::string> destinations;
        for (int d = 0; d < MidiHub::allDestinations; ++d) destinations.emplace_back(MidiHub::destinationName(d));
        params.add(p + ".midi.dest", "CH-2 MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1, 0,
                   ParamRole::none, 0, destinations);
        params.add(p + ".midi.channel", "CH-2 MIDI Ch", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, 0);
    }
    for (int i = 0; i < ChannelMixer::droneTracks; ++i) {   // the drones: a strip each
        mixerTracks.push_back(ChannelMixer::droneTrack(i));
        const std::string p = mixerTrackOwner(ChannelMixer::droneTrack(i));
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, i);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, i);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, i);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, i);
        if (i >= Engine::droneCount) {   // past the grain drone: the SWARM synth, its panel as parameters
            const std::string q = "drone." + std::to_string(i + 1);
            const auto role = ParamRole::droneParam;
            const Swarmatron fresh;
            params.add(q + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, role, i);
            for (int k = 0; k < Swarmatron::knobCount; ++k)
                params.add(q + ".v." + Swarmatron::knobKey(k), Swarmatron::knobName(k), ParamKind::real, 0, 1, 0.005f, fresh.knob(k), role, i);
            for (int v = 0; v < Swarmatron::voiceCount; ++v) {
                params.add(q + ".voice" + std::to_string(v + 1), "Voice " + std::to_string(v + 1), ParamKind::boolean, 0, 1, 1, 1, role, i);
                params.add(q + ".trim" + std::to_string(v + 1), "Trim " + std::to_string(v + 1), ParamKind::real, -1, 1, 0.01f,
                           fresh.trim[static_cast<std::size_t>(v)].load(), role, i);
            }
            params.add(q + ".track", "Track", ParamKind::boolean, 0, 1, 1, 1, role, i);
            params.add(q + ".cross", "X", ParamKind::boolean, 0, 1, 1, 0, role, i);
            params.add(q + ".triga", "Trigger A", ParamKind::boolean, 0, 1, 1, 1, role, i);
            params.add(q + ".trigb", "Trigger B", ParamKind::boolean, 0, 1, 1, 0, role, i);
            params.add(q + ".wave", "Wave", ParamKind::option, 0, 1, 1, 0, role, i, std::vector<std::string>{"SAW", "SINE"});
            params.add(q + ".pitch", "Pitch Ribbon", ParamKind::real, 0, 1, 0.001f, 0.3f, role, i);
            params.add(q + ".swarm", "Swarm Ribbon", ParamKind::real, 0, 1, 0.001f, 0.0f, role, i);
            continue;
        }
        // the synth itself
        std::vector<std::string> modes, scans, windowNames, quants, chordNames, divs, frames, sources;
        for (int k = 0; k < Drone::modeCount; ++k) modes.emplace_back(Drone::modeName(k));
        for (int k = 0; k < Drone::scanModeCount; ++k) scans.emplace_back(Drone::scanModeName(k));
        for (int k = 0; k < Drone::windowCount; ++k) windowNames.emplace_back(Drone::windowName(k));
        for (int k = 0; k < Drone::quantizeCount; ++k) quants.emplace_back(Drone::quantizeName(k));
        for (int k = 0; k < Drone::chordCount; ++k) chordNames.emplace_back(Drone::chordName(k));
        divs = {"8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4"};
        for (int k = 0; k < Drone::frameSizes; ++k) frames.push_back(std::to_string(Drone::frameSize(k)));
        sources.emplace_back("NONE");
        for (int k = 0; k < Drone::builtinCount; ++k) sources.push_back(std::string("TABLE ") + Drone::builtinName(k));
        for (int r = 0; r < Looper::maxRacks; ++r)
            for (int l = 0; l < 16; ++l) sources.push_back("RACK " + std::to_string(r + 1) + " LOOP " + std::to_string(l + 1));
        sources.emplace_back("LIVE INPUT");   // the last: the input as it comes
        const std::string q = "drone." + std::to_string(i + 1);
        const auto role = ParamRole::droneParam;
        params.add(q + ".on", "On", ParamKind::boolean, 0, 1, 1, 0, role, i);
        params.add(q + ".mode", "Mode", ParamKind::option, 0, Drone::modeCount - 1, 1, 0, role, i, modes);
        params.add(q + ".src", "Source", ParamKind::option, 0, static_cast<float>(sources.size() - 1), 1, 1, role, i, sources);   // a table, to start
        params.add(q + ".frame", "Frame", ParamKind::option, 0, Drone::frameSizes - 1, 1, 3, role, i, frames);                   // 2048
        params.add(q + ".scanmode", "Scan", ParamKind::option, 0, Drone::scanModeCount - 1, 1, 0, role, i, scans);
        params.add(q + ".window", "Window", ParamKind::option, 0, Drone::windowCount - 1, 1, 0, role, i, windowNames);
        params.add(q + ".quantize", "Quantize", ParamKind::option, 0, Drone::quantizeCount - 1, 1, 0, role, i, quants);
        params.add(q + ".chord", "Chord", ParamKind::option, 0, Drone::chordCount - 1, 1, 2, role, i, chordNames);   // fifths
        params.add(q + ".voices", "Voices", ParamKind::integer, 1, 4, 1, 2, role, i);
        params.add(q + ".sync", "Sync", ParamKind::boolean, 0, 1, 1, 0, role, i);
        params.add(q + ".div", "Scan Length", ParamKind::option, 0, 5, 1, 1, role, i, divs);
        params.add(q + ".keys", "Keys", ParamKind::boolean, 0, 1, 1, 0, role, i);
        const Drone fresh;   // its values as they start
        for (int k = 0; k < Drone::valueCount; ++k) {
            std::string key = Drone::valueName(k);
            for (char& ch : key) ch = ch == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            params.add(q + ".v." + key, Drone::valueName(k), ParamKind::real, 0, 1, 0.005f, fresh.valueOf(k), role, i);
        }
    }
    for (int s = 0; s < ChannelMixer::chipTracks; ++s) {   // the CHIP slots: the chip, its knobs, and a strip
        mixerTracks.push_back(ChannelMixer::chipTrack(s));
        const std::string p = mixerTrackOwner(ChannelMixer::chipTrack(s));
        std::vector<std::string> types;
        for (int t = 0; t < static_cast<int>(chip::Type::count); ++t) types.push_back(chip::typeName(static_cast<chip::Type>(t)));
        params.add(p + ".type", "Chip", ParamKind::option, 0, static_cast<float>(types.size() - 1), 1, 0, ParamRole::chipType, s, types);
        for (int k = 0; k < chip::maxParams; ++k)   // ranges wide until the chip is known, so a session's values come in whole
            params.add(p + ".p" + std::to_string(k), "Chip " + std::to_string(s + 1) + " knob " + std::to_string(k + 1), ParamKind::real,
                       -128, 4095, 1, 0, ParamRole::chipParam, s * chip::maxParams + k);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::chipMix, s);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::chipMix, s);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::chipMix, s);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::chipMix, s);
    }
    {   // the strip's GAME: a strip once it is played, and its sounds' controls (the CHIP page's GAME SFX)
        const int t = ChannelMixer::gameTrack();
        mixerTracks.push_back(t);
        const std::string p = mixerTrackOwner(t);
        params.add(p + ".on", "Played", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 200);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 200);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 200);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 200);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 200);
        for (int s = 0; s < arcade::soundCount; ++s) {
            const auto sound = static_cast<arcade::Sound>(s);
            for (int c = 0; c < arcade::controlCount; ++c)
                params.add(std::string("sfx.") + arcade::soundKey(sound) + "." + arcade::controlKey(c),
                           std::string(arcade::soundName(sound)) + " " + arcade::controlName(c), ParamKind::real, 0, 1, 0.005f,
                           arcade::defaults(sound)[static_cast<std::size_t>(c)], ParamRole::none, s * arcade::controlCount + c);
        }
    }
    for (int i = 0; i < synths::each; ++i) {   // the POLY page's synths: which, and a strip; the values are its cell's
        mixerTracks.push_back(ChannelMixer::synthTrack(synths::poly, i));
        const std::string p = mixerTrackOwner(ChannelMixer::synthTrack(synths::poly, i));
        const std::vector<std::string> synths = CellRack::polyNames();
        Parameter& synth = params.add(p + ".synth", "Synth", ParamKind::option, 0, static_cast<float>(synths.size() - 1), 1, 0, ParamRole::droneMix, 201 + i, synths);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 201 + i);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 201 + i);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 201 + i);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 201 + i);
        cellRack.addPoly(i, p, &synth);
    }
    for (int m = 0; m < drm::machines; ++m) {   // the drum machines: whether each is there, and a strip for each of its outputs
        const std::string p = drm::list[m].id;
        cellRack.addMachine(m, p, &params.add(p + ".here", "Here", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, m));
        for (int o = 0; o < drm::outsOf(m); ++o) {
            const int t = ChannelMixer::machineTrack(m, o);
            mixerTracks.push_back(t);
            const std::string q = mixerTrackOwner(t);
            params.add(q + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
        }
    }
    {   // the 99€ page's rack: whether it is there, the strips it hears, its notes out, and a strip for each output
        const std::string p = e99::prefix;
        std::vector<std::string> names{"OFF"}, dests;
        for (int t = 0; t < ChannelMixer::trackCount; ++t) names.push_back(ChannelMixer::trackName(t));
        for (int d = 0; d < MidiHub::allDestinations; ++d) dests.emplace_back(MidiHub::destinationName(d));
        std::array<Parameter*, e99::ins> feeds{};
        for (int i = 0; i < e99::ins; ++i)
            feeds[static_cast<std::size_t>(i)] = &params.add(p + ".in." + e99::inLetter(i) + ".sc.track", std::string("99€ In ") + static_cast<char>('A' + i), ParamKind::option, 0,
                                                             static_cast<float>(ChannelMixer::trackCount), 1, 0, ParamRole::none, i, names);
        cellRack.addRack(p, &params.add(p + ".here", "99€ Rack", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0), feeds);
        params.add(p + ".midi.dest", "99€ MIDI Out", ParamKind::option, 0, MidiHub::allDestinations - 1, 1, 0, ParamRole::none, 0, dests);
        params.add(p + ".midi.channel", "99€ MIDI Channel", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, 0);
        for (int o = 0; o < e99::outs; ++o) {
            const int t = ChannelMixer::rackTrack(o);
            mixerTracks.push_back(t);
            const std::string q = mixerTrackOwner(t);
            params.add(q + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
        }
    }
    for (int g = 0; g < ChannelMixer::groupTracks; ++g) {   // the groups: a strip each, FOLD hiding their tracks' strips
        const int t = ChannelMixer::groupTrack(g);
        mixerTracks.push_back(t);
        const std::string p = mixerTrackOwner(t);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".fold", "Fold", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, g);
        params.add(p + ".colour", "Colour", ParamKind::integer, 0, 11, 1, static_cast<float>(g), ParamRole::none, g);
    }
    for (int t : mixerTracks) {
        const std::string p = mixerTrackOwner(t);
        inserts(p, ChannelMixer::trackSlot(t, 0));
        for (int b = 0; b < ChannelMixer::busCount; ++b)
            params.add(p + ".send." + static_cast<char>('a' + b), "Send", ParamKind::real, 0, 1, 0.02f, 0,
                       ParamRole::trackSend, t * ChannelMixer::busCount + b);
        for (int b = 0; b < ChannelMixer::busCount; ++b)   // each send PRE (before the fader) or POST
            params.add(p + ".pre." + static_cast<char>('a' + b), "Send Pre", ParamKind::boolean, 0, 1, 1, 0, ParamRole::outputRoute, t);
        // the strip's input: trim and phase, before its inserts
        params.add(p + ".trim", "In Trim", ParamKind::real, -20, 20, 0.5f, 0, ParamRole::trackTrim, t);
        params.add(p + ".phase", "Phase", ParamKind::boolean, 0, 1, 1, 0, ParamRole::trackTrim, t);
    }
    // a channel strip: an EQ (on, flat) and a compressor (off) after the inserts
    auto strip = [&](const std::string& owner, int stripOwner, bool eqOn) {
        const char* stages[2] = {"eq", "comp"};
        for (int stage = 0; stage < 2; ++stage) {
            const int slot = ChannelMixer::stripSlot(stripOwner, stage);
            const std::string p = owner + "." + stages[stage];
            params.add(p + ".on", stage == 0 ? "EQ" : "Comp", ParamKind::boolean, 0, 1, 1, stage == 0 && eqOn ? 1.0f : 0.0f,
                       ParamRole::fxEnable, slot);
            const fx::TypeInfo& info = fx::typeInfo(ChannelMixer::stripType(slot));
            for (int v = 0; v < fx::paramsPerSlot; ++v)
                params.add(p + ".p" + std::to_string(v + 1), info.params[static_cast<std::size_t>(v)].label, ParamKind::real, 0, 1, 0.02f,
                           info.params[static_cast<std::size_t>(v)].def, ParamRole::fxParam, slot * fx::paramsPerSlot + v);
        }
    };
    for (int b = 0; b < ChannelMixer::busCount; ++b) {
        const std::string p = std::string("bus.") + static_cast<char>('a' + b);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::busLevel, b);
        inserts(p, ChannelMixer::busSlot(b, 0));
        strip(p, b, true);
    }
    inserts("master", ChannelMixer::masterSlot(0));
    strip("master", ChannelMixer::busCount, true);
    // every track's strip: off, both stages, so it costs nothing until switched on
    for (int t : mixerTracks)
        strip(mixerTrackOwner(t), ChannelMixer::trackStripOwner(t), false);
    inserts("input", ChannelMixer::inputSlot(0));
    // The input's fader starts at OFF: the codec's input and output are one device here, and
    // a cable from one to the other would otherwise feed back the moment the app started.
    params.add("input.level", "Level", ParamKind::real, -60, 6, 0.5f, -60, ParamRole::inputMix, 0);
    params.add("input.pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::inputMix, 1);
    params.add("input.mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::inputMix, 2);
    for (int b = 0; b < ChannelMixer::busCount; ++b)
        params.add(std::string("input.send.") + static_cast<char>('a' + b), "Send", ParamKind::real, 0, 1, 0.02f, 0,
                   ParamRole::inputSend, b);
    params.add("master.level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::masterLevel, 0);

    // The MOD page: the core's LFOs and envelopes, and the routes taking them to the effects
    {
        std::vector<std::string> shapes, curves, triggers, divisions;
        for (int i = 0; i < ModEngine::shapeCount; ++i) shapes.emplace_back(ModEngine::shapeName(i));
        for (int i = 0; i < ModEngine::curveCount; ++i) curves.emplace_back(ModEngine::curveName(i));
        for (int i = 0; i < ModEngine::triggerCount; ++i) triggers.emplace_back(ModEngine::triggerName(i));
        for (int i = 0; i < ModEngine::divisionCount; ++i) divisions.emplace_back(ModEngine::divisionName(i));
        const auto r = ParamRole::coreMod;
        for (int l = 0; l < ModEngine::lfoCount; ++l) {
            const std::string p = "mod.lfo." + std::to_string(l + 1);
            params.add(p + ".shape", "Shape", ParamKind::option, 0, ModEngine::shapeCount - 1, 1, 0, r, l, shapes);
            params.add(p + ".rate", "Rate", ParamKind::real, 0, 1, 0.002f, 0.3772f, r, l);   // 1 Hz
            params.add(p + ".sync", "Sync", ParamKind::boolean, 0, 1, 1, 0, r, l);
            params.add(p + ".div", "Cycle", ParamKind::option, 0, ModEngine::divisionCount - 1, 1, 9, r, l, divisions);   // 1/4
            params.add(p + ".phase", "Phase", ParamKind::real, 0, 1, 0.01f, 0, r, l);
            params.add(p + ".width", "Width", ParamKind::real, 0, 1, 0.01f, 0.5f, r, l);
            params.add(p + ".uni", "Unipolar", ParamKind::boolean, 0, 1, 1, 0, r, l);
            params.add(p + ".retrig", "Retrig", ParamKind::boolean, 0, 1, 1, 1, r, l);
        }
        const float levels[ModEngine::maxStages] = {1.0f, 0.6f, 0.6f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        const float times[ModEngine::maxStages] = {0.25f, 0.575f, 0.619f, 0.675f, 0.575f, 0.575f, 0.575f, 0.575f};   // 10, 200, 300, 500 ms...
        for (int e = 0; e < ModEngine::envCount; ++e) {
            const std::string p = "mod.env." + std::to_string(e + 1);
            params.add(p + ".stages", "Stages", ParamKind::integer, 1, ModEngine::maxStages, 1, 4, r, e);
            params.add(p + ".trigger", "Starts", ParamKind::option, 0, ModEngine::triggerCount - 1, 1, ModEngine::bar, r, e, triggers);
            params.add(p + ".loop", "Loop", ParamKind::boolean, 0, 1, 1, 0, r, e);
            params.add(p + ".loopfrom", "Loop From", ParamKind::integer, 1, ModEngine::maxStages, 1, 2, r, e);
            params.add(p + ".sync", "Sync", ParamKind::boolean, 0, 1, 1, 0, r, e);
            for (int s = 0; s < ModEngine::maxStages; ++s) {
                const std::string q = p + ".s" + std::to_string(s + 1);
                params.add(q + ".level", "Level", ParamKind::real, 0, 1, 0.01f, levels[s], r, e);
                params.add(q + ".time", "Time", ParamKind::real, 0, 1, 0.002f, times[s], r, e);
                params.add(q + ".div", "Length", ParamKind::option, 0, ModEngine::divisionCount - 1, 1, 12, r, e, divisions);   // 1/8
                params.add(q + ".bend", "Bend", ParamKind::real, -1, 1, 0.02f, 0, r, e);
                params.add(q + ".curve", "Curve", ParamKind::option, 0, ModEngine::curveCount - 1, 1, 0, r, e, curves);
            }
        }
        const std::vector<std::string> sources = {"OFF", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "ENV 1", "ENV 2", "ENV 3", "ENV 4"};
        for (int k = 0; k < ModEngine::routeCount; ++k) {
            const std::string p = "mod.route." + std::to_string(k + 1);
            params.add(p + ".src", "Source", ParamKind::option, 0, 8, 1, 0, r, k, sources);
            params.add(p + ".slot", "Effect", ParamKind::integer, -1, CellRack::polySlot(CellRack::cellCount) - 1, 1, -1, r, k);   // past the slots: the drones, the POLY page's synths, the drum machines
            params.add(p + ".param", "Value", ParamKind::integer, 0, std::max({fx::paramsPerSlot, static_cast<int>(Drone::valueCount), fx::cellParams}) - 1, 1, 0, r, k);   // a cell: its index
            params.add(p + ".depth", "Depth", ParamKind::real, -1, 1, 0.01f, 0.5f, r, k);
        }
    }

    XyPad::registerParams(params);   // the small screen's X/Y pad: its point (a MOD source) and its settings

    // The two 303s: knobs as 0..1 positions (Tb303 maps them to their units), their place in
    // the mix, and the 16 steps of each pattern, so all of it lives in a session.
    for (int v = 0; v < Engine::tb303Count; ++v) {
        const std::string p = "tb303." + std::to_string(v + 1);
        for (int k = 0; k < Tb303::paramCount; ++k) {
            if (k == Tb303::model) {
                // which 303 it is: PURE, DEVILFISH or MODDEDOUT - the same sequencer, a different
                // engine and panel. The values are the ones sessions saved as 303 (now DEVILFISH,
                // whose mods that panel had) and MO.
                static constexpr int firstModel[4] = {Tb303::pure, Tb303::devilFish, Tb303::moddedOut, Tb303::pure};
                params.add(p + ".model", "Model", ParamKind::option, 0, 2, 1, static_cast<float>(firstModel[v % 4]), ParamRole::tb303Knob,
                           v * Tb303::paramCount + k, {"DEVILFISH", "MODDEDOUT", "PURE"});
                continue;
            }
            const int n = Tb303::positions(k);   // a switch steps between its positions
            params.add(p + "." + Tb303::key(k), Tb303::label(k), ParamKind::real, 0, 1, n > 0 ? 1.0f / static_cast<float>(n - 1) : 0.005f,
                       Tb303::defaultPosition(k), ParamRole::tb303Knob, v * Tb303::paramCount + k);
        }
        // its panel, light or dark
        params.add(p + ".look", "Look", ParamKind::option, 0, 1, 1, static_cast<float>(v % 2), ParamRole::none, v, {"LIGHT", "DARK"});
        // POWER: off is not just muted - the voice is not run at all, to save the CPU
        params.add(p + ".power", "Power", ParamKind::boolean, 0, 1, 1, 1, ParamRole::none, v);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::tb303Mix, v * 3);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::tb303Mix, v * 3 + 1);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Mix, v * 3 + 2);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Mix, v * 3 + 2);   // its strip's
        for (int s = 0; s < Tb303::steps; ++s) {
            const std::string q = p + ".step." + std::to_string(s + 1);
            const int base = (v * Tb303::steps + s) * 6;
            params.add(q + ".key", "Key", ParamKind::integer, 0, 12, 1, 0, ParamRole::tb303Step, base);
            params.add(q + ".oct", "Octave", ParamKind::integer, -1, 1, 1, 0, ParamRole::tb303Step, base + 1);
            params.add(q + ".accent", "Accent", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 2);
            params.add(q + ".slide", "Slide", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 3);
            params.add(q + ".gate", "Gate", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 4);
            params.add(q + ".tie", "Tie", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 5);
        }
        // which of its patterns it plays, the random generator's settings, and its MIDI out
        params.add(p + ".pattern", "Pattern", ParamKind::integer, 0, Tb303Bank::patterns - 1, 1, 0, ParamRole::none, v);
        params.add(p + ".rand.root", "Root", ParamKind::integer, 0, 11, 1, 0, ParamRole::none, v);
        params.add(p + ".rand.scale", "Scale", ParamKind::integer, 0, 4095, 1, 0x5AD, ParamRole::none, v);
        params.add(p + ".rand.oct", "Octaves", ParamKind::integer, 0, 7, 1, 2, ParamRole::none, v);
        params.add(p + ".rand.note", "Note", ParamKind::real, 0, 1, 0.01f, 1.0f, ParamRole::none, v);
        params.add(p + ".rand.gate", "Gate", ParamKind::real, 0, 1, 0.01f, 0.75f, ParamRole::none, v);
        params.add(p + ".rand.slide", "Slide", ParamKind::real, 0, 1, 0.01f, 0.2f, ParamRole::none, v);
        params.add(p + ".rand.accent", "Accent", ParamKind::real, 0, 1, 0.01f, 0.3f, ParamRole::none, v);
        params.add(p + ".rand.seed", "Seed", ParamKind::integer, 1, 9999, 1, 1, ParamRole::none, v);
        std::vector<std::string> destinations;
        for (int d = 0; d < MidiHub::allDestinations; ++d)
            destinations.emplace_back(MidiHub::destinationName(d));
        params.add(p + ".midi.dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1, 0,
                   ParamRole::none, v, destinations);
        params.add(p + ".midi.channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, static_cast<float>(v + 1), ParamRole::none, v);
    }

    // Each board voice's MIDI OUT: where the roll on it, and the 1601 when it plays it, send
    // their notes. ODDY is the board itself, as before; anything else takes them to MIDI hardware.
    {
        std::vector<std::string> destinations;
        for (int d = 0; d < MidiHub::allDestinations; ++d)
            destinations.emplace_back(MidiHub::destinationName(d));
        for (int v = 0; v < SynthPlayer::voiceCount; ++v) {
            const std::string p = "synth.v" + std::to_string(v + 1) + ".midi";
            params.add(p + ".dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1,
                       static_cast<float>(MidiHub::oddy), ParamRole::none, v, destinations);
            params.add(p + ".channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, static_cast<float>(v + 1), ParamRole::none, v);
        }
    }
}

SequencerView& App::viewOfTrack(int /*track*/)
{
    return x0xView;   // every kind of track is on the x0x screen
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

void App::registerModSignals()
{
    // what the MOD matrix reads besides the controls: the core's LFOs and envelopes as they
    // move (not their settings, which are destinations), then the clock, audio, sequencer and
    // 303 signals the visualizer reads too
    std::vector<ModMatrix::Endpoint> list;
    for (int i = 0; i < ModEngine::lfoCount; ++i)
        list.push_back({"sig:lfo." + std::to_string(i + 1), "LFO " + std::to_string(i + 1)});
    for (int i = 0; i < ModEngine::envCount; ++i)
        list.push_back({"sig:env." + std::to_string(i + 1), "ENV " + std::to_string(i + 1)});
    auto signals = std::make_shared<std::unordered_map<std::string, int>>();
    for (int i = 0; i < modSources.count(); ++i) {
        const ModSource& s = modSources.at(i);
        if (s.param || !modSources.listed(i)) continue;   // the parameters: settings, not signals; a controller that has gone
        (*signals)[s.key] = i;
        const bool named = s.group == "SEQUENCER" || s.group == "303";   // "TRK 3 HIT", "303-1 NOTE" say what they are
        list.push_back({"sig:" + s.key, named ? s.label : s.group + " " + s.label});
    }
    ModMatrix::setSignals(std::move(list), [this, signals](const std::string& key) -> float {
        const std::string name = key.substr(4);
        const bool lfo = name.rfind("lfo.", 0) == 0;
        if (lfo || name.rfind("env.", 0) == 0) {
            const int n = std::atoi(name.c_str() + 4) - 1;
            if (n < 0 || n >= (lfo ? ModEngine::lfoCount : ModEngine::envCount)) return -1.0f;
            const float v = engine.mods().value(lfo ? n : ModEngine::lfoCount + n);
            if (!lfo) return std::clamp(v, 0.0f, 1.0f);
            const Parameter* uni = params.find("mod.lfo." + std::to_string(n + 1) + ".uni");
            return std::clamp(uni && uni->boolValue() ? v : 0.5f + 0.5f * v, 0.0f, 1.0f);   // -1..1 to 0..1
        }
        const auto it = signals->find(name);
        return it == signals->end() ? -1.0f : modSources.value(it->second);
    });
}

void App::pollPads()
{
    if (pads.read(padsNow, padsVersion)) {   // one came or went: its controls on the lists, or off them
        std::vector<ModSource> list;
        for (const BtPads::Device& d : padsNow) {
            std::string name = d.name;
            for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            for (const BtPads::Control& c : d.controls) list.push_back({c.key, c.label, name, nullptr, true});
        }
        modSources.setControllers(list);
        video.resolveSources();
        registerModSignals();
    }
    std::size_t i = 0;
    for (const BtPads::Device& d : padsNow)
        for (const BtPads::Control& c : d.controls) modSources.setController(i++, c.value);
}

void App::movePad()
{
    xyPad.update(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), transport.tick(),
                 transport.isPlaying(), transport.tempo());   // spring, ball, take
}

void App::runModulation()
{
    if (modMatrix.routes().empty())
        return;
    ModMatrix::ControlInputs in;
    if (modMatrix.usesControls()) {
        controlProbe.want(modMatrix.usesHat());   // keeps the buses a route needs reading, and only those
        const ControlProbe::Snapshot s = controlProbe.snapshot();
        in.neoSlider = s.neoPresent;
        in.neo = static_cast<float>(s.neoValue) / 1023.0f;
        // each input scaled from its usable range (SETTINGS > CONTROL), not the converter's span
        in.joystick = s.adcPresent;
        for (std::size_t c = 0; c < in.ads.size() && c < s.adc.size(); ++c)
            in.ads[c] = adcCalibration.normalize("ads.a" + std::to_string(c), s.adc[c].millivolts / 1000.0, s.adcFullScale);
        in.hat = s.hatPresent;
        for (std::size_t c = 0; c < in.hatIn.size() && c < s.hatVolts.size(); ++c)
            in.hatIn[c] = adcCalibration.normalize("hat.ad" + std::to_string(c), s.hatVolts[c], 5.0);
    }
    ModMatrix::ControlOutputs out;
    modMatrix.evaluate(params, in, out);
    if (out.ledSet[0] || out.ledSet[1] || out.ledSet[2]) {
        const auto byte = [&](int c) {
            return out.ledSet[static_cast<std::size_t>(c)]
                       ? static_cast<unsigned char>(std::lround(out.led[static_cast<std::size_t>(c)] * 255.0f)) : 0;
        };
        controlProbe.setNeoColour(byte(0), byte(1), byte(2));
    }
    for (int c = 0; c < 2; ++c) {
        const std::size_t i = static_cast<std::size_t>(c);
        if (out.dacSet[i] && std::fabs(out.dac[i] - dacSent[i]) > 1.0f / 65536.0f) {
            controlProbe.setDac(c, out.dac[i] * ControlProbe::dacFullScale);
            dacSent[i] = out.dac[i];
        }
    }
}

void App::loadFonts(float size)
{
    // Every font shipped next to the binary is loaded once; choosing one in the settings
    // is then only a matter of which is the default. ImGui 1.92 rasterises glyphs as they
    // are needed, so the ones never shown cost nothing.
    ImGuiIO& io = ImGui::GetIO();
    char* basePath = SDL_GetBasePath();
    const std::filesystem::path dir = std::filesystem::path(basePath ? basePath : "./") / "fonts";
    SDL_free(basePath);
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".ttf")
            files.push_back(it->path());
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path& file : files)
        if (ImFont* font = io.Fonts->AddFontFromFileTTF(file.string().c_str(), size))
            fonts.emplace_back(file.filename().string(), font);
    for (const auto& [name, font] : fonts)
        if (name == "Cousine-Regular.ttf") Theme::mono = font;   // the readouts' digits, all one width
    if (fonts.empty()) {
        std::fprintf(stderr, "no fonts in %s, using the built-in one\n", dir.string().c_str());
        io.Fonts->AddFontDefault();
        return;
    }
    useFont(defaultFont);
}

void App::useFont(const std::string& file)
{
    const std::string wanted = file.empty() ? std::string(defaultFont) : file;
    for (const auto& [name, font] : fonts)
        if (name == wanted) {
            ImGui::GetIO().FontDefault = font;
            return;
        }
    if (!fonts.empty())
        ImGui::GetIO().FontDefault = fonts.front().second;
}

void App::pushDrones()
{
    for (int i = 0; i < Engine::droneCount; ++i) {
        Drone& d = engine.drone(i);
        const std::string q = "drone." + std::to_string(i + 1);
        const auto get = [&](const std::string& id, float fallback) {
            const Parameter* p = params.find(q + id);
            return p ? p->value() : fallback;
        };
        d.on.store(get(".on", 0) >= 0.5f);
        d.mode.store(static_cast<int>(get(".mode", 0)));
        d.scanMode.store(static_cast<int>(get(".scanmode", 0)));
        d.window.store(static_cast<int>(get(".window", 0)));
        d.quantize.store(static_cast<int>(get(".quantize", 0)));
        d.chord.store(static_cast<int>(get(".chord", 0)));
        d.voices.store(static_cast<int>(get(".voices", 1)));
        d.sync.store(get(".sync", 0) >= 0.5f);
        d.division.store(static_cast<int>(get(".div", 1)));
        d.keys.store(get(".keys", 0) >= 0.5f);
        const Parameter* src = params.find(q + ".src");
        d.live.store(src && src->intValue() == static_cast<int>(src->options().size()) - 1);   // LIVE INPUT
        for (int k = 0; k < Drone::valueCount; ++k) {
            std::string key = Drone::valueName(k);
            for (char& ch : key) ch = ch == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            d.setValue(k, get(".v." + key, d.valueOf(k)));
        }
    }
    // the SWARM synth, the drones' next track
    Swarmatron& s = engine.swarm();
    const std::string q = "drone." + std::to_string(Engine::droneCount + 1);
    const auto get = [&](const std::string& id, float fallback) {
        const Parameter* p = params.find(q + id);
        return p ? p->value() : fallback;
    };
    s.on.store(get(".on", 0) >= 0.5f);
    for (int k = 0; k < Swarmatron::knobCount; ++k) s.setKnob(k, get(std::string(".v.") + Swarmatron::knobKey(k), s.knob(k)));
    for (int v = 0; v < Swarmatron::voiceCount; ++v) {
        s.voiceOn[static_cast<std::size_t>(v)].store(get(".voice" + std::to_string(v + 1), 1) >= 0.5f);
        s.trim[static_cast<std::size_t>(v)].store(get(".trim" + std::to_string(v + 1), 0));
    }
    s.tracking.store(get(".track", 1) >= 0.5f);
    s.cross.store(get(".cross", 0) >= 0.5f);
    s.trigA.store(get(".triga", 1) >= 0.5f);
    s.trigB.store(get(".trigb", 0) >= 0.5f);
    s.sine.store(get(".wave", 0) >= 0.5f);
    s.pitchRibbon.store(get(".pitch", 0.3f));
    s.swarmRibbon.store(get(".swarm", 0.0f));
}

void App::pushProOneMemory(int i)
{
    ProOneCell& synth = engine.proOne(i);
    const std::string q = "proone." + std::to_string(i + 1) + ".";
    // the memory, where the parameters say something else than the synth has (a session
    // loaded) - not while what it recorded is still on its way into them, or being copied
    if (proOneSyncing || synth.memoryVersion() != proOneMemSeen[static_cast<std::size_t>(i)]) return;
    std::array<int, ProOne::memorySize> have{}, want{};
    int l1 = 0, l2 = 0;
    synth.memory(have, l1, l2);
    const Parameter* s1 = params.find(q + "seq1");
    const Parameter* s2 = params.find(q + "seq2");
    int w1 = s1 ? s1->intValue() : l1, w2 = s2 ? s2->intValue() : l2;
    for (int k = 0; k < ProOne::memorySize; ++k) {
        const Parameter* m = params.find(q + "mem" + std::to_string(k + 1));
        want[static_cast<std::size_t>(k)] = m ? m->intValue() : have[static_cast<std::size_t>(k)];
    }
    if (want != have || w1 != l1 || w2 != l2) synth.setMemory(want, w1, w2);
}

void App::pushMc202()
{
    Mc202& m = engine.mc202();
    if (const Parameter* on = params.find("mc202.1.on")) m.on.store(on->boolValue(), std::memory_order_relaxed);
    for (int c = 0; c < Mc202::controlCount; ++c)
        if (const Parameter* v = params.find(std::string("mc202.1.") + Mc202::spec(c).key)) m.set(c, v->value());
}

void App::pushPartials()
{
    Additive& a = engine.partials();
    if (const Parameter* on = params.find("partials.1.on")) {
        if (a.on.load() && !on->boolValue()) a.allNotesOff();
        a.on.store(on->boolValue(), std::memory_order_relaxed);
    }
    for (int k = 0; k < Additive::knobCount; ++k)
        if (const Parameter* v = params.find(std::string("partials.1.") + Additive::spec(k).key)) a.set(k, v->value());
}

void App::pushSynth(int kind, int index)
{
    const std::string q = synths::owner(kind, index) + ".";
    InstrumentCell& cell = engine.synth(kind, index);
    if (const Parameter* on = params.find(q + "on")) {
        if (cell.control(cell::ctlOn) >= 0.5f && !on->boolValue()) cell.allNotesOff();
        cell.control(cell::ctlOn, on->boolValue() ? 1.0f : 0.0f);
    }
    const auto push = [&](auto& synth) {
        using Synth = typename std::decay_t<decltype(synth)>::Synth;
        for (int c = 0; c < Synth::controlCount; ++c)
            if (const Parameter* v = params.find(q + Synth::spec(c).key)) synth.set(c, v->value());
    };
    switch (kind) {
    case synths::proOne:
        push(engine.proOne(index));
        pushProOneMemory(index);
        break;
    case synths::wasp: push(engine.wasp(index)); break;
    case synths::pif: push(engine.pif(index)); break;
    case synths::lama: push(engine.lama(index)); break;
    default: push(engine.laika(index)); break;
    }
}

void App::mc202Out()
{
    // CH-2 (or CH-1, swapped): each note at the moment its frame is heard, on its MIDI OUT
    Mc202& m = engine.mc202();
    const Parameter* dest = params.find("mc202.1.midi.dest");
    const Parameter* channel = params.find("mc202.1.midi.channel");
    const int d = dest ? dest->intValue() : 0;
    const int ch = channel ? std::clamp(channel->intValue(), 1, 16) : 1;
    Mc202::OutEvent e;
    while (m.popOut(e)) {
        if (d <= 0) continue;
        const unsigned char status = static_cast<unsigned char>((e.velocity ? 0x90 : 0x80) | (ch - 1));
        midiHub.send(d, {status, e.note, static_cast<unsigned char>(e.velocity ? e.velocity : 64)}, secondsUntilHeard(static_cast<double>(e.frame)));
    }
}

void App::pushTascam()
{
    // the strips: a linked input pair's first strip drives both its channels
    for (int c = 0; c < Tascam::channels; ++c) {
        int from = c;
        bool stereo = false;
        if (c % 2 == 1 && engine.inputStrip(c - 1, stereo) && stereo) from = c - 1;
        const std::string q = "in." + std::to_string(from + 1) + ".hw.";
        for (int f = 0; f < Tascam::fieldCount; ++f)
            if (const Parameter* v = params.find(q + Tascam::fieldKey(static_cast<Tascam::Field>(f))))
                tascam.set(c, static_cast<Tascam::Field>(f), v->intValue());
        if (const Parameter* mon = params.find("in." + std::to_string(from + 1) + ".mon"))   // its monitor level, in dB
            tascam.set(c, Tascam::fader, Tascam::faderFromDb(mon->value()));
        // a linked pair is stereo in the hardware mix: its pan a balance - left hard left and right
        // hard right in the middle, both moving over as it turns
        if (from != c || (c % 2 == 0 && engine.inputStrip(c, stereo) && stereo)) {
            if (const Parameter* pan = params.find("in." + std::to_string(from + 1) + ".hw.pan")) {
                const int b = pan->intValue();
                tascam.set(c, Tascam::pan, c == from ? std::min(255, 2 * std::max(0, b - 127)) : std::max(0, 255 - 2 * std::max(0, 127 - b)));
            }
        }
    }
    // SOLO: while any input is soloed, the others are muted in the hardware mix
    bool anySolo = false;
    for (int c = 0; c < Tascam::channels; ++c)
        if (const Parameter* s = params.find("in." + std::to_string(c + 1) + ".monsolo")) anySolo = anySolo || s->boolValue();
    if (anySolo)
        for (int c = 0; c < Tascam::channels; ++c) {
            int from = c;
            bool stereo = false;
            if (c % 2 == 1 && engine.inputStrip(c - 1, stereo) && stereo) from = c - 1;
            const Parameter* s = params.find("in." + std::to_string(from + 1) + ".monsolo");
            const Parameter* m = params.find("in." + std::to_string(from + 1) + ".hw.mute");
            tascam.set(c, Tascam::mute, (m && m->boolValue()) || !(s && s->boolValue()) ? 1 : 0);
        }
    static constexpr const char* masterKeys[Tascam::masterCount] = {"master", "mastermute", "bypass", "bussout"};
    for (int m = 0; m < Tascam::masterCount; ++m)
        if (const Parameter* v = params.find(std::string("tascam.") + masterKeys[m])) tascam.setMaster(static_cast<Tascam::Master>(m), v->intValue());
    if (const Parameter* mon = params.find("tascam.mon")) tascam.setMaster(Tascam::masterFader, Tascam::faderFromDb(mon->value()));
    for (int o = 0; o < Tascam::outputs; ++o)
        if (const Parameter* v = params.find("tascam.route." + std::to_string(o + 1))) tascam.setRoute(o, v->intValue());
}

void App::pushOutputs()
{
    const Parameter* main = params.find("out.main");
    const Parameter* phones = params.find("out.phonesmaster");
    engine.setOutputPairs(main ? main->intValue() : 0, phones && phones->boolValue() ? 0 : -1);
    if (const Parameter* mxr = params.find("out.mixermaster")) engine.setMixerMaster(mxr->intValue() - 1);
    for (int k = 0; k < ChannelMixer::maxOutputs / 2; ++k) {   // the output strips' faders and CUT
        const Parameter* level = params.find("out." + std::to_string(k + 1) + ".level");
        const Parameter* mute = params.find("out." + std::to_string(k + 1) + ".mute");
        const float db = level ? level->value() : 0.0f;
        const float g = (mute && mute->boolValue()) || db <= -59.5f ? 0.0f : std::pow(10.0f, db / 20.0f);
        engine.setOutputGain(2 * k, g);
        engine.setOutputGain(2 * k + 1, g);
    }
    for (int t = 0; t < ChannelMixer::trackCount; ++t) {
        const std::string p = mixerTrackOwner(t);
        if (const Parameter* o = params.find(p + ".out")) engine.setTrackOut(t, o->intValue());
        const Parameter* g = params.find(p + ".group");
        engine.setTrackGroup(t, g ? g->intValue() - 1 : -1);
        for (int b = 0; b < ChannelMixer::busCount; ++b)
            if (const Parameter* pre = params.find(p + ".pre." + static_cast<char>('a' + b))) engine.setSendPre(t, b, pre->boolValue());
    }
    for (int b = 0; b < ChannelMixer::busCount; ++b)
        if (const Parameter* o = params.find(std::string("bus.") + static_cast<char>('a' + b) + ".out")) engine.setBusOut(b, o->intValue());
}

void App::proOneMemory()
{
    // what a Pro-One recorded, into its parameters - so a session keeps it
    for (int i = 0; i < synths::each; ++i) {
        ProOneCell& synth = engine.proOne(i);
        const unsigned v = synth.memoryVersion();
        if (v == proOneMemSeen[static_cast<std::size_t>(i)]) continue;
        std::array<int, ProOne::memorySize> notes{};
        int l1 = 0, l2 = 0;
        synth.memory(notes, l1, l2);
        const std::string q = "proone." + std::to_string(i + 1) + ".";
        proOneSyncing = true;
        if (Parameter* s1 = params.find(q + "seq1")) s1->set(static_cast<float>(l1));
        if (Parameter* s2 = params.find(q + "seq2")) s2->set(static_cast<float>(l2));
        for (int k = 0; k < ProOne::memorySize; ++k)
            if (Parameter* m = params.find(q + "mem" + std::to_string(k + 1))) m->set(static_cast<float>(notes[static_cast<std::size_t>(k)]));
        proOneSyncing = false;
        proOneMemSeen[static_cast<std::size_t>(i)] = v;
    }
}

void App::updateDroneSources()
{
    // what each drone plays: a built-in table, or a loop in a rack (made again when the loop is
    // edited - an edit is a new loop - or the frame size changes)
    const float rate = static_cast<float>(engine.sampleRate() > 0 ? engine.sampleRate() : 48000);
    for (int i = 0; i < Engine::droneCount; ++i) {
        Drone& d = engine.drone(i);
        d.collect(ImGui::GetTime());
        const std::string q = "drone." + std::to_string(i + 1);
        const Parameter* src = params.find(q + ".src");
        const Parameter* frame = params.find(q + ".frame");
        if (!src || !frame) continue;
        const int pick = src->intValue();
        const int frameLen = Drone::frameSize(frame->intValue());
        Looper::LoopPtr loop;
        if (pick > Drone::builtinCount) {
            const int index = pick - Drone::builtinCount - 1, rack = index / 16, slot = index % 16;
            const std::vector<Looper::LoopPtr> list = engine.looper().loops(rack);
            if (engine.looper().rackActive(rack) && slot < static_cast<int>(list.size())) loop = list[static_cast<std::size_t>(slot)];
        }
        DroneWanted& w = droneWanted[static_cast<std::size_t>(i)];
        if (w.pick == pick && w.loop == loop.get() && w.frame == frameLen) continue;
        w.pick = pick, w.loop = loop.get(), w.frame = frameLen;
        if (pick == static_cast<int>(src->options().size()) - 1) d.setSource(nullptr);   // LIVE INPUT: the ring, not a source
        else if (pick >= 1 && pick <= Drone::builtinCount) d.setSource(Drone::builtin(pick - 1, rate));
        else if (loop) d.setSource(Drone::fromLoop(loop, frameLen, rate));
        else d.setSource(nullptr);
    }
}

void App::pushCoreMods()
{
    ModEngine& m = engine.mods();
    const auto get = [this](const std::string& id, float fallback) {
        const Parameter* q = params.find(id);
        return q ? q->value() : fallback;
    };
    for (int l = 0; l < ModEngine::lfoCount; ++l) {
        const std::string p = "mod.lfo." + std::to_string(l + 1);
        ModEngine::Lfo& o = m.lfo[static_cast<std::size_t>(l)];
        o.shape.store(static_cast<int>(get(p + ".shape", 0)));
        o.hz.store(0.01f * std::pow(200000.0f, get(p + ".rate", 0.377f)));
        o.sync.store(get(p + ".sync", 0) >= 0.5f);
        o.division.store(static_cast<int>(get(p + ".div", 9)));
        o.phase.store(get(p + ".phase", 0));
        o.width.store(get(p + ".width", 0.5f));
        o.unipolar.store(get(p + ".uni", 0) >= 0.5f);
        o.retrigger.store(get(p + ".retrig", 1) >= 0.5f);
    }
    for (int e = 0; e < ModEngine::envCount; ++e) {
        const std::string p = "mod.env." + std::to_string(e + 1);
        ModEngine::Env& o = m.env[static_cast<std::size_t>(e)];
        o.stages.store(static_cast<int>(get(p + ".stages", 4)));
        o.trigger.store(static_cast<int>(get(p + ".trigger", ModEngine::bar)));
        o.loop.store(get(p + ".loop", 0) >= 0.5f);
        o.loopFrom.store(static_cast<int>(get(p + ".loopfrom", 2)) - 1);
        o.sync.store(get(p + ".sync", 0) >= 0.5f);
        for (int s = 0; s < ModEngine::maxStages; ++s) {
            const std::string q = p + ".s" + std::to_string(s + 1);
            ModEngine::Stage& st = o.stage[static_cast<std::size_t>(s)];
            st.level.store(get(q + ".level", 0));
            st.seconds.store(0.001f * std::pow(10000.0f, get(q + ".time", 0.5f)));
            st.division.store(static_cast<int>(get(q + ".div", 12)));
            st.bendAmount.store(get(q + ".bend", 0));
            st.curve.store(static_cast<int>(get(q + ".curve", 0)));
        }
    }
    for (int k = 0; k < ModEngine::routeCount; ++k) {
        const std::string p = "mod.route." + std::to_string(k + 1);
        ModEngine::Route& o = m.route[static_cast<std::size_t>(k)];
        o.slot.store(static_cast<int>(get(p + ".slot", -1)));
        o.param.store(static_cast<int>(get(p + ".param", 0)));
        o.depth.store(get(p + ".depth", 0));
        o.source.store(static_cast<int>(get(p + ".src", 0)) - 1);   // after the rest, so a route is whole when it goes on
    }
}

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

void App::listenControls()
{
    // the controllers: every device whose IN is enabled and marked CONTROL
    std::vector<std::string> control;
    for (int s = 0; s < MidiHub::maxDevices; ++s)
        if (prefs.get(MidiHub::deviceKey(s, ".in")) == "1" && prefs.get(MidiHub::deviceKey(s, ".control")) == "1")
            control.push_back(prefs.get(MidiHub::deviceKey(s)));
    if (midiControl) midiControl->listen(control);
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
                else if (status == 0xb0 && d1 == 1 && (k == synths::proOne || k == synths::lama)) {   // the monk's is his vibrato
                    if (Parameter* w = params.find(synths::owner(k, i) + (k == synths::lama ? ".vibdepth" : ".wheel"))) w->set(static_cast<float>(d2) / 127.0f);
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

bool App::restoreLastSession()
{
    // Autosaves are ordered by their own sequence number, not the clock: the Pi has no
    // battery-backed clock, so file times before NTP has run can be anything. The ring is
    // written whenever the state changes and at shutdown, so its newest entry is the last
    // state used. A damaged one is skipped for the one before it.
    std::string body;
    std::string from;
    for (const SessionStore::Entry& entry : sessionStore.autosaves())
        if (entry.valid && SessionStore::read(entry.path, body)) {
            from = entry.path;
            break;
        }
    if (from.empty()) {  // never autosaved: the newest named save, if any
        std::int64_t newest = -1;
        for (const SessionStore::Entry& entry : sessionStore.sessions())
            if (entry.valid && entry.time > newest) {
                newest = entry.time;
                from = entry.path;
            }
        if (from.empty() || !SessionStore::read(from, body))
            return false;
    }
    applySession(body);
    std::printf("session: restored %s\n", from.c_str());
    return true;
}

void App::autosave()
{
    std::string body;
    if (sessionStore.active() && session.captureIfChanged(body)) {
        sessionStore.pushAutosave(std::move(body));
        stateChanged = true;
    }
}

void App::updateSessions()
{
    const std::string path = sessionDialog.takeOpenRequest();
    if (!path.empty()) {
        std::string body;
        if (SessionStore::read(path, body)) {
            autosave();  // whatever was playing stays recoverable from the ring
            applySession(body);
        } else {
            std::fprintf(stderr, "session: %s is damaged\n", path.c_str());
        }
    }

    if (sessionDialog.takeEmptyRequest()) {
        autosave();  // what was there stays recoverable from the ring
        session.applyEmpty();
    }

    const auto now = std::chrono::steady_clock::now();
    if (now >= nextAutosave) {
        nextAutosave = now + std::chrono::seconds(options.autosaveSeconds);
        autosave();
    }
}

std::string App::writeTrackSfz(int slot, int machine, int filterType)
{
    if (machine < 0 || machine >= static_cast<int>(packs.machines().size()))
        return {};
    const std::string& source = packs.machines()[static_cast<std::size_t>(machine)].sfzPath;
    std::ifstream in(source);
    if (!in)
        return {};

    // Copy the machine SFZ verbatim and, unless the filter is OFF, inject the chosen filter right
    // after <global> (its cutoff/resonance then follow CC 74/71). The per-track file is written into
    // the machine's own directory so the relative default_path (wav/) still resolves - liquidsfz
    // joins default_path onto the SFZ file's directory, so an absolute path there does not work.
    std::ostringstream out;
    std::string line;
    while (std::getline(in, line)) {
        out << line << '\n';
        // step level (CC 76, full by default) and a +-12 semitone pitch bend for the step pitch
        if (line == "<control>")
            out << "set_cc" << kCcLevel << "=127\n";
        if (line == "<global>")
            out << "amplitude_oncc" << kCcLevel << "=100 bend_up=1200 bend_down=-1200\n";
        if (line == "<global>" && filterType > 0) {
            const char* type = filterType == 1 ? "lpf_2p" : filterType == 2 ? "hpf_2p" : "bpf_2p";
            out << "fil_type=" << type << " cutoff=50 cutoff_oncc74=9600 resonance=0 resonance_oncc71=18\n";
        }
    }

    const std::string path =
        (std::filesystem::path(source).parent_path() / ("track" + std::to_string(slot) + ".sfz")).string();
    std::ofstream file(path);
    if (!file)
        return {};
    file << out.str();
    return file.good() ? path : std::string{};
}

void App::sendTrackSampleCc(int track)
{
    if (!engine.isRunning())
        return;
    const int slot = Sequencer::slotOf(track);
    engine.sampleCc(slot, kCcCutoff, toCc(params.at(trackParamIndex(track, pCutoff))));
    engine.sampleCc(slot, kCcReso, toCc(params.at(trackParamIndex(track, pReso))));
    engine.sampleCc(slot, kCcAttack, toCc(params.at(trackParamIndex(track, pEnvA))));
    engine.sampleCc(slot, kCcDecay, toCc(params.at(trackParamIndex(track, pEnvD))));
    engine.sampleCc(slot, kCcSustain, toCc(params.at(trackParamIndex(track, pEnvS))));
    engine.sampleCc(slot, kCcRelease, toCc(params.at(trackParamIndex(track, pEnvR))));
}

bool App::saveScreenshot() const { return saveScreenshotTo(options.screenshotPath); }

void App::screenshotRequest(int frame)
{
    const char* home = std::getenv("HOME");
    if (!home) return;
    const std::string dir = std::string(home) + "/twonk/";
    if (shotFrames > 0) {   // switched: a few frames drawn, then the shot (taken in drawFrame), then back
        if (--shotFrames == 0) shotNow = true;
        return;
    }
    if (shotNow) return;
    if (frame % 30 != 0) return;
    std::ifstream in(dir + "screenshot.request");
    if (!in) return;
    std::string view, word;
    int tab = -1;
    in >> view >> word;
    in.close();
    if (view == "SET") {   // SET <parameter> <value>, a line each: no shot
        std::ifstream again(dir + "screenshot.request");
        std::string id;
        float value = 0.0f;
        while (again >> view >> id >> value) {
            Parameter* p = view == "SET" ? params.find(id) : nullptr;
            if (p) p->set(value);
            std::printf("request: %s %s %g\n", p ? "set" : "no parameter", id.c_str(), static_cast<double>(p ? p->value() : value));
        }
        std::fflush(stdout);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "DRUMTAB") {   // DRUMTAB <steps>: X0xView::script's, such as 1 or cell:tr707; no shot
        x0xView.script(word);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "TRANSPORT") {   // TRANSPORT 1 | 0: start, stop
        if (word == "1") transport.play();
        else transport.stop();
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "ROLL" && !word.empty()) {   // ROLL <steps> <rows>: its zoom; no shot
        std::ifstream again(dir + "screenshot.request");
        int steps = 16, rows = 36;
        again >> view >> steps >> rows;
        rollView.setZoom(steps, rows);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "REC") {   // REC <kind> <number> step|live|off [0 one, 1 two voices, 2 poly] [lane]: its page shown and armed; no shot
        std::ifstream again(dir + "screenshot.request");
        std::string kind, mode;
        int number = 0, two = 0, lane = 0;
        again >> view >> kind >> number >> mode >> two >> lane;
        rec::Recorder& recorder = rec::Recorder::get();
        for (const auto& s : noteSources.all())
            if (kind == NoteSource::kindWord(s->kind) && number == s->number) {
                menuBar.select(s->name().c_str());
                recorder.arm(s->kind == NoteSource::roll ? "roll.0" : s->owner(), mode == "step" ? rec::step : mode == "live" ? rec::live : rec::off);
                recorder.setCount(two + 1);
                if (mode == "clear") synthPlayer.pattern(0).clear();
                recorder.setLane(lane);
            }
        std::printf("request: recording %s\n", recorder.active() ? recorder.owner().c_str() : "nothing");
        for (const SynthPattern::Note& n : synthPlayer.pattern(0).notes()) std::printf("request: roll 1: note %d on step %d, %d long\n", n.pitch, n.start() + 1, n.length());
        std::fflush(stdout);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "SOURCE") {   // SOURCE <kind> <number> [add | remove | a line it is saved as]: set, and how it is doing; no shot
        std::ifstream again(dir + "screenshot.request");
        for (std::string line; std::getline(again, line);) {
            std::istringstream fields(line);
            std::string kind, rest;
            int number = 0;
            fields >> view >> kind >> number;
            std::getline(fields >> std::ws, rest);
            int kindOf = 0;
            while (kindOf < NoteSource::kindCount && kind != NoteSource::kindWord(kindOf)) ++kindOf;
            if (view == "SOURCE" && rest == "add") {
                noteSources.add(kindOf);
                continue;
            }
            if (view == "SOURCE" && rest == "remove") {
                noteSources.remove(noteSources.find(kindOf, number));
                continue;
            }
            for (const auto& s : noteSources.all()) {
                if (view != "SOURCE" || kind != NoteSource::kindWord(s->kind) || number != s->number) continue;
                if (!rest.empty()) s->load(rest);
                std::printf("request: %s: %s\n", s->name().c_str(), s->status().c_str());
            }
        }
        std::fflush(stdout);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (word == "FX") {   // MIX FX <target>: an effects page, left open
        std::string target;
        std::ifstream again(dir + "screenshot.request");
        again >> view >> word >> target;
        mixerView.openEffects(target == "MIX" ? MixerView::mixEffects() : std::atoi(target.c_str()));
    } else if (!word.empty()) {
        tab = std::atoi(word.c_str());
    }
    std::remove((dir + "screenshot.request").c_str());
    if (view == "SMALL") {   // the second screen, as it is drawn next
        if (second.window) second.shot = dir + "screen.bmp";
        return;
    }
    if (view == "STRIP") {   // the strip, as its panel scans it (turned); "STRIP 1" shows a page first
        if (strip.window) {
            if (!word.empty()) strip.page = std::clamp(std::atoi(word.c_str()), 0, 3);
            strip.shot = dir + "screen.bmp";
        }
        return;
    }
    shotBack = menuBar.current().shownName();
    shotTabBack = -1;
    if (!view.empty()) menuBar.select(view.c_str());
    if (tab >= 0) {
        shotMxr = view == "MXR";
        shotTabBack = shotMxr ? mxrView.currentPage() : settingsView.currentTab();
        if (shotMxr) mxrView.setPage(tab);
        else settingsView.setTab(tab);
    }
    shotFrames = 4;
}

bool App::saveScreenshotTo(const std::string& path, SDL_Renderer* from) const
{
    if (!from) from = renderer;
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(from, &width, &height);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface)
        return false;
    const bool ok = SDL_RenderReadPixels(from, nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) == 0 &&
                    SDL_SaveBMP(surface, path.c_str()) == 0;
    SDL_FreeSurface(surface);
    if (ok)
        std::printf("screenshot %s\n", path.c_str());
    else
        std::fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
    return ok;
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

void App::registerEvolverParameters()
{
    evolverParamBase = params.count();
    for (int u = 0; u < EvolverLink::unitCount; ++u)
        for (int n = 0; n < evolver::spec::paramCount; ++n) {
            const evolver::spec::Param& info = evolver::spec::params[n];
            params.add("evo." + std::to_string(u + 1) + "." + std::to_string(n), info.name, ParamKind::integer, info.min, info.max, 1,
                       info.def, ParamRole::evolverParam, u * evolver::spec::paramCount + n);
        }
    // each unit's four sequences of sixteen steps: 0 - 100, 101 rst (back to step 1), 102 off (a rest)
    evolverStepBase = params.count();
    for (int u = 0; u < EvolverLink::unitCount; ++u)
        for (int st = 0; st < EvolverLink::steps; ++st)
            params.add("evo." + std::to_string(u + 1) + ".s" + std::to_string(st), "Seq Step", ParamKind::integer, 0, 102, 1, 0,
                       ParamRole::evolverStep, u * EvolverLink::steps + st);
}

void App::pollEvolvers()
{
    // a value from the unit itself sets the panel and counts as applied, so it is not sent back
    const auto take = [&](int unit, int number, int value) {
        const int index = evolverParamBase + unit * evolver::spec::paramCount + number;
        if (evolverParamBase < 0 || index >= params.count())
            return;
        Parameter& p = params.at(index);
        p.set(static_cast<float>(value));
        appliedGen[static_cast<std::size_t>(index)] = p.generation();
    };
    EvolverLink::Handlers handlers;
    handlers.param = [&](int unit, int number, int value) {
        take(unit, number, value);
        evolverView.showParam(unit, number);
    };
    const auto takeStep = [&](int unit, int step, int value) {
        const int index = evolverStepBase + unit * EvolverLink::steps + step;
        if (evolverStepBase < 0 || step < 0 || step >= EvolverLink::steps || index >= params.count())
            return;
        Parameter& p = params.at(index);
        p.set(static_cast<float>(value));
        appliedGen[static_cast<std::size_t>(index)] = p.generation();
    };
    handlers.step = takeStep;
    handlers.program = [&](int unit, const std::uint8_t* program) {
        for (int n = 0; n < evolver::spec::paramCount; ++n)
            take(unit, n, program[n]);
        for (int st = 0; st < EvolverLink::steps; ++st)
            takeStep(unit, st, program[evolver::spec::paramCount + st]);
    };
    // A Teensy instance starts from the basic program, so it is given the panel's; a real
    // Evolver is asked for its own instead, so plugging one in never overwrites its sound.
    handlers.connected = [&](int unit) {
        if (!EvolverLink::automatic(unit)) {
            evolverLink.requestProgram(unit);
            return;
        }
        std::uint8_t program[EvolverLink::programBytes] = {};
        for (int n = 0; n < evolver::spec::paramCount; ++n)
            program[n] = static_cast<std::uint8_t>(params.at(evolverParamBase + unit * evolver::spec::paramCount + n).intValue());
        for (int st = 0; st < EvolverLink::steps; ++st)
            program[evolver::spec::paramCount + st] = static_cast<std::uint8_t>(params.at(evolverStepBase + unit * EvolverLink::steps + st).intValue());
        evolverLink.sendProgram(unit, program);
    };
    evolverLink.poll(handlers);
}

namespace {
/// @brief Where a 1601 output on VACMOD or DRONE sends its notes: the hub's internal
///        destination and the channel (-1: not one of those).
std::pair<int, int> hubTarget(int target)
{
    if (target >= Seq1601::vacmod1 && target <= Seq1601::vacmod4) return {MidiHub::vacmodOut, target - Seq1601::vacmod1};
    if (target >= Seq1601::drone1 && target <= Seq1601::drone2) return {MidiHub::droneOut, target - Seq1601::drone1};
    if (const synths::Id s = Seq1601::synthOf(target); s.kind >= 0) return {MidiHub::synthOut(s.kind, s.index), 0};
    if (target == Seq1601::proOne2) return {MidiHub::proOneOut, 0};   // an old session's: it plays the first
    if (target == Seq1601::mc202) return {MidiHub::mc202Out, 0};
    if (target == Seq1601::partials) return {MidiHub::droneOut, Engine::droneCount + 1};
    if (target == Seq1601::slicer) return {MidiHub::slicerOut, 0};
    if (target >= Seq1601::rack1 && target < Seq1601::rack1 + e99::channels) return {MidiHub::rackOut, target - Seq1601::rack1};
    if (target >= Seq1601::fx1 && target < Seq1601::moreSynths) return {MidiHub::fxOut + target - Seq1601::fx1, 0};
    return {-1, 0};
}
}  // namespace

void App::SeqNotes::shortAt(int target, int status, int data1, int data2, std::uint64_t frame)
{
    const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
    const auto d1 = static_cast<unsigned char>(std::clamp(data1, 0, 127)), d2 = static_cast<unsigned char>(std::clamp(data2, 0, 127));
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        std::vector<unsigned char> bytes = {static_cast<unsigned char>((status & 0xf0) | channel), d1};
        if ((status & 0xf0) != 0xc0 && (status & 0xf0) != 0xd0) bytes.push_back(d2);
        app.midiHub.send(dest, bytes, delay);
        return;
    }
    if (target >= Seq1601::evoA && target <= Seq1601::evoD)   // an Evolver: on its own channel
        app.evolverLink.sendShort(target - Seq1601::evoA, status & 0xf0, d1, d2);
    // the board, the 303s and the CHIP slots take notes only
}

void App::ArpNotes::on(const KeyArp& arp, int note, int velocity, std::uint64_t frame)
{
    if (arp.target >= 0) {
        app.seqNotes.noteOnAt(arp.target, note, velocity, frame);
        return;
    }
    if (arp.hubDestination <= 0) return;
    const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
    app.midiHub.send(arp.hubDestination, {static_cast<unsigned char>(0x90 | arp.hubChannel), static_cast<unsigned char>(note),
                                          static_cast<unsigned char>(std::clamp(velocity, 1, 127))}, delay);
}

void App::ArpNotes::off(const KeyArp& arp, int note, std::uint64_t frame)
{
    if (arp.target >= 0) {
        app.seqNotes.noteOffAt(arp.target, note, frame);
        return;
    }
    if (arp.hubDestination <= 0) return;
    const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
    app.midiHub.send(arp.hubDestination, {static_cast<unsigned char>(0x80 | arp.hubChannel), static_cast<unsigned char>(note), 0}, delay);
}

void App::pumpArps()
{
    // a short window ahead (letting go of a key stops the arp within it), the frames as the steps'
    const TransportLine::Snapshot line = transport.snapshot();
    if (!engine.isRunning()) {
        for (KeyArp* a : KeyArp::all())
            if (!a->takes()) a->silence(arpNotes);
        for (int i = 0; i < synths::each; ++i) PolySeq::of(i).silence(polyNotes);
        synthPlayer.silence(rollNotes);
        return;
    }
    const std::int64_t now = static_cast<std::int64_t>(engine.framesRendered());
    const std::int64_t horizon = now + static_cast<std::int64_t>(0.06 * line.rate);
    for (KeyArp* a : KeyArp::all()) a->pump(arpNotes, now, horizon, line);
    for (int i = 0; i < synths::each; ++i) PolySeq::of(i).pump(polyNotes, now, horizon, line);
    synthPlayer.pump(rollNotes, now, horizon, line);
    rollNotes.frame(synthPlayer);
}

void App::SeqNotes::noteOn(int target, int note, int velocity)
{
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        app.midiHub.send(dest, {static_cast<unsigned char>(0x90 | channel), static_cast<unsigned char>(note), static_cast<unsigned char>(std::clamp(velocity, 1, 127))});
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3)
        app.odyssey.noteOn(target - Seq1601::oddy1, note, velocity);
    else if (target >= Seq1601::evoA && target <= Seq1601::evoD)
        app.evolverLink.sendShort(target - Seq1601::evoA, 0x90, note, velocity);
    else if (target >= Seq1601::tb1 && target <= Seq1601::tb4)
        app.engine.tb303Note(target - Seq1601::tb1, note, true);
    else if (target >= Seq1601::chip1 && target <= Seq1601::chip8)
        app.engine.chips().note(target - Seq1601::chip1, note, std::max(1, velocity));
}

void App::SeqNotes::noteOnAt(int target, int note, int velocity, std::uint64_t frame)
{
    if (frame == 0 || !app.engine.isRunning()) {
        noteOn(target, note, velocity);
        return;
    }
    const double delay = app.secondsUntilHeard(static_cast<double>(frame));
    const auto vel = static_cast<unsigned char>(std::clamp(velocity, 1, 127));
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {   // on time, through the hub
        app.midiHub.send(dest, {static_cast<unsigned char>(0x90 | channel), static_cast<unsigned char>(note), vel}, delay);
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3) {
        const int voice = target - Seq1601::oddy1;
        // a voice set to play over MIDI instead of on the board, as OdysseyLink's route does
        const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
        const Parameter* dest = app.params.find(p + ".dest");
        const Parameter* channel = app.params.find(p + ".channel");
        if (dest && dest->intValue() != MidiHub::off)
            app.midiHub.send(dest->intValue(), {static_cast<unsigned char>(0x90 | ((channel ? channel->intValue() : 1) - 1)), static_cast<unsigned char>(note), vel}, delay);
        else
            app.midiHub.send(MidiHub::oddy, {static_cast<unsigned char>(0x90 | voice), static_cast<unsigned char>(note), vel}, delay);
    } else if (target >= Seq1601::evoA && target <= Seq1601::evoD) {
        EvolverLink* link = &app.evolverLink;
        const int unit = target - Seq1601::evoA;
        app.midiHub.callAt(delay, [link, unit, note, vel] { link->sendShort(unit, 0x90, note, vel); });
    } else if (target >= Seq1601::tb1 && target <= Seq1601::tb4) {
        app.engine.tb303Note(target - Seq1601::tb1, note, true, frame);
    } else if (target >= Seq1601::chip1 && target <= Seq1601::chip8) {
        app.engine.chips().note(target - Seq1601::chip1, note, vel, frame);
    }
}

void App::SeqNotes::noteOffAt(int target, int note, std::uint64_t frame)
{
    if (frame == 0 || !app.engine.isRunning()) {
        noteOff(target, note);
        return;
    }
    const double delay = app.secondsUntilHeard(static_cast<double>(frame));
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        app.midiHub.send(dest, {static_cast<unsigned char>(0x80 | channel), static_cast<unsigned char>(note), 0}, delay);
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3) {
        const int voice = target - Seq1601::oddy1;
        const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
        const Parameter* dest = app.params.find(p + ".dest");
        const Parameter* channel = app.params.find(p + ".channel");
        if (dest && dest->intValue() != MidiHub::off)
            app.midiHub.send(dest->intValue(), {static_cast<unsigned char>(0x80 | ((channel ? channel->intValue() : 1) - 1)), static_cast<unsigned char>(note), 0}, delay);
        else
            app.midiHub.send(MidiHub::oddy, {static_cast<unsigned char>(0x80 | voice), static_cast<unsigned char>(note), 0}, delay);
    } else if (target >= Seq1601::evoA && target <= Seq1601::evoD) {
        EvolverLink* link = &app.evolverLink;
        const int unit = target - Seq1601::evoA;
        app.midiHub.callAt(delay, [link, unit, note] { link->sendShort(unit, 0x80, note, 0); }, true);
    } else if (target >= Seq1601::tb1 && target <= Seq1601::tb4) {
        app.engine.tb303Note(target - Seq1601::tb1, note, false, frame);
    } else if (target >= Seq1601::chip1 && target <= Seq1601::chip8) {
        app.engine.chips().note(target - Seq1601::chip1, note, 0, frame);
    }
}

void App::SeqNotes::noteOff(int target, int note)
{
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        app.midiHub.send(dest, {static_cast<unsigned char>(0x80 | channel), static_cast<unsigned char>(note), 0});
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3)
        app.odyssey.noteOff(target - Seq1601::oddy1, note);
    else if (target >= Seq1601::evoA && target <= Seq1601::evoD)
        app.evolverLink.sendShort(target - Seq1601::evoA, 0x80, note, 0);
    else if (target >= Seq1601::tb1 && target <= Seq1601::tb4)
        app.engine.tb303Note(target - Seq1601::tb1, note, false);
    else if (target >= Seq1601::chip1 && target <= Seq1601::chip8)
        app.engine.chips().note(target - Seq1601::chip1, note, 0);
}

void App::applySession(const std::string& body)
{
    synthPlayer.silence(rollNotes);   // what its notes hold goes back before anything else is set
    rollNotes.stopped();
    session.apply(body);
    if (const int n = convertProOnes(body, params)) std::printf("session: %d Pro-One panels moved to the board's knobs\n", n);
    // a session from before the RackAttack model: its ATTACK tracks' old sound parameters are gone,
    // so each takes its preset's new values (the old presets' places hold RackAttack sounds of their kind)
    if (body.find(".synth.ra.") == std::string::npos &&
        (body.find(".synth.osc.") != std::string::npos || body.find(".synth.amp.") != std::string::npos ||
         body.find(".synth.noise.") != std::string::npos || body.find(".synth.filter.") != std::string::npos)) {
        for (int t = 0; t < Sequencer::poolSize; ++t) {
            if (Sequencer::kindOf(t) != Sequencer::Kind::drumSynth)
                continue;
            const auto sound = [&](int param) -> Parameter& { return params.at(trackParamIndex(t, trackparams::pSynth + param)); };
            if (sound(DrumSynth::model).intValue() != DrumSynth::modelAttack)
                continue;
            const DrumPreset& preset = DrumPresets::at(params.at(trackParamIndex(t, trackparams::pPreset)).intValue());
            if (static_cast<int>(preset.values[DrumSynth::model] + 0.5f) != DrumSynth::modelAttack)
                continue;
            for (int p = DrumSynth::raO1Shape; p <= DrumSynth::raTranspose; ++p)
                sound(p).set(preset.values[static_cast<std::size_t>(p)]);
        }
        std::printf("session: ATTACK tracks given their presets' RackAttack sounds\n");
    }
    if (session.legacyPatchLines() == 0)
        return;
    // an old session: its odyssey patches, onto the CTRLR page's ODDY instances (a voice each)
    for (int v = 0; v < SynthPatches::voiceCount; ++v)
        ctrlrView.importValues("oddy", v + 1, [&](const ctrlr::Param& p) {
            const auto id = static_cast<odyssey::Param>(p.number);
            const odyssey::ParamInfo* info = odyssey::paramInfo(id);
            if (!info) return -1;
            const std::uint16_t raw = synthPatches.raw(v, id);
            if (info->kind == odyssey::ParamKind::continuous) return raw >> 2;
            if (info->kind == odyssey::ParamKind::toggle) return raw > 32767 ? 1 : 0;
            return odyssey::choiceOf(raw, static_cast<int>(info->max) + 1);
        });
    std::printf("session: %d odyssey patch values brought to the CTRLR page's ODDY instances\n", session.legacyPatchLines());
}

// ---- MIDI controllers play the instrument on screen (LivePlay) ---------------------------------

LivePlay::Route App::liveRoute(const View::LiveTarget& t) const
{
    LivePlay::Route r;
    switch (t.kind) {
    case View::LiveTarget::drums:
        r.kind = LivePlay::Route::queued;
        r.unit = -1;
        break;
    case View::LiveTarget::device:
        r.kind = LivePlay::Route::hub;
        r.destination = t.destination;
        r.channel = std::clamp(t.channel, 1, 16) - 1;
        break;
    case View::LiveTarget::instrument: {
        const int target = t.target;
        if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
            r.kind = LivePlay::Route::hub;
            r.destination = dest;
            r.channel = channel;
        } else if (target >= Seq1601::chip1 && target <= Seq1601::chip8) {
            r.kind = LivePlay::Route::hub;
            r.destination = MidiHub::chip;
            r.channel = target - Seq1601::chip1;
        } else if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3) {
            // the board's voice, or the MIDI OUT the voice is set to play on instead
            const int voice = target - Seq1601::oddy1;
            const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
            const Parameter* dest = params.find(p + ".dest");
            const Parameter* channel = params.find(p + ".channel");
            r.kind = LivePlay::Route::hub;
            if (dest && dest->intValue() != MidiHub::off && dest->intValue() != MidiHub::oddy) {
                r.destination = dest->intValue();
                r.channel = std::clamp(channel ? channel->intValue() : 1, 1, 16) - 1;
            } else {
                r.destination = MidiHub::oddy;
                r.channel = voice;
            }
        } else if (target >= Seq1601::evoA && target <= Seq1601::evoD) {
            r.kind = LivePlay::Route::evolver;
            r.unit = target - Seq1601::evoA;
        } else if (target >= Seq1601::tb1 && target <= Seq1601::tb4) {
            r.kind = LivePlay::Route::queued;   // the 303s take their notes on the control thread
            r.unit = target - Seq1601::tb1;
        }
        break;
    }
    default: break;
    }
    return r;
}

void App::liveFrame()
{
    const View::LiveTarget shown = menuBar.current().liveTarget();
    if (shown.kind != View::LiveTarget::none) liveShown = shown;
    livePlay.setRoute(liveRoute(liveShown));
    // a controller's knobs, delivered to a device CTRLR shows: its controls follow (not sent again)
    for (const LivePlay::Forwarded& f : livePlay.takeForwarded())
        ctrlrView.forwarded(f.destination, f.channel, {f.bytes[0], f.bytes[1], f.bytes[2]});
    live::setShown(liveShown);

    if (++liveListenAge > 120) {   // every two seconds or so: the inputs, less those spoken for
        liveListenAge = 0;
        std::vector<std::string> exclude, include;
        for (const std::string& port : midiThru.ports())
            if (midiThru.destination(port) != MidiHub::off) exclude.push_back(port);   // patched on ROUTING
        exclude.push_back(prefs.get(Prefs::odysseyIn));
        for (const char* k : {"evolver.a.in", "evolver.b.in", "evolver.c.in", "evolver.d.in"}) exclude.push_back(prefs.get(k));
        for (const std::string& port : ctrlrView.instanceInputs()) exclude.push_back(port);
        for (int s = 0; s < MidiHub::maxDevices; ++s) {
            const std::string name = prefs.get(MidiHub::deviceKey(s));
            if (name.empty()) continue;
            const std::string play = prefs.get(MidiHub::deviceKey(s, ".play"));
            if (play == "0") exclude.push_back(name);
            else if (play == "1") include.push_back(name);
        }
        livePlay.listen(exclude, include);
        rec::Recorder::get().keyboard = !livePlay.ports().empty();
    }

    // every note as it was played: for what records
    rec::Recorder& recorder = rec::Recorder::get();
    const NoteSource* const onScreen = &menuBar.current() == &notesView ? notesView.current() : nullptr;
    const TransportLine::Snapshot line = transport.snapshot();
    const std::int64_t frameNow = engine.isRunning() ? static_cast<std::int64_t>(engine.framesRendered()) : transport.now();
    const auto clockNow = std::chrono::steady_clock::now();
    for (const LivePlay::Heard& h : livePlay.takeHeard()) {
        recorder.push({h.on, h.note, h.velocity, std::chrono::duration<double>(h.at.time_since_epoch()).count()});
        // ... and for the note sequencers a keyboard starts, on the tick it was struck at
        const double ago = std::max(0.0, std::chrono::duration<double>(clockNow - h.at).count());
        noteSources.key(h.on, h.note, h.channel, line.tickAt(static_cast<double>(frameNow) - ago * line.rate), onScreen);
    }
    recorder.idle(rec::Recorder::now());
    for (int k = 0; k < synths::poly; ++k)   // recorded, a key held plays the voice
        for (int i = 0; i < synths::each; ++i)
            engine.synth(k, i).control(cell::ctlMonitor, recorder.mode(synths::owner(k, i)) != rec::off ? 1.0f : 0.0f);

    for (const LivePlay::Queued& q : livePlay.take()) {
        const int status = q.bytes[0] & 0xf0, note = q.bytes[1], velocity = q.bytes[2];
        const bool on = status == 0x90 && velocity > 0, off = status == 0x80 || (status == 0x90 && velocity == 0);
        if (q.route.unit < 0) {
            if (on) liveDrums(note, velocity);
        } else if (q.route.unit < Engine::tb303Count && (on || off)) {
            engine.tb303Note(q.route.unit, note, on);
        }
    }
}

void App::liveDrums(int note, int velocity)
{
    const std::vector<int> tracks = x0xView.liveTracks();
    const auto noteOf = [&](int track) {
        switch (Sequencer::kindOf(track)) {
        case Sequencer::Kind::sampler: {
            const int machine = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
            const int sound = machine < 0 ? -1 : packs.clampSound(machine, params.at(trackParamIndex(track, pSound)).intValue());
            return sound < 0 ? -1 : packs.machines()[static_cast<std::size_t>(machine)].sounds[static_cast<std::size_t>(sound)].note;
        }
        case Sequencer::Kind::midi: return params.at(trackParamIndex(track, pMidiNote)).intValue();
        case Sequencer::Kind::machine: {
            const drm::Sound* sound = drm::soundOf(Sequencer::slotOf(track));
            return sound ? sound->note : -1;
        }
        default: return -1;
        }
    };
    std::vector<int> hit;
    for (int t : tracks)
        if (noteOf(t) == note) hit.push_back(t);
    if (hit.empty() && note >= 36 && note - 36 < static_cast<int>(tracks.size())) hit.push_back(tracks[static_cast<std::size_t>(note - 36)]);
    const std::uint64_t frame = engine.framesRendered();
    for (int t : hit) {
        Track::Step data;
        data.on = true;
        data.level = static_cast<float>(std::clamp(velocity, 1, 127)) / 127.0f;
        switch (Sequencer::kindOf(t)) {
        case Sequencer::Kind::sampler:
            if (const float level = triggerSample(t, data, 0.0, 1, 0); level >= 0.0f) pendingHits.push_back({frame, t, level});
            break;
        case Sequencer::Kind::drumSynth:
            triggerDrum(t, data, 0.25, 0.0, 1, 0);
            pendingHits.push_back({frame, t, data.level});
            break;
        case Sequencer::Kind::midi:
            triggerMidi(t, data, 0.25, 1, 0.0);
            break;
        case Sequencer::Kind::machine:
            pendingHits.push_back({frame, t, triggerMachine(t, data, 0.0, 1, 0)});
            break;
        default: break;
        }
    }
}
