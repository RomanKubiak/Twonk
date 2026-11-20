#include "App.hpp"

#include "ChannelMixer.hpp"
#include "DrumPresets.hpp"
#include "Effects.hpp"
#include "MidiControl.hpp"
#include "Prefs.hpp"
#include "Stardust.hpp"
#include "Theme.hpp"
#include "Tb303.hpp"
#include "Tb303Bank.hpp"
#include "TrackParams.hpp"
#include "Widgets/Choice.hpp"

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include "ProgramSpec.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

using namespace trackparams;

namespace {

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
constexpr int kCcRelease = 72, kCcReso = 71, kCcAttack = 73, kCcCutoff = 74, kCcDecay = 75, kCcSustain = 79;
/// Per-step hit level (amplitude) on sample tracks. writeTrackSfz() maps it with amplitude_oncc76
/// (defaulting to full) - the MIDI velocity is not used for level since it picks the variation.
constexpr int kCcLevel = 76;

/// The kit every track starts on: its machine, and each track's sound (matching Sequencer's demo pattern).
constexpr const char* defaultMachine = "tr808";
constexpr const char* defaultSounds[] = {"kick", "snare", "clap", "closedhat", "openhat", "lotom", "hitom", "cowbell"};

constexpr auto engineRetryInterval = std::chrono::seconds(2);  ///< Between attempts to open the audio device.
constexpr int engineRetryLimit = 60;                           ///< Quick attempts before slowing down.
constexpr auto engineRetrySlowInterval = std::chrono::seconds(10);  ///< Between attempts after that.
constexpr auto audioStallLimit = std::chrono::milliseconds(1500);   ///< No audio this long: the device is gone.

/// @brief A normalized value in [0, 1] as a MIDI CC value.
int toCc(float normalized) { return std::clamp(static_cast<int>(std::lround(normalized * 127.0f)), 0, 127); }

/// @brief A real/normalized parameter as a MIDI CC value in [0, 127].
int toCc(const Parameter& param) { return toCc(param.normalized()); }
}

App::App(Options options)
    : options(std::move(options))
    , video(params, modSources, osc)
    , session(sequencer, params, packs, video, synthPlayer, synthPatches, seq1601)
    , sessionDialog(session, sessionStore)
    , x0xView(sequencer, params, packs)
    , rollView(transport, odyssey, synthPlayer, synthPatches, seq1601, SynthView::Section::roll)
    , seqView(transport, odyssey, synthPlayer, synthPatches, seq1601, SynthView::Section::seq)
    , synthView(transport, odyssey, synthPlayer, synthPatches, seq1601, SynthView::Section::synth)
    , tb303View(params, transport)
    , evolverLink(prefs)
    , evolverView(params, evolverLink)
    , mixerView(engine, sequencer, params, packs)
    , videoView(video, modSources)
    , modView(modMatrix, params)
    , settingsView(engine, odyssey, prefs, controlProbe, adcCalibration)
    , transportBar(transport, sequencer, params, sessionDialog, sessionStore, odyssey)
    , positionBar(sequencer)
    , menuBar({&x0xView, &rollView, &seqView, &evolverView, &synthView, &tb303View, &mixerView, &videoView, &settingsView})
{
}

App::~App()
{
    shutdown();
}

