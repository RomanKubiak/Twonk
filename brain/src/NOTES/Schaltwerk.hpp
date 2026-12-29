#pragma once

#include "CORE/Few.hpp"
#include "Seq1601.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

/// @file Schaltwerk.hpp
/// @brief A MIDI trigger sequencer after the Doepfer Schaltwerk (sw_man.pdf).

/// @brief Eight tracks of sixteen steps, 128 patterns, 16 songs, the 16 menus and the effects.
///
/// As the Schaltwerk's manual has it:
///
/// - A **step** is an event (a note, a controller, poly or mono aftertouch, a pitch bend), sent
///   or not as its button says. Each step has a note offset added to the track's note and a
///   velocity multiplied with the track's.
/// - A **track** shares the rest among its sixteen steps: the event type, where it plays (the
///   hardware's MIDI channel: here the engine, from the same list as the 1601's outputs), the
///   note and velocity, a Program Change, the step time, gate time and delay in MIDI clocks
///   (6 = a 16th), the start and end steps, the run mode (forward, backward, alternate,
///   pendulum, each 0 - 5 octaves up in turn) and the effects. ON mutes it; SELECT marks it for
///   editing (one at a time, or several at once in EditMode multi).
/// - A **pattern** is all eight tracks and the tempo. 128 of them (four banks of 32), an edit
///   buffer they are played and edited in, and a clipboard. A pattern called while running
///   waits for the master track (track 8) to come round; 1-2 and 1-2-3-4 link a pattern with
///   its neighbours, played in turn as one longer pattern.
/// - A **song** is up to 128 steps, each a pattern played 1 - 127 times with its own mutes, or
///   an end, or a jump; 16 of them (two banks of eight).
/// - The **effects**, fed by the notes sent to the SCHALTWERK MIDI destination (IN1, IN2 and
///   IN12 all mean that one input here): the arpeggiator, record step, overdub, transpose (the
///   master track's transposing every track with transpose on), the gater, the chord trigger.
///
/// The front panel's behaviour is here too - the menu buttons stepping through their groups,
/// the encoder, the tool functions waiting on OK, the 2 x 16 display's text - so the screen
/// only draws it and passes on the presses. It runs off the transport's 24 PPQN ticks, each
/// step heard at its own audio frame.
class Schaltwerk {
public:
    static constexpr int trackCount = 8, stepCount = 16;
    static constexpr int patternCount = 128, bankCount = 4, perBank = 32;
    static constexpr int songCount = 16, songSteps = 128;
    static constexpr int masterTrack = 7;   ///< track 8: the patterns change when it comes round

    enum Event : std::uint8_t { noteEvent, polyAftertouch, controller, monoAftertouch, pitchBend, eventCount };
    enum Run : std::uint8_t { forward, backward, alternate, pendulum, runCount };
    enum Input : std::uint8_t { inputOff, input1, input2, input12, inputCount };
    enum EditMode : std::uint8_t { editSingle, editMulti };
    enum MuteMode : std::uint8_t { muteMulti, muteSingle, muteSingleInverse };

    /// @brief One track: what its sixteen steps share, and the steps.
    struct Track {
        std::uint8_t event = noteEvent;
        int target = Seq1601::off;          ///< where it plays (an engine), or off
        int inChannel = 1;                  ///< the channel its effects listen to (1 - 16)
        int program = 0;                    ///< Program Change with the pattern: 0 off, 1 - 128
        int note = 36;                      ///< the note (the controller number, ...)
        int velocity = 127;                 ///< the velocity (the controller value, ...)
        std::array<std::int8_t, stepCount> stepNote{};   ///< added to the note, -64 .. +63
        std::array<std::uint8_t, stepCount> stepVelocity; ///< multiplied with the velocity, 0 - 127
        int stepTime = 6, gateTime = 3, delay = 0;   ///< MIDI clocks
        int start = 1, end = 16;            ///< the steps it runs between, 1 - 16
        std::uint8_t run = forward;
        int octaves = 0;                    ///< 0 - 5: each pass that many octaves further up, in turn
        std::uint8_t arpeggiator = inputOff, recordStep = inputOff, overdub = inputOff, transpose = inputOff, chordTrigger = inputOff;
        bool gater = false;
        bool on = true;
        std::array<bool, stepCount> step{};
        Track() { stepVelocity.fill(127); }
    };
    struct Pattern {
        std::array<Track, trackCount> track;
        int tempo = 120;
    };
    struct SongStep {
        int pattern = 0;          ///< 0 - 127
        int repeat = 1;           ///< 1 - 127; 0: the end; 128: a jump
        int jump = 0;             ///< for a jump: the song step it goes to (0 - 127)
        std::uint8_t mutes = 0xff;   ///< bit t: track t on
    };
    struct Song { Few<SongStep, songSteps> steps; };

