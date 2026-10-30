#include "App.hpp"

#include "MidiControl.hpp"
#include "Theme.hpp"

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>

namespace {
// Parameter layout: index 0 is the tempo, then paramsPerTrack per track (see App::registerParameters).
constexpr int paramsPerTrack = 9;
enum TrackParam { pSource, pTune, pDecay, pInstrument, pVariation, pLength, pDivision, pMute, pOutput };
int trackParamIndex(int track, TrackParam which) { return 1 + track * paramsPerTrack + which; }
}

App::App(Options options)
    : options(std::move(options))
    , sequencerView(sequencer, params)
    , samplerView("SAMPLER", "Teensy kits and sample slots")
    , synthView("SYNTH", "coming later")
    , mixerView("MIXER", "8 Teensy voice outputs + Behringer in/out")
    , settingsView(engine)
    , transportBar(transport, sequencer, params)
    , positionBar(sequencer)
    , menuBar({&sequencerView, &samplerView, &synthView, &mixerView, &settingsView})
{
}

App::~App()
{
    shutdown();
}

bool App::init()
{
    // touch is fed to ImGui in handleTouch(), so no emulated mouse events on top of it
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return false;
    }

    Uint32 windowFlags = SDL_WINDOW_ALLOW_HIGHDPI;
    if (options.fullscreen)
        windowFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    window = SDL_CreateWindow("groovecan", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, options.width,
                              options.height, windowFlags);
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
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigInputTrickleEventQueue = true;

    const float uiScale = std::min(outputWidth / Theme::designWidth, outputHeight / Theme::designHeight);
    Theme::apply(uiScale);

    char* basePath = SDL_GetBasePath();
    const std::string fontPath = std::string(basePath ? basePath : "./") + "fonts/Roboto-Medium.ttf";
    SDL_free(basePath);
    if (!io.Fonts->AddFontFromFileTTF(fontPath.c_str(), Theme::baseFontSize * uiScale)) {
        std::fprintf(stderr, "font %s not found, using the built-in one\n", fontPath.c_str());
        io.Fonts->AddFontDefault();
    }

    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);
    imguiReady = true;

    if (!options.view.empty() && !menuBar.select(options.view.c_str()))
        std::fprintf(stderr, "unknown view %s\n", options.view.c_str());
    if (options.expandTrack >= 0)
        sequencerView.setExpanded(options.expandTrack, true, false);
    if (options.startPlaying)
        transport.play();

    lastStep.assign(sequencer.tracks().size(), -1);

    // Discover SFZ instruments deployed next to the binary (packs/), for sample-source tracks.
    char* packsBase = SDL_GetBasePath();
    const std::string packsDir = std::string(packsBase ? packsBase : "./") + "packs";
    SDL_free(packsBase);
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(packsDir, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file() && it->path().extension() == ".sfz")
                sfzInstruments.push_back(it->path().string());
        std::sort(sfzInstruments.begin(), sfzInstruments.end());
        // count the variations (<region> lines) in each instrument, to bound its VAR parameter
        sfzVariationCounts.reserve(sfzInstruments.size());
        for (const std::string& path : sfzInstruments) {
            int count = 0;
            if (std::FILE* f = std::fopen(path.c_str(), "r")) {
                char line[256];
                while (std::fgets(line, sizeof line, f))
                    if (std::strstr(line, "<region>"))
                        ++count;
                std::fclose(f);
            }
            sfzVariationCounts.push_back(count > 0 ? count : 1);
        }
    }
    registerParameters();

    // Audio/MIDI engine + external control. Skipped in headless screenshot runs, which have no audio
    // device and must stay deterministic; a failure to open audio is non-fatal so the UI still comes up.
    if (options.screenshotPath.empty()) {
        char* prefPath = SDL_GetPrefPath("groovecan", "groovecan");
        engine.setConfigPath(std::string(prefPath ? prefPath : "") + "settings.conf");
        SDL_free(prefPath);
        if (!engine.start())
            std::fprintf(stderr, "engine failed to start; continuing without audio\n");

        // MIDI control: a virtual input port, with default CC bindings for the synth tune/decay so
        // an external controller automates the same parameters the UI edits.
        auto midi = std::make_unique<MidiControl>();
        if (midi->open(-1)) {
            const int tracks = std::min<int>(8, static_cast<int>(sequencer.tracks().size()));
            for (int i = 0; i < tracks; ++i) {
                midi->bind(20 + i, "track." + std::to_string(i) + ".synth.tune");
                midi->bind(30 + i, "track." + std::to_string(i) + ".synth.decay");
            }
            controls.push_back(std::move(midi));
        }

        // push the current parameter state to every surface once (HUI displays, LEDs, motor faders)
        for (int i = 0; i < params.count(); ++i)
            for (std::unique_ptr<ControlSource>& control : controls)
                control->sync(params.at(i));
    }
    return true;
}