bool App::init()
{
    profiling = std::getenv("GROOVECAN_PROFILE") != nullptr;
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
    // Two displays: the larger is the main screen (the 21" touch monitor), the other the
    // second screen beside the controls. One display (or a screenshot): just the main one.
    int mainDisplay = 0, otherDisplay = -1;
    const int displays = options.fullscreen && options.screenshotPath.empty() ? SDL_GetNumVideoDisplays() : 1;
    if (displays > 1) {
        long largest = -1;
        for (int d = 0; d < displays; ++d) {
            SDL_Rect r{};
            if (SDL_GetDisplayBounds(d, &r) != 0)
                continue;
            std::printf("display %d: %s %dx%d\n", d, SDL_GetDisplayName(d) ? SDL_GetDisplayName(d) : "?", r.w, r.h);
            if (static_cast<long>(r.w) * r.h > largest) {
                largest = static_cast<long>(r.w) * r.h;
                mainDisplay = d;
            }
        }
        otherDisplay = mainDisplay == 0 ? 1 : 0;
    }
    window = SDL_CreateWindow("groovecan", SDL_WINDOWPOS_CENTERED_DISPLAY(mainDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(mainDisplay),
                              options.width, options.height, windowFlags);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return false;
    }
    renderer = SDL_CreateRenderer(window, -1, options.screenshotPath.empty() ? SDL_RENDERER_PRESENTVSYNC : 0);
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
    imguiReady = true;
    if (otherDisplay >= 0 && !openSecondScreen(otherDisplay))
        std::fprintf(stderr, "second screen: could not open display %d\n", otherDisplay);

    if (!options.view.empty() && !menuBar.select(options.view.c_str()))
        std::fprintf(stderr, "unknown view %s\n", options.view.c_str());
    if (options.expandTrack >= 0)
        viewOfTrack(options.expandTrack).setExpanded(options.expandTrack, true, false);
    x0xView.setDrumPage(options.synthPage);
    for (SynthView* v : {&rollView, &seqView, &synthView})   // the one holding that page takes it
        v->setPage(options.synthTab);
    session.setTb303Bank(&tb303Bank);
    tb303View.setBank(&tb303Bank);
    tb303View.setSequencerView(options.tbView);
    if (!second.window)
        settingsView.setModView(&modView);   // MOD: on the second screen, or a CONFIG tab without one
    synthView.setPrefs(&prefs);          // the ODDY panel's look
    rollView.setParams(&params);         // each voice's MIDI OUT
    seqView.setParams(&params);
    settingsView.setTab(options.settingsTab);
    if (options.dark)
        Theme::setDark(true);
    if (options.seqNotes) {        // for trying the sequencer without reaching the screen
        seq1601.setPlaysNotes(true);
        seq1601.row(0).dest = Seq1601::Dest::pitch;
    }
    mixerView.openEffects(options.effects, options.effectsPage);
    mixerView.setExternal(&externalFx);
    mixerView.setPresets(&stripPresets);
    mixerView.expandStrip(options.stripExpand);
    if (options.stripPresets >= 0)
        mixerView.openPresets(options.stripPresets);
    if (options.startPlaying)
        transport.play();
    if (options.videoEdit >= 0)
        videoView.editSlot(options.videoEdit);
    if (options.stepMenuTrack >= 0)
        viewOfTrack(options.stepMenuTrack).openStepMenu(options.stepMenuTrack, options.stepMenuStep);

    lastStep.assign(sequencer.tracks().size(), -1);

    // Discover the drum-machine SFZ packs deployed next to the binary (packs/).
    char* packsBase = SDL_GetBasePath();
    packs.load(std::string(packsBase ? packsBase : "./") + "packs");
    SDL_free(packsBase);
    registerParameters();
    pushEngineState();
    activeTracks.clear();
    for (int track = 0; track < static_cast<int>(sequencer.tracks().size()); ++track)
        activeTracks.push_back(sequencer.isActive(track));
    appliedLayout = sequencer.layoutVersion();  // the start layout; the engine loads its instruments itself

    // Optional OSC link to the Pi Zero visualizer. Set GROOVECAN_OSC_TARGET=host:port (the Zero's
    // address and zeroapp's port) to enable it; unset = no-op. Opened even for headless screenshots
    // so the VIDEO view can be captured against a stand-in Zero.
    osc.openFromEnv();

    // Audio/MIDI engine + external control. Skipped in headless screenshot runs, which have no audio
    // device and must stay deterministic; a failure to open audio is non-fatal so the UI still comes up.
    if (options.screenshotPath.empty()) {
        char* prefPath = SDL_GetPrefPath("groovecan", "groovecan");
        prefsDir = prefPath ? prefPath : "";
        engine.setConfigPath(prefsDir + "settings.conf");
        SDL_free(prefPath);
        applyPrefs();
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
    const std::string chosenRoot = prefs.get(Prefs::sessionsDir);
    sessionsRoot = !options.sessionDir.empty() ? options.sessionDir : (chosenRoot.empty() ? prefsDir : chosenRoot);
    if (!sessionsRoot.empty())
        sessionStore.start(sessionsRoot);
    attachSettings();
    // A restart - a reboot, a crash, a new build deployed - comes back to where it was,
    // synth program, piano roll and 1601 included. A screenshot renders a known state.
    if (!options.fresh && options.screenshotPath.empty() && sessionStore.active())
        restoreLastSession();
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
    seq1601.stop(odyssey, synthPatches);
    synthPlayer.stopAll(odyssey);
    odyssey.allNotesOff();

    autosave();
    sessionStore.stop();  // finishes every queued write
    engine.stop();
    closeSecondScreen();
    if (imguiReady) {
        ImGui::SetCurrentContext(mainContext);
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        imguiReady = false;
    }
    if (renderer)
        SDL_DestroyRenderer(renderer);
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
    const bool onSecond = second.window && screenOfTouch(finger.touchId) == 1;
    SDL_FingerID& primary = onSecond ? second.finger : primaryFinger;
    if (event.type == SDL_FINGERDOWN && primary < 0)
        primary = finger.fingerId;
    if (finger.fingerId != primary)
        return;

    if (onSecond)
        ImGui::SetCurrentContext(second.context);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(finger.x * io.DisplaySize.x, finger.y * io.DisplaySize.y);
    if (event.type == SDL_FINGERDOWN) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    } else if (event.type == SDL_FINGERUP) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        primary = -1;
    }
    if (onSecond)
        ImGui::SetCurrentContext(mainContext);
    if (options.debugInput && event.type != SDL_FINGERMOTION)
        std::printf("finger %s %.3f %.3f\n", event.type == SDL_FINGERDOWN ? "down" : "up", finger.x, finger.y);
}