    /// @brief The 16 menu buttons, numbered as the manual numbers them (1 upper left .. 16).
    enum Menu : int {
        noMenu = 0, decMenu = 1, incMenu = 2, chnEvent = 3, noteMenu = 4, velocityMenu = 5, timingMenu = 6,
        runModeMenu = 7, effectsMenu = 8, editModeMenu = 9, unusedMenu = 10, trackTools = 11, patternTools = 12,
        songTools = 13, songSequence = 14, remoteMenu = 15, syncMenu = 16, tempoMenu = 17   ///< 17: TEMPO's display
    };
    static const char* menuLabel(int menu);   ///< its name on the panel ("Chn Event", "Patt. Tools"...)

    /// @brief What the display shows of a menu, set out clearly: each parameter of the group
    ///        with its value, the one being edited marked, and for the step menus every step's.
    struct Detail {
        std::string title;                     ///< "CHANNEL / EVENT", "NOTE"...
        struct Item { std::string label, value; bool current = false; bool action = false; };
        std::vector<Item> items;
        bool steps = false;                    ///< the step values below are meant
        std::array<int, stepCount> stepValue{};
        int stepMin = 0, stepMax = 127, editStep = -1, track = -1, playing = -1;
        std::array<bool, stepCount> stepOn{};
        std::string hint;                      ///< what to press: "select two tracks, then OK"...
    };

    /// @brief Where the notes and other events go. Notes as the 1601's sink takes them; the
    ///        other events (status without its channel) go to @ref shortAt.
    using Sink = Seq1601::NoteSink;

    Schaltwerk();

    // --- the front panel ------------------------------------------------------------------------
    void pressStep(int track, int step);
    void pressOn(int track);
    void pressSelect(int track);
    void pressPattern(int button);          ///< 0 - 31, in the bank chosen
    void pressBank(int bank);               ///< A - D
    void pressLink(int which);              ///< 0: 1-2, 1: 1-2-3-4
    void pressSongBank(int bank);           ///< A, B
    void pressSong(int button);             ///< 0 - 7
    void pressStart();
    void pressStop();
    void pressContinue();
    void pressTempo();
    void pressClipboard();
    void pressOk();
    void pressMenu(int menu);               ///< 1 - 16
    void turn(int delta);                   ///< the DATA encoder
    /// @brief Choose the parameter of the current menu's group directly (the clear display's
    ///        items, tapped), instead of pressing its button round to it.
    void chooseItem(int index);