void App::shutdown()
{
    engine.stop();
    if (imguiReady) {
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
    if (event.type == SDL_FINGERDOWN && primaryFinger < 0)
        primaryFinger = finger.fingerId;
    if (finger.fingerId != primaryFinger)
        return;

    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(finger.x * io.DisplaySize.x, finger.y * io.DisplaySize.y);
    if (event.type == SDL_FINGERDOWN) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    } else if (event.type == SDL_FINGERUP) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        primaryFinger = -1;
    }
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
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    pollControls();
    transport.update();
    sequencer.update(transport.tick(), transport.isPlaying());
    triggerSteps();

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

    ImGui::End();
    ImGui::Render();

    const ImGuiIO& io = ImGui::GetIO();
    SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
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

    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const int step = tracks[i].position();
        if (step == lastStep[i])
            continue;
        lastStep[i] = step;
        if (step < 0 || !tracks[i].step(step) || tracks[i].isMuted())
            continue;

        const int track = static_cast<int>(i);
        if (params.at(trackParamIndex(track, pSource)).intValue() == 0) {
            // synth: tune -> pitch (0.5x..2x), decay -> per-note amp decay seconds
            const float tune = params.at(trackParamIndex(track, pTune)).value();
            const float decay = params.at(trackParamIndex(track, pDecay)).value();
            const float pitch = std::exp2(2.0f * (tune - 0.5f));
            const float decaySeconds = 0.02f + decay * decay * 2.0f;
            engine.noteOn(track % 8, 0.85f, pitch, decaySeconds);
        } else {
            // sample: SFZ instrument on the track's slot, variation selects the key
            const int variation = params.at(trackParamIndex(track, pVariation)).intValue();
            engine.sampleNoteOn(track, 36 + variation, 100);
        }
    }
}

void App::registerParameters()
{
    params.add("transport.tempo", "Tempo", ParamKind::integer, 40, 300, 1, transport.tempo(),
               ParamRole::tempo, -1);
    const int tracks = static_cast<int>(sequencer.tracks().size());
    const float maxInstrument =
        sfzInstruments.empty() ? 0.0f : static_cast<float>(sfzInstruments.size() - 1);
    // Friendly instrument names from the SFZ filenames, e.g. "tr808_bd.sfz" -> "tr808 bd".
    std::vector<std::string> instrumentNames;
    instrumentNames.reserve(sfzInstruments.size());
    for (const std::string& path : sfzInstruments) {
        std::string name = std::filesystem::path(path).stem().string();
        std::replace(name.begin(), name.end(), '_', ' ');
        instrumentNames.push_back(name);
    }
    for (int i = 0; i < tracks; ++i) {
        const std::string p = "track." + std::to_string(i);
        // Order must match the TrackParam enum / trackParamIndex().
        params.add(p + ".source", "Source", ParamKind::option, 0, 1, 1, 0, ParamRole::trackSource, i,
                   {"SYNTH", "SAMPLE"});
        params.add(p + ".synth.tune", "Tune", ParamKind::real, 0, 1, 0.05f, 0.5f, ParamRole::trackSynthTune, i);
        params.add(p + ".synth.decay", "Decay", ParamKind::real, 0, 1, 0.05f, 1.0f, ParamRole::trackSynthDecay, i);
        params.add(p + ".sample.inst", "Instrument", ParamKind::option, 0, maxInstrument, 1,
                   std::min<float>(static_cast<float>(i), maxInstrument), ParamRole::trackSampleInstrument, i,
                   instrumentNames);
        params.add(p + ".sample.var", "Variation", ParamKind::integer, 0, 24, 1, 0, ParamRole::trackSampleVariation, i);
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
    }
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

    auto loadTrackInstrument = [&](int t) {
        if (sfzInstruments.empty())
            return;
        const int idx = std::min<int>(params.at(trackParamIndex(t, pInstrument)).intValue(),
                                      static_cast<int>(sfzInstruments.size()) - 1);
        if (engine.isRunning())
            engine.loadSfz(t, sfzInstruments[static_cast<std::size_t>(idx)]);
        // bound VAR to this instrument's variation count
        const int count = sfzVariationCounts[static_cast<std::size_t>(idx)];
        params.at(trackParamIndex(t, pVariation)).setRange(0.0f, static_cast<float>(std::max(0, count - 1)));
    };

    switch (param.role()) {
    case ParamRole::tempo:
        transport.setTempo(param.value());
        break;
    case ParamRole::trackSource:
        if (validTrack) {
            const bool sample = param.intValue() == 1;
            tracks[track].setSource(sample ? Track::Source::sample : Track::Source::synth);
            if (sample)
                loadTrackInstrument(track);  // make sure the chosen SFZ is loaded
        }
        break;
    case ParamRole::trackSampleInstrument:
        if (validTrack)
            loadTrackInstrument(track);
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
        break;
    case ParamRole::trackOutput:
        if (validTrack)
            tracks[track].setOutput(param.intValue());
        break;
    default:
        break;  // tune/decay/variation are read when a step triggers; nothing to apply here
    }

    // Sync the change out to the control surfaces (HUI displays, motor faders, LEDs).
    for (std::unique_ptr<ControlSource>& control : controls)
        control->sync(param);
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

    const bool screenshot = !options.screenshotPath.empty();
    for (int frame = 0; !quit; ++frame) {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            handleEvent(event);
        drawFrame();
        if (screenshot && frame + 1 >= options.screenshotFrames)
            return saveScreenshot() ? 0 : 1;
        SDL_RenderPresent(renderer);
        if (screenshot)
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    return 0;
}