int App::screenOfTouch(SDL_TouchID device)
{
    const auto known = touchScreens.find(device);
    if (known != touchScreens.end())
        return known->second;
    // the small panel's controller is the QDtech MPI5001; anything else is the main monitor's
    std::string name;
    for (int i = 0; i < SDL_GetNumTouchDevices(); ++i)
        if (SDL_GetTouchDevice(i) == device && SDL_GetTouchName(i))
            name = SDL_GetTouchName(i);
    const bool small = name.find("QDtech") != std::string::npos || name.find("MPI") != std::string::npos;
    std::printf("touch: %s -> %s screen\n", name.empty() ? "?" : name.c_str(), small ? "second" : "main");
    return touchScreens[device] = small ? 1 : 0;
}

bool App::openSecondScreen(int display)
{
    SDL_Rect bounds{};
    SDL_GetDisplayBounds(display, &bounds);
    second.window = SDL_CreateWindow("groovecan controls", SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display),
                                     bounds.w, bounds.h, SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!second.window) {
        std::fprintf(stderr, "second screen: %s\n", SDL_GetError());
        return false;
    }
    // no vsync here: the main screen paces the frames, and waiting for two displays' blanks in
    // turn could halve the rate
    second.renderer = SDL_CreateRenderer(second.window, -1, 0);
    if (!second.renderer) {
        std::fprintf(stderr, "second screen: %s\n", SDL_GetError());
        closeSecondScreen();
        return false;
    }
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(second.renderer, &w, &h);
    second.scale = uiScaleFor(w, h);

    second.context = ImGui::CreateContext();
    ImGui::SetCurrentContext(second.context);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigInputTrickleEventQueue = true;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    Theme::apply(second.scale);
    char* basePath = SDL_GetBasePath();
    const std::filesystem::path font = std::filesystem::path(basePath ? basePath : "./") / "fonts" / defaultFont;
    SDL_free(basePath);
    if (!io.Fonts->AddFontFromFileTTF(font.string().c_str(), Theme::baseFontSize * second.scale))
        io.Fonts->AddFontDefault();
    ImGui_ImplSDL2_InitForSDLRenderer(second.window, second.renderer);
    ImGui_ImplSDLRenderer2_Init(second.renderer);
    ImGui::SetCurrentContext(mainContext);
    Theme::setScale(mainScale);
    std::printf("second screen: display %d, %dx%d, scale %.2f\n", display, w, h, static_cast<double>(second.scale));
    return true;
}

void App::closeSecondScreen()
{
    if (second.context) {
        ImGui::SetCurrentContext(second.context);
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext(second.context);
        ImGui::SetCurrentContext(mainContext);
    }
    if (second.renderer)
        SDL_DestroyRenderer(second.renderer);
    if (second.window)
        SDL_DestroyWindow(second.window);
    second = SecondScreen{};
}

