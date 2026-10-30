#pragma once

#include "ControlSource.hpp"
#include "Engine.hpp"
#include "MenuBar.hpp"
#include "Parameters.hpp"
#include "PlaceholderView.hpp"
#include "PositionBar.hpp"
#include "Sequencer.hpp"
#include "SequencerView.hpp"
#include "SettingsView.hpp"
#include "Transport.hpp"
#include "TransportBar.hpp"

#include <SDL.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/// @brief The application: SDL window/renderer, Dear ImGui and the main loop.
///
/// The screen is laid out top to bottom as the transport bar, the position row, the current view,
/// and the menu bar. It also owns the audio/MIDI @ref Engine, the @ref Transport and the
/// @ref Sequencer.
class App {
public:
    /// @brief Command-line options parsed in Main.cpp.
    struct Options {
        bool fullscreen = false;    ///< Fill the display (KMS/DRM on the Pi).
        int width = 800;            ///< Window width when not fullscreen.
        int height = 480;           ///< Window height when not fullscreen.
        bool debugInput = false;    ///< Log touch events.
        std::string screenshotPath; ///< Non-empty: render headless, save a BMP here and exit.
        int screenshotFrames = 90;  ///< Frames to render before the screenshot.
        bool startPlaying = false;  ///< Start the transport at launch.
        int expandTrack = -1;       ///< Track whose properties open at launch, or -1.
        std::string view;           ///< View to start on, or empty for the default.
    };

    /// @brief Construct with parsed options.
    explicit App(Options options);
    ~App();

    /// @brief Run the main loop (or render one headless screenshot) until quit.
    /// @return Process exit code.
    int run();

private:
    bool init();                               ///< @brief Create the window/renderer, ImGui and the engine.
    void shutdown();                           ///< @brief Tear everything down in reverse.
    void handleEvent(const SDL_Event& event);  ///< @brief Dispatch one SDL event.
    void handleTouch(const SDL_Event& event);  ///< @brief Feed a touch finger straight to ImGui.
    void drawFrame();                          ///< @brief Build and render one UI frame.
    void triggerSteps();                       ///< @brief Fire engine notes on sequencer step onsets.
    void registerParameters();                 ///< @brief Register the automatable parameters.
    void pollControls();                       ///< @brief Poll control sources, then apply changed params.
    void applyParameter(const Parameter& param);  ///< @brief Apply one changed parameter to the model/engine.
    bool saveScreenshot() const;               ///< @brief Save the current frame as a BMP.

    Options options;                        ///< Parsed options.
    SDL_Window* window = nullptr;           ///< SDL window.
    SDL_Renderer* renderer = nullptr;       ///< SDL renderer backing ImGui.
    bool imguiReady = false;                ///< Whether ImGui is initialised.
    bool quit = false;                      ///< Main-loop exit flag.
    SDL_FingerID primaryFinger = -1;        ///< The finger currently fed to ImGui, or -1.
    std::vector<int> lastStep;              ///< Per-track step last triggered, for onset detection.

    Parameters params;                      ///< All automatable parameters (UI + external sources write them).
    std::vector<std::unique_ptr<ControlSource>> controls;  ///< External automation (MIDI, I2C-HUI, ...).
    std::vector<std::uint64_t> appliedGen;  ///< Last-applied generation per parameter.
    std::vector<std::string> sfzInstruments; ///< Available SFZ instrument paths (for sample tracks).
    std::vector<int> sfzVariationCounts;     ///< Variation (region) count per instrument, same order.

    Engine engine;                ///< Audio/MIDI backend.
    Transport transport;          ///< Play state and tempo.
    Sequencer sequencer;          ///< Tracks and global position.
    SequencerView sequencerView;  ///< x0x step view.
    PlaceholderView samplerView;  ///< Sampler view (placeholder).
    PlaceholderView synthView;    ///< Synth view (placeholder).
    PlaceholderView mixerView;    ///< Mixer view (placeholder).
    SettingsView settingsView;    ///< Audio/MIDI device settings.
    TransportBar transportBar;    ///< Top transport bar.
    PositionBar positionBar;      ///< Position row under the transport.
    MenuBar menuBar;              ///< Bottom view-switcher.
};
