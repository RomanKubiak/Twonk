#include "App.hpp"

#include "Theme.hpp"

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>

App::App(Options options)
    : options(std::move(options))
    , sequencerView(sequencer)
    , samplerView("SAMPLER", "Teensy kits and sample slots")
    , synthView("SYNTH", "coming later")
    , mixerView("MIXER", "8 Teensy voice outputs + Behringer in/out")
    , settingsView(engine)
    , transportBar(transport, sequencer)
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

    // Audio/MIDI engine. Skipped in headless screenshot runs, which have no audio device and must
    // stay deterministic; a failure to open audio is non-fatal so the UI still comes up.
    if (options.screenshotPath.empty()) {
        char* prefPath = SDL_GetPrefPath("groovecan", "groovecan");
        engine.setConfigPath(std::string(prefPath ? prefPath : "") + "settings.conf");
        SDL_free(prefPath);
        if (!engine.start())
            std::fprintf(stderr, "engine failed to start; continuing without audio\n");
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
    // audio thread. Timing is at UI-frame granularity for now; moving the sequencer clock into the
    // audio callback is the next step for sample-accurate triggers.
    if (!engine.isRunning())
        return;

    std::vector<Track>& tracks = sequencer.tracks();
    if (lastStep.size() != tracks.size())
        lastStep.assign(tracks.size(), -1);

    // Demo mapping: each track drives one slot of the synthesized kit seeded in Engine::start().
    constexpr int demoKitSlots = 8;
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const int step = tracks[i].position();
        if (step == lastStep[i])
            continue;
        lastStep[i] = step;
        if (step >= 0 && tracks[i].step(step) && !tracks[i].isMuted())
            engine.noteOn(static_cast<int>(i % demoKitSlots));
    }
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
