#pragma once

#include "NOTES/KeyArp.hpp"
#include "POLY/PolySeq.hpp"
#include "CELLS/Synths.hpp"
#include "CONTROL/ControlSource.hpp"
#include "DRUMS/ParamLocks.hpp"
#include "DRUMS/X0xView.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "NOTES/SCHALTWERK/Schaltwerk.hpp"
#include "CTRLR/SynthPatches.hpp"
#include "ROLL/SynthPlayer.hpp"
#include "ROLL/RollNotes.hpp"
#include "ROLL/RollView.hpp"
#include "CTRLR/SynthPatches.hpp"
#include "ACID/TB303/Tb303View.hpp"
#include "ACID/AcidView.hpp"
#include "MIXER/Tascam.hpp"
#include "MIDI/ComputerKeys.hpp"
#include "MIDI/LivePlay.hpp"
#include "MIDI/MidiThru.hpp"
#include "MIXER/RoutingView.hpp"
#include "CONFIG/DeviceStatus.hpp"
#include "CONTROL/QwiicDevices.hpp"
#include "CONTROL/Bluetooth.hpp"
#include "AUDIO/BtHeadphones.hpp"
#include "CONTROL/BtPads.hpp"
#include "AUDIO/Engine.hpp"
#include "UI/MenuBar.hpp"
#include "MIXER/MixerView.hpp"
#include "NOTES/NotesView.hpp"
#include "UI/TabGroupView.hpp"
#include "MIXER/MxrControl.hpp"
#include "MIXER/MxrView.hpp"
#include "InUse.hpp"
#include "MOD/ModSources.hpp"
#include "ParamPath.hpp"
#include "VJ/OscSender.hpp"
#include "Parameters.hpp"
#include "SAMPLER/SamplePacks.hpp"
#include "CTRLR/OdysseyLink.hpp"
#include "CTRLR/EvolverLink.hpp"
#include "CTRLR/EvolverView.hpp"
#include "LOOP/LooperView.hpp"
#include "CHIP/ChipView.hpp"
#include "POLY/PolyView.hpp"
#include "TON4BLE/Ton4bleView.hpp"
#include "ARRANGE/ArrangeView.hpp"
#include "ARRANGE/ClipAudio.hpp"
#include "99E/Rack99View.hpp"
#include "MOD/CoreModView.hpp"
#include "CTRLR/CtrlrView.hpp"
#include "DRONE/DroneView.hpp"
#include "NOTES/HIVE/HiveView.hpp"
#include "UI/PlaceholderView.hpp"
#include "CONTROL/AdcCalibration.hpp"
#include "CONTROL/ControlProbe.hpp"
#include "MOD/ModMatrix.hpp"
#include "CELLS/CellRack.hpp"
#include "MIXER/ExternalInserts.hpp"
#include "CELLS/CellMidi.hpp"
#include "MIDI/MidiHub.hpp"
#include "MIDI/MidiClockIn.hpp"
#include "MIDI/MidiPortWatch.hpp"
#include "MIDI/MidiSync.hpp"
#include "MediaWatch.hpp"
#include "MIXER/StripPresets.hpp"
#include "MIXER/InsertPresets.hpp"
#include "ACID/TB303/Tb303Bank.hpp"
#include "MOD/ModView.hpp"
#include "MOD/XyPad.hpp"
#include "MOD/XyPadView.hpp"
#include "GAME/ArcadeView.hpp"
#include "TRANSPORT/PositionBar.hpp"
#include "SESSION/Prefs.hpp"
#include "DRUMS/Sequencer.hpp"
#include "SESSION/Session.hpp"
#include "SESSION/SessionDialog.hpp"
#include "SESSION/SessionStore.hpp"
#include "CONFIG/SettingsView.hpp"
#include "TRANSPORT/Transport.hpp"
#include "TRANSPORT/TransportBar.hpp"
#include "VJ/VideoControl.hpp"
#include "VJ/VideoCapture.hpp"
#include "VJ/VideoView.hpp"
#include "NETWORK/Network.hpp"
#include "UI/Backlight.hpp"
#include "UI/Screens.hpp"

#include <SDL.h>