void App::drawSecondScreen()
{
    if (!second.window)
        return;
    // every other frame: 30 a second is plenty for the routes, and the Pi has two screens to fill
    if (++second.frame % 2 != 0)
        return;
    ImGui::SetCurrentContext(second.context);
    Theme::apply(second.scale);   // its own style, every frame: follows the theme when it changes
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("controls", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    // the MOD routes: next to the joystick, faders and NeoSlider they mostly route
    const float pad = Theme::px(6.0f);
    modView.draw(ImVec2(pad, pad), ImVec2(size.x - 2.0f * pad, size.y - 2.0f * pad));
    widgets::drawChoicePicker(ImVec2(0.0f, 0.0f), size);   // its lists open over it, not on the main screen
    ImGui::End();
    ImGui::Render();
    const ImGuiIO& io = ImGui::GetIO();
    SDL_RenderSetScale(second.renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    const ImVec4 clear = ImGui::ColorConvertU32ToFloat4(Theme::background());
    SDL_SetRenderDrawColor(second.renderer, static_cast<Uint8>(clear.x * 255.0f), static_cast<Uint8>(clear.y * 255.0f),
                           static_cast<Uint8>(clear.z * 255.0f), 255);
    SDL_RenderClear(second.renderer);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), second.renderer);
    SDL_RenderPresent(second.renderer);
    ImGui::SetCurrentContext(mainContext);
    Theme::setScale(mainScale);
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
    ImGui::NewFrame();

    updateLayout();
    engine.setTb303Transport(transport.isPlaying(), transport.tempo());   // the acid sequencers follow it
    runModulation();
    pollControls();
    externalFx.poll(engine.isRunning() ? engine.sampleRate() : 0);   // the link to the effects stick
    pollEvolvers();
    transport.update();
    sequencer.update(transport.tick(), transport.isPlaying());
    odyssey.poll(ImGui::GetTime());
    synthPatches.syncTo(odyssey);   // not in the synth view: the board must be
                                    // right whether or not that screen is open
    // The sequencer may have the notes, in which case the roll keeps running but what
    // it plays transposes the sequence instead of sounding.
    for (int v = 0; v < SynthPlayer::voiceCount; ++v)
        synthPlayer.setDiverted(v, seq1601.playsNotes() && v == seq1601.voice());
    synthPlayer.update(transport.tick(), transport.isPlaying(), odyssey);
    if (seq1601.playsNotes()) {
        const int note = synthPlayer.divertedNote(seq1601.voice());
        if (note >= 0) seq1601.setTranspose(note - 60);     // middle C plays it as written
    }
    seq1601.update(transport.tick(), transport.isPlaying(), odyssey, synthPatches);
    retryEngine();
    updateSessions();
    triggerSteps();
    if (wasPlaying && !transport.isPlaying())
        midiHub.allNotesOff();   // nothing hangs on the hardware after STOP
    wasPlaying = transport.isPlaying();
    decayEnvelopes();
    modSources.update(transport, sequencer, hitEnv, trackEnv, engine.levels());
    tb303Outputs();
    sendOsc();
    video.update();

    const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(displaySize);
    ImGui::Begin("groovecan", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);

    float y = 0.0f;
    transportBar.draw(ImVec2(0.0f, y), displaySize.x);
    y += TransportBar::height();
    positionBar.draw(ImVec2(0.0f, y), displaySize.x);
    y += PositionBar::height();
    const float viewHeight = displaySize.y - y - MenuBar::height();
    menuBar.current().draw(ImVec2(0.0f, y), ImVec2(displaySize.x, viewHeight));
    menuBar.draw(ImVec2(0.0f, displaySize.y - MenuBar::height()), displaySize.x);
    sessionDialog.draw(ImVec2(0.0f, 0.0f), displaySize);
    widgets::drawChoicePicker(ImVec2(0.0f, 0.0f), displaySize);  // over everything, dialogs included

    ImGui::End();
    ImGui::Render();

    const ImGuiIO& io = ImGui::GetIO();
    SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    const ImVec4 clear = ImGui::ColorConvertU32ToFloat4(Theme::background());
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(clear.x * 255.0f), static_cast<Uint8>(clear.y * 255.0f),
                           static_cast<Uint8>(clear.z * 255.0f), 255);
    SDL_RenderClear(renderer);
    const auto submitStart = std::chrono::steady_clock::now();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
    submitNanos += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - submitStart).count();
    vertices += ImGui::GetDrawData()->TotalVtxCount;
    drawSecondScreen();
}

