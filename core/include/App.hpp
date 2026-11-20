#pragma once

#include "ControlSource.hpp"
#include "X0xView.hpp"
#include "Seq1601.hpp"
#include "SynthPatches.hpp"
#include "SynthPlayer.hpp"
#include "SynthView.hpp"
#include "Tb303View.hpp"
#include "Engine.hpp"
#include "MenuBar.hpp"
#include "MixerView.hpp"
#include "ModSources.hpp"
#include "OscSender.hpp"
#include "Parameters.hpp"
#include "SamplePacks.hpp"
#include "OdysseyLink.hpp"
#include "EvolverLink.hpp"
#include "EvolverView.hpp"
#include "PlaceholderView.hpp"
#include "AdcCalibration.hpp"
#include "ControlProbe.hpp"
#include "ModMatrix.hpp"
#include "ExternalFx.hpp"
#include "MidiHub.hpp"
#include "StripPresets.hpp"
#include "Tb303Bank.hpp"
#include "ModView.hpp"
#include "PositionBar.hpp"
#include "Prefs.hpp"
#include "Sequencer.hpp"
#include "Session.hpp"
#include "SessionDialog.hpp"
#include "SessionStore.hpp"
#include "SettingsView.hpp"
#include "Transport.hpp"
#include "TransportBar.hpp"
#include "VideoControl.hpp"
#include "VideoView.hpp"

#include <SDL.h>

class MidiControl;