/// @file App.hpp
/// @brief The application: its window, its main loop and every part it owns.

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
        int settingsTab = 0;        ///< Tab of the SETTINGS screen shown at launch (0 = AUDIO).
        bool dark = false;          ///< Start in the dark theme, whatever the settings say.
        bool seqNotes = false;      ///< Start with the step sequencer playing the synth.
        int effects = -1;           ///< Track (32-35 = buses A-D, 36 mix, 37 input) whose mixer effects open at launch, or -1.
        int stripExpand = -1;       ///< A console strip opened at launch, or -1.
        int stripPresets = -1;      ///< A strip's presets page opened at launch, or -1.
        std::string effectList;     ///< An insert slot whose effect list opens at launch ("track.0.fx1"), or "".
        int tbView = 0;             ///< The 303s' sequencer view at launch: 0 STEPS, 1 RANDOM.
        bool evoSequencer = false;  ///< The EVO screen with its sequencer in the keyboard's place.
        bool loopDemo = false;      ///< A looper rack with a made-up loop in it, for screenshots.
        bool chipDemo = false;      ///< The first CHIP slots filled, for screenshots.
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
    void handleKey(const SDL_KeyboardEvent& key);   ///< @brief A computer's keyboard: into the field that is open, else play, pages and notes.
    void handleTouch(const SDL_Event& event);  ///< @brief Feed a touch finger straight to ImGui (of its screen).
    struct SecondScreen;
    /// @brief Open a further screen's window on display @p display: the small panel (@ref second) or
    ///        the strip (@ref strip). @p size is the window's when there is no such display (a
    ///        screenshot of the strip). @return success.
    bool openScreen(SecondScreen& screen, int display, const char* name, screens::Size size = {});
    void closeScreen(SecondScreen& screen);    ///< @brief Tear a further screen's window down.
    /// @brief Start @p screen's frame: its ImGui, its scale and one window over all of it. @return its size.
    ImVec2 beginScreen(SecondScreen& screen);
    /// @brief Render and show the frame, turned as the screen is; the main screen's ImGui again.
    void endScreen(SecondScreen& screen);
    void drawSecondScreen();                   ///< @brief The small panel's frame: ROUTES and XY PAD.
    void drawStrip();                          ///< @brief The strip's frame: MIXER, DRUMS, ROUTES, XY PAD and GAME.
    /// @brief Tabs of @p names at the top left of a further screen. @return the x after the last.
    float drawScreenTabs(SecondScreen& screen, const std::vector<const char*>& names);
    /// @brief The further screen a touch device drives; null: the main one.
    SecondScreen* screenOfTouch(SDL_TouchID device);
    void drawFrame();                          ///< @brief Build and render one UI frame of the main screen; run() shows it.
    void triggerSteps();                       ///< @brief Fire engine notes on sequencer step onsets.
    /// @brief Play a step of a sampler track. @param step which of its steps, for the parameter locks a hit looks up;
    ///        -1: none. @return its hit level, or a negative value if it has no sound.
    float triggerSample(int track, const Track::Step& data, double stepFrames, int hits, std::uint64_t frame, int step = -1);
    /// @brief The same for a drum machine's track: its sound, in the one cell of its machine. @return its level.
    float triggerMachine(int track, const Track::Step& data, double stepFrames, int hits, std::uint64_t frame, int step = -1);
    int machineStrip(int track) const;        ///< @brief The mixer track a drum machine's track comes out of.
    bool machineTrackHeard(int track);        ///< @brief Whether no other sound of its machine is soloed.
    void followMachines();                    ///< @brief Each drum machine there while its tracks are.
    /// @brief Play a step of a drum synth track.
    void triggerDrum(int track, const Track::Step& data, double stepSeconds, double stepFrames, int hits, std::uint64_t frame);
    /// @brief Send a step to the track's MIDI OUT destination: its notes (ratchets included), and
    ///        on a MIDI track its tone offsets as controllers.
    void triggerMidi(int track, const Track::Step& data, double stepSeconds, int hits, double delay);
    /// @brief Play the HIVE's step @p step (every octagon with a hit on it) on frame @p frame.
    void playHit(const Seq1601::NoteSink::Hit& h);   ///< @brief A HIVE's hit: on its sampler or drum track, or synth.
    void playSources();                              ///< @brief The NOTES page's sequencers, up to the horizon.
    /// @brief The 303s' MIDI OUT for 16th @p n of the transport, from their patterns, timed to
    ///        leave with their sound.
    void schedule303Midi(std::int64_t n, const TransportLine::Snapshot& line);
    /// @brief Seconds from now until frame @p frame of the sample clock is heard (0 if past).
    double secondsUntilHeard(double frame) const;
    /// @brief When frame @p frame is heard, on the steady clock.
    std::chrono::steady_clock::time_point heardAt(double frame) const;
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
    /// @brief PARTIALS' VJ loop: its levels to the C2 (partials.frag draws them), the grabber's
    ///        reading of the same spots back into its outside levels (FEEDBACK).
    void partialsVideo();
    void partialsThermal();
    void pollPads();
    void registerParameters();                 ///< @brief Register the automatable parameters.
    void pollControls();                       ///< @brief Poll control sources, then apply changed params.
    void movePad();                            ///< @brief Run the X/Y pad to now, before the routes read it.
    void runModulation();                      ///< @brief Run the MOD routes once (before the parameters are applied).
    void registerModSignals();                 ///< @brief The MOD matrix's sources that are signals, not parameters.
    void applyParameter(const Parameter& param);  ///< @brief Apply one changed parameter to the model/engine.
    /// @brief Write a per-track SFZ (the machine's regions + the chosen filter) and return its path.
    /// @param slot       Track/sample-engine slot.
    /// @param machine    Machine index in @ref packs, or <0 for none (returns "").
    /// @param filterType 0 OFF (no filter), 1 LP, 2 HP, 3 BP.
    std::string writeTrackSfz(int slot, int machine, int filterType);
    void sendTrackSampleCc(int track);         ///< @brief Push the track's filter/envelope CCs to the sample engine.
    void loadTrackMachine(int track);          ///< @brief Load a track's machine into its engine slot.
    /// @brief Per sample-engine slot, the (machine, filter) it holds, or (-1, -1): a kit tab sets a
    ///        new track's machine as the track comes into use, which would load it twice.
    std::vector<std::pair<int, int>> loadedSfz;
    void updateTrackMix();                     ///< @brief Push every track's fader, pan, mute and solo to the engine.
    void loadAllTracks();                      ///< @brief Load every track's machine.
    void updateLayout();                       ///< @brief Follow tracks being added and removed.
    std::vector<float> grooveGains;            ///< What each track's strip is raised by for its GROOVE.
    void resetTrack(int track);                ///< @brief Put every parameter of a track back to its start value.
    void retryEngine();                        ///< @brief Keep trying to open the audio device if it failed.
    void autosave();                           ///< @brief Queue the state for the ring if it changed.
    /// @brief Reload the last state at start-up: the newest autosave, else the newest named save.
    bool restoreLastSession();   ///< @return whether a session was found and loaded
    void loadFonts(float size);                ///< @brief Load every font shipped in fonts/.
    void useFont(const std::string& file);     ///< @brief Make @p file the UI font; "" = the default.
    void applyPrefs();                         ///< @brief Load the saved settings and apply them.
    void pollMedia();                          ///< @brief The media folder's drive went or came back: use what is there.
    void mediaAway();                          ///< @brief The drive went: carry on in the app's data folder.
    void mediaBack();                          ///< @brief The drive is back: carry on there, with what was made meanwhile.
    void openMedia(const std::string& root);   ///< @brief Sessions, loops and racks in @p root from now on.
    void userPacksAdded();                     ///< @brief Every sampler track may choose the packs just added.
    std::string mediaChosen() const;           ///< @brief The media folder asked for, there or not; "" = the default.
    void moveSessions(const std::string& folder);  ///< @brief Keep sessions in @p folder; "" = the default.
    void attachSettings();                     ///< @brief Give the settings screen the App's side.
    void updateSessions();                     ///< @brief Open a chosen session; run the autosave timer.
    bool saveScreenshot() const;               ///< @brief Save the current frame as a BMP.
    bool saveScreenshotTo(const std::string& path, SDL_Renderer* from = nullptr) const;   ///< @brief ... to @p path.
    /// @brief A screenshot asked for while running: the file ~/twonk/screenshot.request ("VIEW
    ///        [SETTINGS-TAB]") switches to that page for a few frames, saves ~/twonk/screen.bmp
    ///        and switches back (for checking the real screen from a distance). "MIX FX <target>"
    ///        ("MIX" for the mix's) opens that effects page first, as MixerView::openEffects; it
    ///        stays open.
    void screenshotRequest(int frame);
    std::string shotView; int shotFrames = 0; bool shotNow = false; std::string shotBack; int shotTabBack = -1; bool shotMxr = false;


    Options options;                        ///< Parsed options.
    SDL_Window* window = nullptr;           ///< SDL window: the main screen.
    SDL_Renderer* renderer = nullptr;       ///< SDL renderer backing ImGui.
    ImGuiContext* mainContext = nullptr;    ///< The main screen's ImGui.
    float mainScale = 1.0f;                 ///< The main screen's UI scale.
    /// @brief A further display: its own window, ImGui and scale.
    struct SecondScreen {
        const char* name = "";              ///< for the log
        SDL_Window* window = nullptr;
        SDL_Renderer* renderer = nullptr;
        ImGuiContext* context = nullptr;
        float scale = 1.0f;
        SDL_FingerID finger = -1;           ///< its primary finger, -1 when none is down
        ImFont* mono = nullptr;             ///< its own monospaced font (a font belongs to one ImGui)
        unsigned int frame = 0;             ///< main frames counted, for drawing it on every other one
        int page = 0;                       ///< the page showing
        screens::Turn turn;                 ///< how its picture is turned on the panel
        std::string shot;                   ///< a screenshot asked for: the file, taken as it is drawn next
    };
    SecondScreen second;                    ///< The small panel beside the controls: the MOD routes and the X/Y pad.
    SecondScreen strip;                     ///< The long 8.8" DSI panel: the mixer, the drums, the routes, the pad.
    Backlight stripLight;                   ///< The strip's backlight.
    int stripLightShown = 100;              ///< ... as last set, in percent
    std::map<SDL_TouchID, SecondScreen*> touchScreens;   ///< touch device -> screen, worked out once each
    bool imguiReady = false;                ///< Whether ImGui is initialised.
    bool quit = false;                      ///< Main-loop exit flag.
    SDL_FingerID primaryFinger = -1;        ///< The finger currently fed to ImGui, or -1.
    static constexpr double lookaheadSeconds = 0.1;   ///< how far ahead of the audio steps are queued:
                                                     ///< more than an idle UI frame (two refreshes) and a block
    std::int64_t nextTick = 0;              ///< The first transport tick not yet scheduled.
    bool scheduling = false;                ///< Steps are being scheduled (the transport runs).
    /// @brief A hit queued ahead: its envelope goes up when its frame is heard, not when queued.
    struct PendingHit {
        std::uint64_t frame;
        int track;
        float level;
    };
    std::vector<PendingHit> pendingHits;
    std::chrono::steady_clock::time_point nextLateReport{};   ///< when to say again how many steps came late
    std::vector<int> midiCutoff, midiReso;  ///< Per-track controller last sent for a step's tone, -1 = none yet.
    bool wasPlaying = false;                ///< The transport ran last frame (a stop ends the MIDI notes).
    Tb303Bank tb303Bank;                    ///< The 303s' patterns.
    StripPresets stripPresets;              ///< Named channel strip settings, beside the preferences.
    /// The insert effects' presets: their cells' and the user's, beside the preferences.
    InsertPresets insertPresets{[](const std::string& program) { return CellHost::defaultPath(program); }};
    std::array<std::uint32_t, 4> tb303Seen{};   ///< Each 303's step count last frame (a change: a new step).
    /// @brief Roll / 1601 notes sounding on MIDI hardware: voice, note -> destination, channel, so
    ///        each ends where it started even if the voice's MIDI OUT changed meanwhile.
    std::map<std::pair<int, int>, std::pair<int, int>> routedNotes;
    OscSender osc;                          ///< Optional OSC feed to the ODROID-C2 visualizer.
    std::vector<float> trackEnv;            ///< Per-track trigger envelope (set on hit, decays each frame).
    float hitEnv = 0.0f;                    ///< Global trigger envelope: any track firing kicks it up.
    std::chrono::steady_clock::time_point nextAutosave;     ///< When the state is next checked.
    std::chrono::steady_clock::time_point nextEngineRetry;  ///< When the audio device is next tried.
    std::uint64_t appliedLayout = ~0ull;    ///< Sequencer::layoutVersion last followed.
    std::vector<bool> activeTracks;         ///< Tracks in use when the layout was last followed.
    bool profiling = false;                 ///< TWONK_PROFILE set: print the load every 10 s.
    std::int64_t uiNanos = 0;               ///< UI time since the last report.
    int uiFrames = 0;                       ///< Frames since the last report.
    std::map<unsigned int, int> eventCounts;   ///< SDL events by type since the last report (profiling).
    std::int64_t submitNanos = 0;           ///< ... of it, handing the frame to the renderer.
    std::int64_t vertices = 0;              ///< Vertices drawn since the last report.
    std::chrono::steady_clock::time_point profileStart, nextProfile;  ///< Report period.
    int engineRetries = 0;                  ///< Attempts made to open the audio device after a failure.
    std::uint64_t watchedFrames = 0;        ///< Engine::framesRendered when it last moved.
    std::chrono::steady_clock::time_point lastAudioProgress;  ///< When it last moved.

    static constexpr const char* defaultFont = "Roboto-Medium.ttf";  ///< UI font unless one is chosen.
    Prefs prefs;                            ///< Settings that outlive a session: ports, folders, theme, font.
    std::array<std::string, ChannelMixer::groupTracks> groupNames;   ///< The mixer groups' names ("": GROUP N), in the session
    MidiHub midiHub{prefs};                 ///< Notes out to MIDI hardware: the tracks' MIDI OUT.
    ControlProbe controlProbe;              ///< The hardware controls: touch, I2C, the AD/DA hat.
    AdcCalibration adcCalibration;          ///< The analogue inputs' usable ranges.
    ModMatrix modMatrix;                    ///< The MOD screen's routes.
    std::array<float, 2> dacSent{-1.0f, -1.0f};  ///< Last DAC values sent, 0..1, so unchanged ones are not re-sent.
    MidiControl* midiControl = nullptr;     ///< The control input, owned by @ref controls.
    std::vector<std::pair<std::string, ImFont*>> fonts;  ///< Loaded fonts by file name.
    std::string sessionsRoot;               ///< The media folder in use: sessions, autosaves, loops, racks, drum packs.
    MidiClockIn midiClockIn;                ///< The clock of the device marked CLOCK IN.
    bool clockInLoaded = false;             ///< The one of the last run was taken up.
    MidiSync midiSync;                      ///< The transport kept to it.
    Transport::SyncSource syncSeen = Transport::SyncSource::internal;   ///< SYNC, as last looked at.
    MediaWatch mediaWatch;                  ///< Whether its drive is there.
    std::string localPacks;                 ///< The deployed packs beside the program, for while the drive is away.
    std::string userPacksDir;               ///< Where SAVE AS PACK puts them: the media folder's drumpacks/.
    std::int64_t mediaAwaySince = 0;        ///< Unix time the drive went (or the app started without it).
    bool startedWithoutMedia = false;       ///< ... and the last session is still on it.
    bool startSettled = false;              ///< ... and the start-up values are all in.
    bool stateChanged = false;              ///< Something was changed since the start or the last session read.
    bool mediaMissing = false;              ///< The media folder chosen is on a drive that is not mounted.
    int touchCount = 0;                     ///< Fingers down since start.
    std::chrono::steady_clock::time_point lastTouch;  ///< When the last one came down.
    float lastTouchX = 0.0f, lastTouchY = 0.0f;       ///< Where, 0..1.
    Parameters params;                      ///< All automatable parameters (UI + external sources write them).
    CellMidi cellMidi;                      ///< Raw MIDI ports and the device list for cells; outlives cellRack.
    CellRack cellRack;                      ///< A cell (a plugin process) for each insert slot whose effect is one.
    ExternalInserts externals;       ///< The slots that go out to an effect on the desk.
    bool cellsScanned = false;              ///< The cell catalog asked once (the first frame).
    std::uint64_t drumLayoutSeen = ~std::uint64_t{0};   ///< The lanes the drum voices' cells were last set from.
    std::vector<std::unique_ptr<ControlSource>> controls;  ///< External automation (MIDI, I2C-HUI, ...).
    std::uint64_t appliedChanges = ~std::uint64_t{0};   ///< Parameter::changes() when they were last looked through.
    std::vector<std::uint64_t> appliedGen;  ///< Last-applied generation per parameter.
    int modSourcesFrom = 0;
    std::string ctrlrDevices, ctrlrState;   ///< The CTRLR page's device folder and state file, found at start-up.                 ///< The parameters from here on are not yet mod sources (added at run time).
    SamplePacks packs;                      ///< Drum-machine SFZ catalog for sample tracks.
    std::string prefsDir;                   ///< Writable dir for per-track generated SFZ files.
    ModSources modSources;                  ///< Everything that can modulate a shader parameter.
    VideoControl video;                     ///< ODROID-C2 shader selection + modulation matrix.

    Engine engine;                ///< Audio/MIDI backend.
    ParamLocks paramLocks{params, packs, cellRack, engine};   ///< What the tracks' lock lanes hold, and how.
    Transport transport;          ///< Play state and tempo.
    Sequencer sequencer;          ///< Tracks and global position.
    SessionStore sessionStore;    ///< Session files and the writer thread.
    OdysseyLink odyssey;          ///< Link to the odyssey synth board, if it is attached.
    SynthPatches synthPatches;    ///< The odyssey patches the Core holds.
    /// @brief Where the 1601s' notes go: the board, an Evolver or a 303, by the output's target.
    struct SeqNotes : Schaltwerk::Sink {
        App& app;
        explicit SeqNotes(App& a) : app(a) {}
        void noteOn(int target, int note, int velocity) override;
        void noteOff(int target, int note) override;
        void noteOnAt(int target, int note, int velocity, std::uint64_t frame) override;
        void noteOffAt(int target, int note, std::uint64_t frame) override;
        /// @brief The Schaltwerk's other events (controllers, aftertouch, pitch bend, program
        ///        changes) to the engines that take MIDI: an Evolver, VACMOD, the drones.
        void shortAt(int target, int status, int data1, int data2, std::uint64_t frame) override;
        void hit(const Hit& h) override { app.playHit(h); }
    } seqNotes{*this};
    /// @brief The keyboards' arpeggiators and LATCH (KeyArp): their notes, on the audio clock.
    struct ArpNotes : KeyArp::Out {
        App& app;
        explicit ArpNotes(App& a) : app(a) {}
        void on(const KeyArp& arp, int note, int velocity, std::uint64_t frame) override;
        void off(const KeyArp& arp, int note, std::uint64_t frame) override;
    } arpNotes{*this};
    /// @brief Where the POLY and the CHIP page's sequencers play (PolySeq): the synth or the chip in their place, whichever it is.
    struct PolyNotes : PolySeq::Out {
        App& app;
        explicit PolyNotes(App& a) : app(a) {}
        void on(int index, int note, int velocity, std::uint64_t frame) override { if (app.clipLets("seq:" + PolySeq::owner(index), frame)) app.seqNotes.noteOnAt(PolySeq::target(index), note, velocity, frame); }
        void off(int index, int note, std::uint64_t frame) override { app.seqNotes.noteOffAt(PolySeq::target(index), note, frame); }
    } polyNotes{*this};
    View* lastShown = nullptr;   ///< the last frame's, told when another takes its place (View::left)
    void pumpArps();   ///< @brief Each KeyArp's notes up to a little ahead of the audio.
    /// @brief Apply a session; an old one's odyssey patches go to the CTRLR page's ODDY instances.
    void applySession(const std::string& body);
    void migrateMidiDevices();   ///< @brief The old per-synth MIDI ports, once, as CONFIG's devices.
    /// @brief CONFIG's devices changed: the hub's slots, the MIDI OUT lists, the CONTROL inputs.
    void refreshMidiDevices();
    void nameMidiDestinations();  ///< @brief The names in the MIDI OUT lists, as the devices and effects are now.
    unsigned fxLinesSeen = 0;     ///< CellRack::linesVersion they were made at.
    void listenControls();        ///< @brief Open the inputs marked CONTROL.
    void chooseClockIn();         ///< @brief CONFIG's CLOCK IN device: listened to, SYNC switched to MIDI with it.
    void pollClockIn();           ///< @brief SYNC: MIDI - the transport kept to the clock coming in.
    std::string clockInState() const;   ///< @brief The clock coming in, in a line for CONFIG.
    void pollMidiPorts();         ///< @brief MIDI devices plugged in and out: everyone with a port on one is told.
    MidiPortWatch midiPorts;
    void pushCoreMods();
    void pushDrones();           ///< @brief The "drone.N.*" parameters into the engine's drones.
    void pushSynth(int kind, int index);   ///< @brief The parameters of an ACID synth that comes and goes ("wasp.2.*") into the engine's.
    void pushProOneMemory(int index);
    void pushMc202();            ///< @brief The "mc202.1.*" parameters into the engine's MC-202.
    void pushPartials();         ///< @brief The "partials.1.*" parameters into the engine's PARTIALS.
    void followRack();           ///< @brief What the 99€ rack has now (e99::now): its strips, its MIDI; gone, all of it is as new.
    void rackMidiOut();          ///< @brief The notes its CV to MIDI converter makes, out to their MIDI OUT.
    std::array<int, 128 * 16> rackHeld{};   ///< How many of each are held there, by channel and note...
    int rackDest = 0;            ///< ... at this destination.
    void mc202Out();             ///< @brief CH-2's notes (as the MC-202 played them) out to its MIDI OUT.
    void pushTascam();           ///< @brief The US-16x08's parameters into the hardware.
    void pushOutputs();          ///< @brief MAIN, HEADPHONES and each strip's and bus's output into the engine.
    Tascam tascam;               ///< The US-16x08's hardware mixer (its DSP, routes and meters).
    unsigned tascamLinksSeen = ~0u;   ///< the input links the hardware was last set up for
    std::int64_t schedulingStart = 0; ///< the tick the scheduler (re)started on
    int clockSkipAge = 1000;          ///< frames since the clock's skipped ports were looked at
    BtPads pads;                      ///< the game controllers connected over Bluetooth
    Bluetooth bluetooth;              ///< pairing them, and headphones
    BtHeadphones headphones{[this](MasterTap* tap) { engine.setMasterTap(2, tap); }, [this](const std::string& a) { bluetooth.connect(a); }};
    std::string headphonesSaved;      ///< who they were and how loud, as the preferences have it
    void saveHeadphones();            ///< @brief The headphones chosen, kept for the next start.
    std::vector<BtPads::Device> padsNow;
    std::uint64_t padsVersion = 0;
    QwiicDevices qwiic;               ///< the thermal camera and the small display on I2C
    ThermalPartials thermalPartials;  ///< the camera's picture as PARTIALS' levels
    std::uint64_t thermalSeen = 0;    ///< the picture last read for them
    double thermalAt = 0.0;           ///< when
    DeviceStatus devices;             ///< the Evolver engine's and the XIAO synth's status, for the bar
    void proOneMemory();         ///< @brief A sequence the Pro-Ones recorded, into their parameters.
    std::array<unsigned, synths::each> proOneMemSeen{};   ///< each Pro-One's memory version last copied
    bool proOneSyncing = false;               ///< copying a recording into the parameters
    void updateDroneSources();   ///< @brief Each drone's source, made when what it names changes.
    struct DroneWanted {
        int pick = -1;
        const void* loop = nullptr;
        int frame = 0;
    };
    std::array<DroneWanted, Engine::droneCount> droneWanted;   ///< @brief The MOD page's "mod.*" parameters into the engine's LFOs, envelopes and routes.
    /// @brief Whether MIDI destination @p destination (MidiHub) is there now, for the ROUTING page.
    bool destinationHere(int destination);
    /// @name The pickers of values and signals: only of what the session has, by their paths (AppPaths.cpp)
    /// @{
    InUse inUse();
    bool placeInUse(const std::string& place, const InUse& self);
    bool offered(const InUse& use, const Parameter& p);       ///< @brief Of something in use, and more than bookkeeping.
    bool sourceInUse(const InUse& use, int source);
    bool controlHere(const std::string& key) const;           ///< @brief Whether that hardware control is connected.
    const parampath::Names& pathNames();
    parampath::Path sourcePath(const ModSource& source);
    parampath::Path routePath(const std::string& key);        ///< @brief A ModMatrix key's, in use or not.
    widgets::PathEntries routeSources();
    widgets::PathEntries routeTargets();
    widgets::PathEntries pictureSources();                    ///< @brief For the VJ page: the parameters too.
    widgets::PathEntries noteEvents();                        ///< @brief What a note of the roll can hold.
    void printPaths();                                        ///< @brief All of the lists, for TWONK_PATHS=1 (a look, a test).
    parampath::Names names;
    /// @}
    bool mixerStripShown(int track);       ///< @brief Whether a 303 / rack / CHIP track has a strip on the mixer now.
    std::uint64_t mixerStripsShown();      ///< @brief Which strips and tracks are there, as one number to compare.
    std::uint64_t lastStripsShown = 0;     ///< ... as it was last frame
    bool boardWasOpen = false;            ///< the odyssey board was there last frame
    SynthPlayer synthPlayer;      ///< The synth voices' piano rolls, and their playback.
    Session session;              ///< Live state <-> session text.
    SessionDialog sessionDialog;  ///< Open/save file browser.
    DrumTabs drumTabs;            ///< The DRUMS screen's kit tabs (kept in the session).
    X0xView x0xView;              ///< The x0x screen: sampler, drum synth and MIDI tracks on one grid.
    RollNotes rollNotes{engine, params, midiHub, packs, [this](std::uint64_t frame) { return engine.isRunning() ? secondsUntilHeard(static_cast<double>(frame)) : 0.0; }};   ///< Where they go.
    RollView rollView;            ///< The ROLL screen: the odyssey voices' piano rolls.
    std::string schaltwerkState;  ///< SCHALTWERK 1's memory's file (its 128 patterns, 16 songs), found at start-up.
    double schaltwerkSavedAt = 0.0;
    unsigned schaltwerkSaved = 0;   ///< its revision then
    Tb303View tb303View;          ///< The 303 screen: two Open303 voices, their patterns and knobs.
    AcidView acidView{tb303View, engine, params};   ///< The ACID screen: the 303s, the MC-202, the synths added.
    MidiThru midiThru{midiHub, prefs};             ///< MIDI inputs patched straight to a destination.
    /// @brief The other inputs: their notes play the instrument on screen.
    LivePlay livePlay{midiHub, [this](int unit, int status, int d1, int d2) { evolverLink.sendShort(unit, status, d1, d2); }};
    ComputerKeys computerKeys;   ///< the notes a computer\'s keyboard holds
    View::LiveTarget liveShown;   ///< what the controllers play: the last screen that had an instrument
    int liveListenAge = 1000;     ///< frames since the inputs were listed
    void liveFrame();             ///< @brief The route from the screen shown, the inputs, the queued notes.
    /// @brief Where a screen's target is reached from an input's thread.
    LivePlay::Route liveRoute(const View::LiveTarget& target) const;
    /// @brief A controller's note on the DRUMS page: the current tab's track with that note (a
    ///        kit's own, or a MIDI track's), else the tab's tracks from C1 (36) up.
    void liveDrums(int note, int velocity);
    /// @brief A note on a kit: the tracks of @p tracks whose note it is, else the one as far up as it is over 36. Frame 0: now.
    void playTracks(const std::vector<int>& tracks, int note, int velocity, std::uint64_t frame);
    RoutingView routingView{params, midiThru, [this](int t) { return t < Sequencer::poolSize ? sequencer.isActive(t) : mixerStripShown(t); },
                            [this](int t) {   // a linked input pair: "IN 7-8", as the mixer names it
                                if (!ChannelMixer::isInputTrack(t)) return ChannelMixer::trackName(t);
                                bool stereo = false;
                                engine.inputStrip(ChannelMixer::inputOf(t), stereo);
                                return ChannelMixer::inputStripName(ChannelMixer::inputOf(t), stereo);
                            }};   ///< The ROUTING screen.
    MxrControl mxrControl;        ///< The twonk mixer's settings, over its MIDI port.
    MxrView mxrView{mxrControl};  ///< The MXR screen: its controls.
    EvolverLink evolverLink;      ///< SysEx to and from the Evolvers (the Teensy's two, two external).
    EvolverView evolverView;      ///< The EVO screen: the Mono Evolver's panel.
    LooperView looperView;        ///< The LOOP screen: the realtime looper and its racks.
    Rack99View rack99View;        ///< The 99€ screen: the modular rack.
    PolyView polyView;            ///< The POLY screen: polyphonic synths that are cells, the JD-990.
    ChipView chipView;            ///< The CHIP screen: the emulated sound chips.
    CtrlrView ctrlrView;          ///< The CTRLR screen: editors for outboard gear, from the ctrlr6/ device files.
    CoreModView coreModView;      ///< The MOD screen: the core's LFOs and envelopes, routed to the effects.
    DroneView droneView;          ///< The DRONE screen: grains or wavetables from the loops.
    int evolverParamBase = -1;    ///< Index of "evo.1.0"; the 512 Evolver parameters follow it.
    int evolverStepBase = -1;     ///< Index of "evo.1.s0"; the 256 sequencer steps follow it.
    bool evoWasPaused = false;    ///< The transport was paused (not stopped) last frame: CONTINUE, not START.
    void registerEvolverParameters();   ///< @brief The four units' 128 program parameters each.
    void pollEvolvers();                ///< @brief What the Evolvers sent; a newly found one brought up to date.
    MixerView mixerView;          ///< Track strips and level meters.
    VideoCapture grabber;         ///< The analog video grabber (the C2's picture), for the VJ page.
    // PARTIALS' VJ loop (partialsVideo)
    std::array<float, Additive::videoPartials> partialsSent{};   ///< what the C2 was last sent
    double partialsOnSince = 0.0;       ///< when the picture last started giving back
    bool partialsLogged = false;        ///< whether the log has had this loop
    float partialsF0Sent = 0.0f;        ///< the fundamental it was last sent
    double partialsSentAt = -10.0;      ///< when everything was last sent (a keep-alive)
    bool partialsWantVideo = false;     ///< FEEDBACK is up: the grabber stays on
    bool partialsOutside = false;       ///< the outside levels are not all 1
    std::uint64_t partialsSeen = 0;     ///< the grabber's last frame read
    std::vector<float> partialsProbe;   ///< its readings
    VideoView videoView;          ///< Visualizer shader + modulation routing.
    ModView modView;              ///< The MOD screen.
    XyPad xyPad;                  ///< The small screen's X/Y pad, a modulation source.
    XyPadView xyPadView;          ///< Its page on the small screen.
    // the strip's own pages: a view keeps what is open and dragged on it, so it is one screen's
    MixerView stripMixer;         ///< The strip's MIXER.
    X0xView stripDrums;           ///< Its DRUMS.
    ModView stripRoutes;          ///< Its ROUTES.
    XyPadView stripPad;           ///< Its XY PAD.
    SettingsView settingsView;    ///< Audio, MIDI, folder and UI settings.
    /// @brief The NOTES tab: the roll, the 1601s, the Schaltwerk, the HIVE and the Dark Times, as tabs added on demand.
    NoteSources noteSources{engine, params, transport, rollView, seqNotes};
    NotesView notesView{noteSources};
    // --- the TON4BLE page (AppTon4ble.cpp) ---
    /// @brief What the clips play and turn.
    struct ClipPorts : Arrange::Ports {
        App& app;
        std::map<std::string, int> sent;   ///< a MIDI controller's last value, plus one
        explicit ClipPorts(App& a) : app(a) {}
        void on(const Ton4ble::Target& to, int note, int velocity, std::uint64_t frame) override;
        void off(const Ton4ble::Target& to, int note, std::uint64_t frame) override;
        void turn(const std::string& key, float value) override;
        std::optional<float> stands(const std::string& key) override;
        void putBack(const std::string& key, float value) override;
        void sourceStarts(const std::string& key) override;
        void start() override;
        /// @name The song's only
        /// @{
        void message(const Ton4ble::Target&, const std::vector<unsigned char>&, std::uint64_t) override {}
        void clips(int, int, int) override {}
        double seconds(const std::string&) override { return 0.0; }
        bool play(const Arrange::Sound&) override { return false; }
        void stop(std::uint64_t, std::uint64_t) override {}
        void ended() override {}
        /// @}
    } clipPorts{*this};
    Ton4ble ton4ble;
    Ton4bleView ton4bleView{ton4ble};
    void attachClips();
    void pumpClips();                         ///< @brief The clips' notes and curves, up to a little ahead of the audio.
    bool clipLets(const std::string& key, std::uint64_t frame) const;   ///< @brief Whether that sequencer is heard at that frame (Ton4ble::passes).
    std::vector<int> kitTracks(const std::string& name) const;   ///< @brief The tracks of a tab of the DRUMS page, "MAIN" too.
    std::vector<Ton4bleView::Source> clipSources();
    std::string copyToClip(const std::string& key) const;
    // --- the ARRANGE page (AppArrange.cpp) ---
    /// @brief What the song plays, turns and starts: the clips' ways, and its own.
    struct SongPorts final : ClipPorts {
        using ClipPorts::ClipPorts;
        void message(const Ton4ble::Target& to, const std::vector<unsigned char>& bytes, std::uint64_t frame) override;
        void clips(int what, int a, int b) override;
        double seconds(const std::string& file) override;
        bool play(const Arrange::Sound& s) override;
        void stop(std::uint64_t key, std::uint64_t frame) override;
        void ended() override;
    } songPorts{*this};
    Arrange arrange;
    ClipAudio clipAudio;                     ///< the song's sound files
    ArrangeView arrangeView{arrange};
    bool playAgain = false;                  ///< @ref locate stopped it: on from the cursor, a frame later
    std::map<std::string, float> runHeld;    ///< the ACID sequencers' RUN switches the song holds, as they stood
    void attachArrange();
    void pumpArrange();                      ///< @brief The song, up to a little ahead of the audio; after the clips.
    void holdSources(const TransportLine::Snapshot& line, std::int64_t now);   ///< @brief Sequencers that play by themselves: heard or not.
    const std::vector<std::string>& runSwitches();   ///< @brief The ACID synths' sequencers' RUN parameters.
    bool heardAt(const std::string& key, double tick) const;   ///< @brief Whether neither a clip nor the song holds that sequencer back then.
    bool sourcesHeld() const;                ///< whether anything is held back at all
    void locate(double tick);                ///< @brief The song from there, at once if it plays.
    int drumNote(int track);                 ///< @brief The note that plays a drum track, -1 none of its own.
    bool patternNotes(const std::string& key, Arrange::Clip& out, Ton4ble::Target& to);   ///< @brief What a sequencer holds, as notes.
    void systemMessage(int target, const std::vector<unsigned char>& bytes, double delay);   ///< @brief A SysEx to a Seq1601::Target.
    TascamView tascamView{mixerView};   ///< The Tascam's own mixer, a page of MIX.
    /// @brief The MIX tab: the core's mixer, the twonk mixer, the Tascam's and the routing.
    TabGroupView mixGroup{"MIX", "mix", {{IM_COL32(52, 110, 190, 255), IM_COL32(110, 170, 225, 255)}, 2}, {&mixerView, &mxrView, &tascamView, &routingView}};
    TransportBar transportBar;    ///< Top transport bar.
    PositionBar positionBar;      ///< Position row under the transport.
    MenuBar menuBar;              ///< Bottom view-switcher.
    std::unique_ptr<Network> network;   ///< The loop recorder, the loop server, live streaming (CONFIG > NETWORK).
};