void App::triggerSteps()
{
    // Control-thread producer: when a track advances onto a new active step, enqueue a note for the
    // audio thread, routed by the track's source parameter. Timing is at UI-frame granularity for
    // now; moving the sequencer clock into the audio callback is the next step for sample accuracy.
    if (!engine.isRunning())
        return;

    std::vector<Track>& tracks = sequencer.tracks();
    if (lastStep.size() != tracks.size())
        lastStep.assign(tracks.size(), -1);
    if (trackEnv.size() != tracks.size())
        trackEnv.assign(tracks.size(), 0.0f);

    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const int step = tracks[i].position();
        if (step == lastStep[i])
            continue;
        lastStep[i] = step;
        if (step < 0 || !tracks[i].step(step) || tracks[i].isMuted() || !sequencer.isActive(static_cast<int>(i)))
            continue;

        const int track = static_cast<int>(i);
        const Track::Step& data = tracks[i].stepAt(step);
        // A ratcheted step splits its length into equal sub-hits, scheduled sample-accurately by
        // the engine (the UI frame is far too coarse: 16 hits in a 1/16 at 120 BPM are ~8 ms apart).
        const double stepSeconds = static_cast<double>(Track::divisions[static_cast<std::size_t>(tracks[i].division())].ticksPerStep)
                                   / Clock::ppqn * 60.0 / std::max(1.0, transport.tempo());
        const int hits = std::clamp(data.ratchet, 1, Track::maxRatchet);

        float level = data.level;
        triggerMidi(track, data, stepSeconds, hits);   // its MIDI OUT, when it has one
        if (Sequencer::kindOf(track) == Sequencer::Kind::midi) {
            trackEnv[i] = level;
            hitEnv = std::max(hitEnv, level);
            continue;
        }
        if (data.inputMod != 0)
            engine.inputMod(track, data.inputMod, data.inputModDepth, stepSeconds);
        if (Sequencer::kindOf(track) == Sequencer::Kind::sampler) {
            level = triggerSample(track, data, stepSeconds, hits);
            if (level < 0.0f)
                continue;
        } else {
            triggerDrum(track, data, stepSeconds, hits);
        }
        trackEnv[i] = level;
        hitEnv = std::max(hitEnv, level);
    }
}

float App::triggerSample(int track, const Track::Step& data, double stepSeconds, int hits)
{
    auto offset = [&](float base, float delta) { return std::clamp(base + delta, 0.0f, 1.0f); };

    // The track's sound; the track velocity picks the variation (via the SFZ velocity layers),
    // default 127 = the top variation.
    const int machine = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
    const int soundIdx = machine < 0
        ? -1 : packs.clampSound(machine, params.at(trackParamIndex(track, pSound)).intValue());
    if (soundIdx < 0)
        return -1.0f;
    const int note = packs.machines()[static_cast<std::size_t>(machine)]
                         .sounds[static_cast<std::size_t>(soundIdx)].note;
    const int velocity = params.at(trackParamIndex(track, pVelocity)).intValue();
    const int slot = Sequencer::slotOf(track);
    // The step's tone goes out as the track's controllers before the hit (they are per track in
    // the SFZ synth, so every hit restates them and an untouched step plays the plain track
    // sound): level, cutoff, resonance, decay and pitch bend.
    engine.sampleCc(slot, kCcLevel, toCc(data.level));
    engine.sampleCc(slot, kCcCutoff, toCc(offset(params.at(trackParamIndex(track, pCutoff)).normalized(), data.cutoff)));
    engine.sampleCc(slot, kCcReso, toCc(offset(params.at(trackParamIndex(track, pReso)).normalized(), data.reso)));
    engine.sampleCc(slot, kCcDecay, toCc(offset(params.at(trackParamIndex(track, pEnvD)).normalized(), data.decay)));
    engine.samplePitchBend(slot, 8192 + static_cast<int>(std::lround(data.pitch / 12.0f * 8191.0f)));
    for (int h = 0; h < hits; ++h)
        engine.sampleNoteOn(slot, note, velocity, stepSeconds * h / hits);
    return static_cast<float>(velocity) / 127.0f * data.level;
}

void App::triggerMidi(int track, const Track::Step& data, double stepSeconds, int hits)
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
                    midiHub.controller(destination, channel, number, value);
                last[t] = value;
            }
        };
        tone(74, data.cutoff, midiCutoff);
        tone(71, data.reso, midiReso);
    }
    // the step's level scales the velocity: a MIDI track's own, a sampler track's, else 100
    const int base = midiTrack ? P(pMidiVelocity).intValue()
                     : Sequencer::kindOf(track) == Sequencer::Kind::sampler ? params.at(trackParamIndex(track, pVelocity)).intValue() : 100;
    const int velocity = std::clamp(static_cast<int>(std::lround(static_cast<float>(base) * data.level)), 1, 127);
    const int key = P(pMidiNote).intValue() + data.pitch;
    // the gate is a share of the (sub-)step; the step's DECAY lengthens or shortens it
    const float gate = std::clamp((midiTrack ? P(pMidiGate).value() : 0.5f) * (1.0f + data.decay), 0.05f, 1.0f);
    const double sub = stepSeconds / hits;
    for (int h = 0; h < hits; ++h)
        midiHub.note(destination, channel, key, velocity, sub * h, sub * gate);
}

