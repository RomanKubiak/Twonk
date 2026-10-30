#pragma once

#include "MenuBar.hpp"
#include "PlaceholderView.hpp"
#include "PositionBar.hpp"
#include "Sequencer.hpp"
#include "SequencerView.hpp"
#include "Transport.hpp"
#include "TransportBar.hpp"

#include <SDL.h>

#include <string>

// SDL window/renderer, Dear ImGui and the main loop. The screen is: transport bar, position row,
// the current view, and the menu bar at the bottom.
class App {
public:
    struct Options {
        bool fullscreen = false;
        int width = 800;
        int height = 480;
        bool debugInput = false;
        // headless check: render this many frames, save a BMP and exit
        std::string screenshotPath;
        int screenshotFrames = 90;
        bool startPlaying = false;
        int expandTrack = -1;
        std::string view;
    };

    explicit App(Options options);
    ~App();

    int run();

private:
    bool init();
    void shutdown();
    void handleEvent(const SDL_Event& event);
    void handleTouch(const SDL_Event& event);
    void drawFrame();
    bool saveScreenshot() const;

    Options options;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    bool imguiReady = false;
    bool quit = false;
    SDL_FingerID primaryFinger = -1;

    Transport transport;
    Sequencer sequencer;
    SequencerView sequencerView;
    PlaceholderView samplerView;
    PlaceholderView synthView;
    PlaceholderView mixerView;
    PlaceholderView settingsView;
    TransportBar transportBar;
    PositionBar positionBar;
    MenuBar menuBar;
};