#include <chrono>
#include <cstdint>
#include <memory>
#include <map>
#include <utility>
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
        int videoEdit = -1;         ///< Shader parameter whose modulation editor opens at launch, or -1.
        int stepMenuTrack = -1;     ///< Track whose step menu opens at launch, or -1.
        int stepMenuStep = 0;       ///< Step of that menu.
        int synthPage = 0;          ///< Page of the drum synth's properties shown at launch.
        int synthTab = 0;           ///< Tab of the SYNTH screen shown at launch (0 = ROLL).
        int settingsTab = 0;        ///< Tab of the SETTINGS screen shown at launch (0 = AUDIO).
        bool dark = false;          ///< Start in the dark theme, whatever the settings say.
        bool seqNotes = false;      ///< Start with the step sequencer playing the synth.
        int effects = -1;           ///< Track (32-35 = buses A-D, 36 mix, 37 input) whose mixer effects open at launch, or -1.
        int effectsPage = 0;        ///< Page of those effects: 0 inserts, 1 EQ, 2 compressor, 3 Stardust.
        int stripExpand = -1;       ///< A console strip opened at launch, or -1.
        int stripPresets = -1;      ///< A strip's presets page opened at launch, or -1.
        int tbView = 0;             ///< The 303s' sequencer view at launch: 0 STEPS, 1 RANDOM.
        float uiScale = 0.0f;       ///< UI scale of the main screen; 0 = from the panel's size (see uiScaleFor).
        std::vector<std::string> sets;  ///< "id=value" parameters set at launch (for screenshots).
        std::vector<std::string> addTracks;  ///< Tracks added at launch: "sampler", "drumsynth" or "midi".
        int autosaveSeconds = 30;   ///< How often the state is checked and, if changed, autosaved.
        std::string sessionDir;     ///< Directory for session files; empty = the app's data directory.
        std::string dialog;         ///< Session dialog to show at launch ("open", "save"), or empty.
        bool fresh = false;         ///< Start empty instead of reloading the last state.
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
    void handleTouch(const SDL_Event& event);  ///< @brief Feed a touch finger straight to ImGui (of its screen).
    /// @brief Open the second window on display @p display: the small panel, showing MOD. @return success.
    bool openSecondScreen(int display);
    void drawSecondScreen();                   ///< @brief Build, render and show the second window's frame.
    void closeSecondScreen();                  ///< @brief Tear the second window down.
    /// @brief Which screen a touch device drives: 1 the second (the small panel), else 0.
    int screenOfTouch(SDL_TouchID device);
    void drawFrame();                          ///< @brief Build and render one UI frame.
    void triggerSteps();                       ///< @brief Fire engine notes on sequencer step onsets.
    /// @brief Play a step of a sampler track. @return its hit level, or a negative value if it has no sound.
    float triggerSample(int track, const Track::Step& data, double stepSeconds, int hits);
    /// @brief Play a step of a drum synth track.
    void triggerDrum(int track, const Track::Step& data, double stepSeconds, int hits);
    /// @brief Send a step to the track's MIDI OUT destination: its notes (ratchets included), and
    ///        on a MIDI track its tone offsets as controllers.
    void triggerMidi(int track, const Track::Step& data, double stepSeconds, int hits);
    /// @brief The 303s' steps to their MOD sources and MIDI outs. Every frame.
    void tb303Outputs();
    void pushEngineState();                    ///< @brief Give the engine every parameter it keeps itself.
    void sendToEngine(const Parameter& param); ///< @brief Pass one drum synth, effect, send or bus parameter on.
    void registerMixerParameters(int tracks);  ///< @brief Inserts and sends of every track, and the buses.
    /// @brief The screen showing track @p track.
    SequencerView& viewOfTrack(int track);
    /// @brief Decay the trigger envelopes one frame (they feed the OSC stream and the mod sources).
    void decayEnvelopes();
    /// @brief Stream beat/trigger envelopes to the visualizer over OSC (no-op unless a target is set).
    void sendOsc();
    void registerParameters();                 ///< @brief Register the automatable parameters.
    void pollControls();                       ///< @brief Poll control sources, then apply changed params.
    void runModulation();                      ///< @brief Run the MOD routes once (before the parameters are applied).
    void applyParameter(const Parameter& param);  ///< @brief Apply one changed parameter to the model/engine.
    /// @brief Write a per-track SFZ (the machine's regions + the chosen filter) and return its path.
    /// @param slot       Track/sample-engine slot.
    /// @param machine    Machine index in @ref packs, or <0 for none (returns "").
    /// @param filterType 0 OFF (no filter), 1 LP, 2 HP, 3 BP.
    std::string writeTrackSfz(int slot, int machine, int filterType);
    void sendTrackSampleCc(int track);         ///< @brief Push the track's filter/envelope CCs to the sample engine.
    void loadTrackMachine(int track);          ///< @brief Load a track's machine into its engine slot.
    void updateTrackMix();                     ///< @brief Push every track's fader, pan, mute and solo to the engine.
    void loadAllTracks();                      ///< @brief Load every track's machine.
    void updateLayout();                       ///< @brief Follow tracks being added and removed.
    void resetTrack(int track);                ///< @brief Put every parameter of a track back to its start value.
    void retryEngine();                        ///< @brief Keep trying to open the audio device if it failed.
    void autosave();                           ///< @brief Queue the state for the ring if it changed.
    /// @brief Reload the last state at start-up: the newest autosave, else the newest named save.
    void restoreLastSession();
    void loadFonts(float size);                ///< @brief Load every font shipped in fonts/.
    void useFont(const std::string& file);     ///< @brief Make @p file the UI font; "" = the default.
    void applyPrefs();                         ///< @brief Load the saved settings and apply them.
    void moveSessions(const std::string& folder);  ///< @brief Keep sessions in @p folder; "" = the default.
    void attachSettings();                     ///< @brief Give the settings screen the App's side.
    void updateSessions();                     ///< @brief Open a chosen session; run the autosave timer.
    bool saveScreenshot() const;               ///< @brief Save the current frame as a BMP.

    Options options;                        ///< Parsed options.
    SDL_Window* window = nullptr;           ///< SDL window: the main screen.
    SDL_Renderer* renderer = nullptr;       ///< SDL renderer backing ImGui.
    ImGuiContext* mainContext = nullptr;    ///< The main screen's ImGui.
    float mainScale = 1.0f;                 ///< The main screen's UI scale.
    /// @brief The second display (the small panel beside the controls): its own window, ImGui
    ///        and scale, showing the MOD routes. Absent with a single display.
    struct SecondScreen {
        SDL_Window* window = nullptr;
        SDL_Renderer* renderer = nullptr;
        ImGuiContext* context = nullptr;
        float scale = 1.0f;
        SDL_FingerID finger = -1;           ///< its primary finger, -1 when none is down
        unsigned int frame = 0;             ///< main frames counted, for drawing it on every other one
    } second;
    std::map<SDL_TouchID, int> touchScreens;   ///< touch device -> screen, worked out once each
    bool imguiReady = false;                ///< Whether ImGui is initialised.
    bool quit = false;                      ///< Main-loop exit flag.
    SDL_FingerID primaryFinger = -1;        ///< The finger currently fed to ImGui, or -1.
    std::vector<int> lastStep;              ///< Per-track step last triggered, for onset detection.
    std::vector<int> midiCutoff, midiReso;  ///< Per-track controller last sent for a step's tone, -1 = none yet.
    bool wasPlaying = false;                ///< The transport ran last frame (a stop ends the MIDI notes).
    Tb303Bank tb303Bank;                    ///< The 303s' patterns.
    StripPresets stripPresets;              ///< Named channel strip settings, beside the preferences.
    std::array<std::uint32_t, 4> tb303Seen{};   ///< Each 303's step count last frame (a change: a new step).
    /// @brief Roll / 1601 notes sounding on MIDI hardware: voice, note -> destination, channel, so
    ///        each ends where it started even if the voice's MIDI OUT changed meanwhile.
    std::map<std::pair<int, int>, std::pair<int, int>> routedNotes;
    OscSender osc;                          ///< Optional OSC feed to the Pi Zero visualizer.
    std::vector<float> trackEnv;            ///< Per-track trigger envelope (set on hit, decays each frame).
    float hitEnv = 0.0f;                    ///< Global trigger envelope: any track firing kicks it up.
    std::chrono::steady_clock::time_point nextAutosave;     ///< When the state is next checked.
    std::chrono::steady_clock::time_point nextEngineRetry;  ///< When the audio device is next tried.
    std::uint64_t appliedLayout = ~0ull;    ///< Sequencer::layoutVersion last followed.
    std::vector<bool> activeTracks;         ///< Tracks in use when the layout was last followed.
    bool profiling = false;                 ///< GROOVECAN_PROFILE set: print the load every 10 s.
    std::int64_t uiNanos = 0;               ///< UI time since the last report.
    int uiFrames = 0;                       ///< Frames since the last report.
    std::int64_t submitNanos = 0;           ///< ... of it, handing the frame to the renderer.
    std::int64_t vertices = 0;              ///< Vertices drawn since the last report.
    std::chrono::steady_clock::time_point profileStart, nextProfile;  ///< Report period.
    int engineRetries = 0;                  ///< Attempts made to open the audio device after a failure.
    std::uint64_t watchedFrames = 0;        ///< Engine::framesRendered when it last moved.
    std::chrono::steady_clock::time_point lastAudioProgress;  ///< When it last moved.

    static constexpr const char* defaultFont = "Roboto-Medium.ttf";  ///< UI font unless one is chosen.
    Prefs prefs;                            ///< Settings that outlive a session: ports, folders, theme, font.
    MidiHub midiHub{prefs};                 ///< Notes out to MIDI hardware: the tracks' MIDI OUT.
    ControlProbe controlProbe;              ///< The hardware controls: touch, I2C, the AD/DA hat.
    ExternalFx externalFx;                  ///< The outboard Stardust on the effects stick (USB gadget).
    AdcCalibration adcCalibration;          ///< The analogue inputs' usable ranges.
    ModMatrix modMatrix;                    ///< The MOD screen's routes.
    std::array<float, 2> dacSent{-1.0f, -1.0f};  ///< Last DAC values sent, 0..1, so unchanged ones are not re-sent.
    MidiControl* midiControl = nullptr;     ///< The control input, owned by @ref controls.
    std::vector<std::pair<std::string, ImFont*>> fonts;  ///< Loaded fonts by file name.
    std::string sessionsRoot;               ///< Folder session files are kept in now.
    int touchCount = 0;                     ///< Fingers down since start.
    std::chrono::steady_clock::time_point lastTouch;  ///< When the last one came down.
    float lastTouchX = 0.0f, lastTouchY = 0.0f;       ///< Where, 0..1.
    Parameters params;                      ///< All automatable parameters (UI + external sources write them).
    std::vector<std::unique_ptr<ControlSource>> controls;  ///< External automation (MIDI, I2C-HUI, ...).
    std::vector<std::uint64_t> appliedGen;  ///< Last-applied generation per parameter.
    SamplePacks packs;                      ///< Drum-machine SFZ catalog for sample tracks.
    std::string prefsDir;                   ///< Writable dir for per-track generated SFZ files.
    ModSources modSources;                  ///< Everything that can modulate a shader parameter.
    VideoControl video;                     ///< Pi Zero shader selection + modulation matrix.

    Engine engine;                ///< Audio/MIDI backend.
    Transport transport;          ///< Play state and tempo.
    Sequencer sequencer;          ///< Tracks and global position.
    SessionStore sessionStore;    ///< Session files and the writer thread.
    OdysseyLink odyssey;          ///< Link to the odyssey synth board, if it is attached.
    SynthPatches synthPatches;    ///< The odyssey patches the Core holds.
    Seq1601 seq1601;              ///< The 1601-style step sequencer, run on this machine.
    SynthPlayer synthPlayer;      ///< The synth voices' piano rolls, and their playback.
    Session session;              ///< Live state <-> session text.
    SessionDialog sessionDialog;  ///< Open/save file browser.
    X0xView x0xView;              ///< The x0x screen: sampler, drum synth and MIDI tracks on one grid.
    SynthView rollView;           ///< The ROLL screen: the odyssey voices' piano rolls.
    SynthView seqView;            ///< The 1601 screen: the step sequencer and where it plays.
    SynthView synthView;          ///< The ODDY screen: the odyssey board's patch pages.
    Tb303View tb303View;          ///< The 303 screen: two Open303 voices, their patterns and knobs.
    EvolverLink evolverLink;      ///< SysEx to and from the Evolvers (the Teensy's two, two external).
    EvolverView evolverView;      ///< The EVO screen: the Mono Evolver's panel.
    int evolverParamBase = -1;    ///< Index of "evo.1.0"; the 512 Evolver parameters follow it.
    void registerEvolverParameters();   ///< @brief The four units' 128 program parameters each.
    void pollEvolvers();                ///< @brief What the Evolvers sent; a newly found one brought up to date.
    MixerView mixerView;          ///< Track strips and level meters.
    VideoView videoView;          ///< Visualizer shader + modulation routing.
    ModView modView;              ///< The MOD screen.
    SettingsView settingsView;    ///< Audio, MIDI, folder and UI settings.
    TransportBar transportBar;    ///< Top transport bar.
    PositionBar positionBar;      ///< Position row under the transport.
    MenuBar menuBar;              ///< Bottom view-switcher.
};