void App::tb303Outputs()
{
    for (int v = 0; v < Engine::tb303Count && v < ModSources::tb303Voices; ++v) {
        const Tb303::Status st = engine.tb303Status(v);
        modSources.setTb303(v, st.note, st.gate, st.accent, st.slide);
        // a new step: out to the voice's MIDI OUT, if it has one; a tie or a slide holds on into
        // the next step, as the voice itself plays it
        std::uint32_t& seen = tb303Seen[static_cast<std::size_t>(v)];
        if (st.steps == seen)
            continue;
        seen = st.steps;
        const std::string p = "tb303." + std::to_string(v + 1) + ".midi";
        const Parameter* dest = params.find(p + ".dest");
        const Parameter* channel = params.find(p + ".channel");
        if (!dest || dest->intValue() == MidiHub::off || !st.gate || st.tie || st.note < 0)
            continue;
        const double length = st.stepSeconds * (st.slide ? 1.05 : 0.5);
        midiHub.note(dest->intValue(), channel ? channel->intValue() : 1, st.note, st.accent ? 127 : 96, 0.0, length);
    }
}

void App::triggerDrum(int track, const Track::Step& data, double stepSeconds, int hits)
{
    DrumSynth::Hit hit;
    hit.level = data.level;
    hit.pitch = static_cast<float>(data.pitch);
    hit.cutoff = data.cutoff;
    hit.reso = data.reso;
    hit.decay = data.decay;
    for (int h = 0; h < hits; ++h)
        engine.drumHit(Sequencer::slotOf(track), hit, stepSeconds / hits, stepSeconds * h / hits);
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
            for (int d = 0; d < MidiHub::destinationCount; ++d)
                destinations.emplace_back(MidiHub::destinationName(d));
            params.add(p + ".midi.dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::destinationCount - 1), 1,
                       kind == Sequencer::Kind::midi ? static_cast<float>(MidiHub::extA) : 0.0f, ParamRole::none, i, destinations);
            params.add(p + ".midi.channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, i);
            const float key = kind == Sequencer::Kind::midi ? 60.0f : static_cast<float>(36 + Sequencer::slotOf(i) % 16);
            params.add(p + ".midi.note", "MIDI Note", ParamKind::integer, 0, 127, 1, key, ParamRole::none, i);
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
    registerMixerParameters(tracks);
    // the visualizer's own parameters (shader, slot bases, route amounts) go last, so the track
    // layout above stays index-stable; the mod sources then list every non-video parameter
    video.registerParameters();
    modSources.build(params, tracks);
    registerEvolverParameters();   // after the mod sources: a SysEx stream per frame is no modulation target
    appliedGen.assign(static_cast<std::size_t>(params.count()), 0);
}

void App::pollControls()
{
    for (std::unique_ptr<ControlSource>& control : controls)
        control->poll(params);
    // Apply whatever changed since last frame, whoever changed it (UI, MIDI, I2C-HUI).
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        const std::uint64_t gen = param.generation();
        if (gen != appliedGen[static_cast<std::size_t>(i)]) {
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
        transport.setTempo(param.value());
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
    case ParamRole::stardustCc:
    case ParamRole::evolverParam:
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
    const std::string path = writeTrackSfz(Sequencer::slotOf(track), m, filterType);
    if (!path.empty())
        engine.loadSfz(Sequencer::slotOf(track), path);
    sendTrackSampleCc(track);
}

void App::updateTrackMix()
{
    const int count = static_cast<int>(sequencer.tracks().size());
    bool anySolo = false;
    for (int t = 0; t < count; ++t)
        anySolo = anySolo || (sequencer.isActive(t) && params.at(trackParamIndex(t, pSolo)).boolValue());
    for (int v = 0; v < Engine::tb303Count; ++v)
        if (const Parameter* solo = params.find(mixerTrackOwner(ChannelMixer::tb303Track(v)) + ".solo"))
            anySolo = anySolo || solo->boolValue();
    // the 303s: their LEVEL, PAN and MUTE are their strips' fader, pan and cut
    for (int v = 0; v < Engine::tb303Count; ++v) {
        const std::string p = mixerTrackOwner(ChannelMixer::tb303Track(v));
        const Parameter* level = params.find(p + ".level");
        const Parameter* pan = params.find(p + ".pan");
        const Parameter* mute = params.find(p + ".mute");
        const Parameter* solo = params.find(p + ".solo");
        if (!level || !pan || !mute || !solo)
            continue;
        const bool audible = !mute->boolValue() && (!anySolo || solo->boolValue());
        const float gain = audible && level->value() > level->min() + 0.05f ? std::pow(10.0f, level->value() / 20.0f) : 0.0f;
        engine.setTrackMix(ChannelMixer::tb303Track(v), gain * std::min(1.0f, 1.0f - pan->value()), gain * std::min(1.0f, 1.0f + pan->value()));
    }
    for (int t = 0; t < count; ++t) {
        const Parameter& level = params.at(trackParamIndex(t, pLevel));
        const bool audible = sequencer.isActive(t) && !params.at(trackParamIndex(t, pMute)).boolValue() &&
                             (!anySolo || params.at(trackParamIndex(t, pSolo)).boolValue());
        // the bottom of the fader is off; the track keeps playing silently, so it is in time when raised
        const float gain = audible && level.value() > level.min() + 0.05f ? std::pow(10.0f, level.value() / 20.0f) : 0.0f;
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
            if (sampler && engine.isRunning())
                engine.unloadSfz(Sequencer::slotOf(t));
        }
    }
    updateTrackMix();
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
    case ParamRole::stardustCc:
        externalFx.setCc(index + 1, stardust::ccValue(index, param.value()));
        break;
    case ParamRole::evolverParam:
        evolverLink.sendParam(index / evolver::spec::paramCount, index % evolver::spec::paramCount, param.intValue());
        break;
    case ParamRole::tb303Mix:
        updateTrackMix();   // a 303's fader, pan, cut or solo: its strip, and every solo with it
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
            params.add(p + ".type", "FX", ParamKind::option, 0, static_cast<float>(fx::typeCount - 1), 1, 0,
                       ParamRole::fxType, slot, typeNames);
            for (int v = 0; v < fx::paramsPerSlot; ++v)
                params.add(p + ".p" + std::to_string(v + 1), "P" + std::to_string(v + 1), ParamKind::real, 0, 1, 0.02f, 0,
                           ParamRole::fxParam, slot * fx::paramsPerSlot + v);
        }
    };
    // the pool's tracks, then the 303s'
    std::vector<int> mixerTracks;
    for (int t = 0; t < tracks && t < Sequencer::poolSize; ++t)
        mixerTracks.push_back(t);
    for (int v = 0; v < ChannelMixer::tb303Tracks; ++v)
        mixerTracks.push_back(ChannelMixer::tb303Track(v));
    for (int t : mixerTracks) {
        const std::string p = mixerTrackOwner(t);
        inserts(p, ChannelMixer::trackSlot(t, 0));
        for (int b = 0; b < ChannelMixer::busCount; ++b)
            params.add(p + ".send." + static_cast<char>('a' + b), "Send", ParamKind::real, 0, 1, 0.02f, 0,
                       ParamRole::trackSend, t * ChannelMixer::busCount + b);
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

    // The two 303s: knobs as 0..1 positions (Tb303 maps them to their units), their place in
    // the mix, and the 16 steps of each pattern, so all of it lives in a session.
    for (int v = 0; v < Engine::tb303Count; ++v) {
        const std::string p = "tb303." + std::to_string(v + 1);
        for (int k = 0; k < Tb303::paramCount; ++k) {
            const int n = Tb303::positions(k);   // a switch steps between its positions
            params.add(p + "." + Tb303::key(k), Tb303::label(k), ParamKind::real, 0, 1, n > 0 ? 1.0f / static_cast<float>(n - 1) : 0.005f,
                       Tb303::defaultPosition(k), ParamRole::tb303Knob, v * Tb303::paramCount + k);
        }
        // its panel: the original's (with the Devil Fish's mods) or the TD-3-MO's, light or dark
        params.add(p + ".model", "Model", ParamKind::option, 0, 1, 1, static_cast<float>(v % 2), ParamRole::none, v, {"303", "MO"});
        params.add(p + ".look", "Look", ParamKind::option, 0, 1, 1, static_cast<float>(v % 2), ParamRole::none, v, {"LIGHT", "DARK"});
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
        for (int d = 0; d < MidiHub::destinationCount; ++d)
            destinations.emplace_back(MidiHub::destinationName(d));
        params.add(p + ".midi.dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::destinationCount - 1), 1, 0,
                   ParamRole::none, v, destinations);
        params.add(p + ".midi.channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, static_cast<float>(v + 1), ParamRole::none, v);
    }

    // Each board voice's MIDI OUT: where the roll on it, and the 1601 when it plays it, send
    // their notes. ODDY is the board itself, as before; anything else takes them to MIDI hardware.
    {
        std::vector<std::string> destinations;
        for (int d = 0; d < MidiHub::destinationCount; ++d)
            destinations.emplace_back(MidiHub::destinationName(d));
        for (int v = 0; v < SynthPlayer::voiceCount; ++v) {
            const std::string p = "synth.v" + std::to_string(v + 1) + ".midi";
            params.add(p + ".dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::destinationCount - 1), 1,
                       static_cast<float>(MidiHub::oddy), ParamRole::none, v, destinations);
            params.add(p + ".channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, static_cast<float>(v + 1), ParamRole::none, v);
        }
    }

    // The outboard Stardust: one plugin on the effects stick, so its values are global. They
    // go out as CC 1-22 and live in the session; the defaults are the stick's own program.
    for (int i = 0; i < stardust::paramCount; ++i) {
        const stardust::Param& s = stardust::param(i);
        const std::string label = std::string(stardust::groupName(s.group)).substr(0, std::string(stardust::groupName(s.group)).find(' ')) + " " + s.label;
        if (s.options > 0)
            params.add(std::string("stardust.") + s.key, label, ParamKind::option, 0, static_cast<float>(s.options - 1), 1, s.def,
                       ParamRole::stardustCc, i, {"OFF", "2 POLE", "4 POLE", "8 POLE"});
        else
            params.add(std::string("stardust.") + s.key, label, ParamKind::real, 0, 1, 1.0f / 127.0f, s.def, ParamRole::stardustCc, i);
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

void App::applyPrefs()
{
    prefs.load(prefsDir.empty() ? std::string() : prefsDir + "prefs.conf");
    stripPresets.load(prefsDir.empty() ? std::string() : prefsDir + "strip-presets.conf");
    Theme::setDark(prefs.get(Prefs::theme) == "dark");
    useFont(prefs.get(Prefs::font));
    odyssey.choosePorts(prefs.get(Prefs::odysseyOut), prefs.get(Prefs::odysseyIn));
    adcCalibration.load(prefs);
    // the ADS1115's range, as last chosen; the driver comes up at +-2.048 V every boot
    const std::string range = prefs.get(Prefs::adcRange);
    if (!range.empty()) {
        const std::string error = ControlProbe::setAdcRange(std::atof(range.c_str()));
        if (!error.empty())
            std::fprintf(stderr, "ads1115: range %s V not set: %s\n", range.c_str(), error.c_str());
    }
}

void App::moveSessions(const std::string& folder)
{
    const std::string root = folder.empty() ? prefsDir : folder;
    if (root == sessionsRoot)
        return;
    autosave();               // the state so far goes where it was going
    sessionStore.stop();      // waits for every queued write
    sessionsRoot = root;
    if (!sessionsRoot.empty())
        sessionStore.start(sessionsRoot);
    prefs.set(Prefs::sessionsDir, folder);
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

void App::restoreLastSession()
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
            return;
    }
    session.apply(body);
    std::printf("session: restored %s\n", from.c_str());
}

void App::autosave()
{
    std::string body;
    if (sessionStore.active() && session.captureIfChanged(body))
        sessionStore.pushAutosave(std::move(body));
}

void App::updateSessions()
{
    const std::string path = sessionDialog.takeOpenRequest();
    if (!path.empty()) {
        std::string body;
        if (SessionStore::read(path, body)) {
            autosave();  // whatever was playing stays recoverable from the ring
            session.apply(body);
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

bool App::saveScreenshot() const
{
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(renderer, &width, &height);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface)
        return false;
    const bool ok = SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) == 0 &&
                    SDL_SaveBMP(surface, options.screenshotPath.c_str()) == 0;
    SDL_FreeSurface(surface);
    if (ok)
        std::printf("screenshot %s\n", options.screenshotPath.c_str());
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
        else
            std::fprintf(stderr, "--set %s: no such parameter\n", set.c_str());
    }

    const bool screenshot = !options.screenshotPath.empty();
    auto lastInput = std::chrono::steady_clock::now();
    for (int frame = 0; !quit; ++frame) {
        SDL_Event event;
        bool input = false;
        while (SDL_PollEvent(&event)) {
            handleEvent(event);
            input = true;
        }
        // Idle (no finger down, nothing touched for a second): every other display refresh is
        // enough, and halves the drawing. A touch wakes it at once.
        const auto now = std::chrono::steady_clock::now();
        if (input || primaryFinger >= 0)
            lastInput = now;
        if (!screenshot && frame % 2 == 1 && now - lastInput > std::chrono::seconds(1)) {
            if (SDL_WaitEventTimeout(&event, 16)) {
                handleEvent(event);
                lastInput = std::chrono::steady_clock::now();
            } else {
                continue;
            }
        }
        drawFrame();
        if (screenshot && frame + 1 >= options.screenshotFrames)
            return saveScreenshot() ? 0 : 1;
        SDL_RenderPresent(renderer);
        if (screenshot)
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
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
    handlers.program = [&](int unit, const std::uint8_t* program) {
        for (int n = 0; n < evolver::spec::paramCount; ++n)
            take(unit, n, program[n]);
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
        evolverLink.sendProgram(unit, program);
    };
    evolverLink.poll(handlers);
}