    // --- the display, the LEDs ----------------------------------------------------------------
    std::string lcdLine(int line) const;    ///< the 2 x 16 display's two lines
    Detail detail() const;
    int menu() const { return currentMenu; }
    bool trackSelected(int t) const { return (selected >> t) & 1; }
    bool trackOn(int t) const { return edit.track[static_cast<std::size_t>(t)].on; }
    bool stepOn(int t, int s) const { return edit.track[static_cast<std::size_t>(t)].step[static_cast<std::size_t>(s)]; }
    int playingStep(int t) const { return shownStep[static_cast<std::size_t>(t)]; }   ///< -1 when stopped
    int songStepPlaying() const { return songPos; }   ///< the song step playing, from 1 (0: none yet)
    int songLength() const { return static_cast<int>(songEdit.steps.size()); }
    int repeatsToGo() const { return repeatsLeft; }
    /// @brief Track @p t of the pattern shown plays engine @p target from now on (the ROUTING page).
    void setTarget(int t, int target)
    {
        edit.track[static_cast<std::size_t>(t)].target = target;
        touch();
    }
    const Pattern& editView() const { return edit; }   ///< the edit buffer, read-only (for the screen)
    bool stepEditing(int t, int s) const;   ///< the step being edited (its LED blinks fast)
    bool recordPosition(int t, int s) const;   ///< record step's next place (its LED blinks slowly)
    int currentPattern() const { return patternNumber; }   ///< 0 - 127
    int pendingPattern() const { return nextPattern; }     ///< -1: none waiting
    int currentBank() const { return bank; }
    bool linkLit(int which) const;          ///< the current pattern is in a 1-2 / 1-2-3-4 link
    bool songMode() const { return songOn; }
    int currentSong() const { return songNumber; }
    int songBankShown() const { return songBank; }
    bool running() const { return armed; }
    bool stopArmed() const { return stopOnce; }   ///< STOP pressed once: its LED blinks
    bool masterTempo() const { return masterTempoOn; }
    bool clipboardFull() const { return clipFull; }
    bool okWaiting() const;                 ///< a tool waits for OK (its LED blinks)
    int tempo() const { return edit.tempo; }

    // --- the transport -------------------------------------------------------------------------
    /// @brief Every frame: start with the transport (if START left it armed), stop with it.
    void run(bool transportRunning, Sink& sink);
    /// @brief One transport tick (24 PPQN), its events heard at @p frame (0: now).
    void tickAt(std::int64_t tick, std::uint64_t frame, Sink& sink);
    /// @brief Without the audio clock: catch up to transport tick @p tick.
    void update(std::int64_t tick, bool transportRunning, Sink& sink);
    /// @brief What the LEDs show: the steps heard by frame @p frame.
    void showUpTo(std::uint64_t frame);
    void allNotesOff(Sink& sink);

    /// @brief A MIDI message on the SCHALTWERK destination (the effects' input).
    void midiIn(int status, int data1, int data2);

    // --- from the keyboard, for playWindow (KeyTrigger.hpp) ---------------------------------
    int lanes() const { return trackCount; }
    void transport(bool running, std::int64_t now, Sink& sink) { (void)now; run(running, sink); }
    void playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, Sink& sink);
    void playFree(std::int64_t, std::int64_t, double, std::uint32_t, bool, Sink&) {}
    bool startLanes(std::uint32_t which, std::uint32_t others, std::int64_t from);
    void stopLanes(std::uint32_t which, std::uint32_t others);
    void onTheGrid() {}
    void keyStart()   ///< @brief A key is a START too.
    {
        if (!armed) pressStart();
    }
    std::int64_t cycleTicks(int track) const;

    /// @brief A recorded note on step @p s of track @p t (the step's offset from the track's note), or a rest.
    void recordStep(int t, int s, int note, int velocity);
    void recordRest(int t, int s);

    /// @brief The transport's tempo (the core's, every frame).
    void tellTempo(double bpm) { transportBpm = bpm; }
    /// @brief The tempo it wants the transport at, 0 for none; then none.
    int takeTempo() { const int t = tempoAsked; tempoAsked = 0; return t; }
    /// @brief Where what changes as it plays begins: the memory before it does not.
    std::size_t hotOffset() const { return static_cast<std::size_t>(reinterpret_cast<const char*>(&edit) - reinterpret_cast<const char*>(this)); }
    unsigned revision() const { return revisions; }   ///< bumped by every change to what @ref save writes

    // --- memory: the non-volatile part, as JSON ----------------------------------------------
    std::string save() const;
    bool load(const std::string& json);
    bool dirty() const { return changed; }
    void clean() { changed = false; }

    // --- for tests and the App -----------------------------------------------------------------
    Pattern& editPattern() { return edit; }
    const Pattern& stored(int n) const { return memory[static_cast<std::size_t>(n)]; }
    Song& song(int n) { return songs[static_cast<std::size_t>(n)]; }
    Song& songBuffer() { return songEdit; }
    static std::string noteName(int note);  ///< "C3"
    static std::string clocks(int clocks);  ///< "1/16"

private:
    struct Play {                            // a track's place while it runs
        int index = 0;                       // into its order (steps x passes)
        int wait = 0;                        // clocks before its next step
        int gateLeft = -1;                   // clocks before its note-off
        int soundingNote = -1, soundingTarget = Seq1601::off;
        std::uint8_t soundingEvent = noteEvent;
        Few<int, 64> chord;              // the chord trigger's notes sounding
        bool started = false;
        int stepNow = -1;                    // the step it is on
    };
    std::vector<std::pair<int, int>> order(const Track& t) const;   // (step, octave) in play order
    void startTracks();
    void stepTrack(int t, std::uint64_t frame, Sink& sink);
    void releaseTrack(int t, std::uint64_t frame, Sink& sink);
    void patternEnd(std::uint64_t frame, Sink& sink);
    void recall(int number, std::uint64_t frame, Sink* sink);   // into the edit buffer
    void sendPrograms(std::uint64_t frame, Sink& sink);
    int linkNext(int number) const;          // the next pattern in its link (itself when none)
    int linkFirst(int number) const;
    void songAdvance(std::uint64_t frame, Sink* sink, bool fromStart);
    void applySongStep();
    int firstSelected() const;
    int itemCount(int menu) const;
    // the edited parameter of the current menu: read and change it on every selected track
    int value(const Track& t, int menu, int item) const;
    void setValue(Track& t, int menu, int item, int v);
    std::pair<int, int> range(int menu, int item) const;
    std::string valueText(const Track& t, int menu, int item) const;
    std::string itemLabel(int menu, int item) const;
    void touch() { changed = true; ++revisions; }
    double bpmNow() const { return transportBpm > 0.0 ? transportBpm : edit.tempo; }

    // the memory: only the panel changes it (see hotOffset)
    std::array<Pattern, patternCount> memory{};
    std::array<Song, songCount> songs{};
    // ... and what playing does
    Pattern edit, clipboard;
    bool clipFull = false;
    Song songEdit;
    std::array<bool, patternCount / 2> link12{};     // pairs (1,2), (3,4) ...
    std::array<bool, patternCount / 4> link1234{};   // quads (1-4), (5-8) ...
    int patternNumber = 0, nextPattern = -1, bank = 0;
    int songNumber = -1, songBank = 0, songPos = 0, repeatsLeft = 0, nextSong = -1;
    bool songOn = false;
    // the panel
    int currentMenu = noMenu, item = 0, editStep = 0;
    std::uint8_t selected = 0;
    std::uint8_t editMode = editSingle, muteMode = muteMulti;
    std::array<int, 2> toolArg{{0, 1}};      // a tool's two operands (tracks, patterns, songs)
    int toolPick = 0;                        // which operand the next press sets
    int songStepEdit = 0;                    // the song step the Song Sequ. menu is at
    bool masterTempoOn = true;               // the transport's tempo, not each pattern's
    bool stopOnce = false;
    Word report;                      // a tool's "done" on the display's second line
    // remote and sync
    int patternChannel = 0, songChannel = 0, arpHoldCc = 64, chordHoldCc = 66;
    std::array<int, patternCount> patternProgram{};
    std::array<int, songCount> songProgram{};
    bool startEqualsContinue = false;
    // running
    bool armed = false, wasRunning = false, fresh = true;
    std::int64_t lastTick = -1;
    std::array<Play, trackCount> play{};
    std::array<int, trackCount> shownStep{};
    std::array<Two<std::uint64_t, std::array<int, trackCount>>, 32> shownQueue{};
    int shownCount = 0;
    std::array<int, trackCount> recordPos{};
    // the effects
    Few<Two<int, int>, 64> heldNotes;   // (channel, note) held at the input, in order
    std::array<int, 16> transposeBy{};             // per input channel: the last note's transpose
    bool arpHold = false, chordHold = false;
    Few<std::array<int, 3>, 64> chordCache;    // (channel, note, velocity)
    bool changed = false;
    unsigned revisions = 0;
    double transportBpm = 0.0;
    int tempoAsked = 0;
};
