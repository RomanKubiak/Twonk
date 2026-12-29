#pragma once

#include "CORE/Few.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"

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
    static constexpr int trackCount = 8, stepCount = 16;   ///< tracks in a pattern, steps in a track
    static constexpr int patternCount = 128, bankCount = 4, perBank = 32;   ///< patterns, in banks of @c perBank
    static constexpr int songCount = 16, songSteps = 128;   ///< songs, and the most steps in one
    static constexpr int masterTrack = 7;   ///< track 8: the patterns change when it comes round

    /// @brief What a track's steps send.
    enum Event : std::uint8_t { noteEvent, polyAftertouch, controller, monoAftertouch, pitchBend, eventCount };
    /// @brief The way through the steps. Alternate plays both ends twice, pendulum once.
    enum Run : std::uint8_t { forward, backward, alternate, pendulum, runCount };
    /// @brief Whether an effect listens. The inputs are all one here, so anything but off is on.
    enum Input : std::uint8_t { inputOff, input1, input2, input12, inputCount };
    /// @brief SELECT marks one track, or several.
    enum EditMode : std::uint8_t { editSingle, editMulti };
    /// @brief ON turns its own track on or off, leaves only that track on, or leaves all but that one on.
    enum MuteMode : std::uint8_t { muteMulti, muteSingle, muteSingleInverse };

    /// @brief One track: what its sixteen steps share, and the steps.
    struct Track {
        std::uint8_t event = noteEvent;     ///< an @ref Event
        int target = Seq1601::off;          ///< where it plays (an engine), or off
        int inChannel = 1;                  ///< the channel its effects listen to (1 - 16)
        int program = 0;                    ///< Program Change with the pattern: 0 off, 1 - 128
        int note = 36;                      ///< the note (the controller number, ...)
        int velocity = 127;                 ///< the velocity (the controller value, ...)
        std::array<std::int8_t, stepCount> stepNote{};   ///< added to the note, -64 .. +63
        std::array<std::uint8_t, stepCount> stepVelocity; ///< multiplied with the velocity, 0 - 127
        int stepTime = 6, gateTime = 3, delay = 0;   ///< MIDI clocks; the delay is before the first step
        int start = 1, end = 16;            ///< the steps it runs between, 1 - 16
        std::uint8_t run = forward;         ///< a @ref Run
        int octaves = 0;                    ///< 0 - 5: each pass that many octaves further up, in turn
        /// @brief The effects, each an @ref Input.
        std::uint8_t arpeggiator = inputOff, recordStep = inputOff, overdub = inputOff, transpose = inputOff, chordTrigger = inputOff;
        bool gater = false;   ///< events other than notes go back to nothing after the gate time
        bool on = true;                     ///< ON: not muted
        std::array<bool, stepCount> step{};   ///< the step buttons: whether it sends
        Track() { stepVelocity.fill(127); }
    };
    /// @brief Eight tracks and their tempo.
    struct Pattern {
        std::array<Track, trackCount> track;   ///< from track 1
        int tempo = 120;   ///< BPM, 50 - 240; used while MASTER TEMPO is off
    };
    /// @brief A step of a song: a pattern played some times, a jump, or the end.
    struct SongStep {
        int pattern = 0;          ///< 0 - 127
        int repeat = 1;           ///< 1 - 127; 0: the end; 128: a jump
        int jump = 0;             ///< for a jump: the song step it goes to (0 - 127)
        std::uint8_t mutes = 0xff;   ///< bit t: track t on
    };
    /// @brief A song. It also ends where its steps do.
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
        /// @brief A parameter and its value; @c current: the one DATA turns; @c action: OK carries it out.
        struct Item { std::string label, value; bool current = false; bool action = false; };
        std::vector<Item> items;               ///< the group's, in the order of @ref chooseItem
        bool steps = false;                    ///< the step values below are meant
        std::array<int, stepCount> stepValue{};   ///< note offsets or velocities, @c stepMin to @c stepMax
        /// @brief The range of the bars; the step being edited, the track they are of, the step it plays: from 0, -1 none.
        int stepMin = 0, stepMax = 127, editStep = -1, track = -1, playing = -1;
        std::array<bool, stepCount> stepOn{};  ///< which of them are sent
        std::string hint;                      ///< what to press: "select two tracks, then OK"...
    };

    /// @brief Where the notes and other events go. Notes as the 1601's sink takes them; the
    ///        other events (status without its channel) go to Seq1601::NoteSink::shortAt.
    using Sink = Seq1601::NoteSink;

    Schaltwerk();

    // --- the front panel ------------------------------------------------------------------------
    void pressStep(int track, int step);   ///< from 0: turns the step on or off; in a menu for the steps, picks it
    void pressOn(int track);   ///< as the @ref MuteMode has it
    void pressSelect(int track);            ///< marks the track; in Track Tools, picks it for the tool
    void pressPattern(int button);          ///< 0 - 31, in the bank chosen
    void pressBank(int bank);               ///< A - D
    void pressLink(int which);              ///< 0: 1-2, 1: 1-2-3-4
    void pressSongBank(int bank);           ///< A, B
    void pressSong(int button);             ///< 0 - 7
    void pressStart();                      ///< armed: it plays from the top as the transport runs, a song from its first step
    void pressStop();   ///< no longer armed; again, the effects' held notes and holds are cleared
    void pressContinue();   ///< armed: it goes on from where it is
    void pressTempo();   ///< the tempo menu; again, MASTER TEMPO on or off
    void pressClipboard();   ///< the edit buffer into the clipboard, or a full clipboard back and emptied
    void pressOk();                         ///< carry out the tool chosen
    void pressMenu(int menu);               ///< 1 - 16
    void turn(int delta);                   ///< the DATA encoder
    /// @brief Choose the parameter of the current menu's group directly (the clear display's
    ///        items, tapped), instead of pressing its button round to it.
    void chooseItem(int index);

    // --- the display, the LEDs ----------------------------------------------------------------
    std::string lcdLine(int line) const;    ///< the 2 x 16 display's two lines
    Detail detail() const;                  ///< the current menu's, made anew: strings, for the screen only
    int menu() const { return currentMenu; }   ///< a @ref Menu
    bool trackSelected(int t) const { return (selected >> t) & 1; }   ///< SELECT's LED: menus edit it; @p t from 0, as below
    bool trackOn(int t) const { return edit.track[static_cast<std::size_t>(t)].on; }   ///< ON's LED: not muted
    bool stepOn(int t, int s) const { return edit.track[static_cast<std::size_t>(t)].step[static_cast<std::size_t>(s)]; }   ///< the step button is on
    int playingStep(int t) const { return shownStep[static_cast<std::size_t>(t)]; }   ///< -1 when stopped
    int songStepPlaying() const { return songPos; }   ///< the song step playing, from 1 (0: none yet)
    int songLength() const { return static_cast<int>(songEdit.steps.size()); }   ///< steps in the song, its end and jumps among them
    int repeatsToGo() const { return repeatsLeft; }   ///< how often the song step's pattern is still played, this time included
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
    int currentBank() const { return bank; }               ///< the pattern buttons', 0 - 3
    bool linkLit(int which) const;          ///< the current pattern is in a 1-2 / 1-2-3-4 link
    bool songMode() const { return songOn; }   ///< a song calls the patterns
    int currentSong() const { return songNumber; }   ///< 0 - 15, -1: none chosen yet
    int songBankShown() const { return songBank; }   ///< 0: A, 1: B
    bool running() const { return armed; }        ///< started: it plays whenever the transport runs
    bool stopArmed() const { return stopOnce; }   ///< STOP pressed once: its LED blinks
    bool masterTempo() const { return masterTempoOn; }   ///< patterns keep the transport's tempo; else each brings its own
    bool clipboardFull() const { return clipFull; }   ///< the next press of CLIPBOARD puts it back
    bool okWaiting() const;                 ///< a tool waits for OK (its LED blinks)
    int tempo() const { return edit.tempo; }   ///< the edit buffer's, BPM

    // --- the transport -------------------------------------------------------------------------
    /// @brief Every frame: start with the transport (if START left it armed), stop with it.
    void run(bool transportRunning, Sink& sink);
    /// @brief One transport tick (24 PPQN), its events heard at @p frame (0: now).
    void tickAt(std::int64_t tick, std::uint64_t frame, Sink& sink);
    /// @brief Without the audio clock: catch up to transport tick @p tick.
    void update(std::int64_t tick, bool transportRunning, Sink& sink);
    /// @brief What the LEDs show: the steps heard by frame @p frame.
    void showUpTo(std::uint64_t frame);
    void allNotesOff(Sink& sink);   ///< what every track holds let go of, now

    /// @brief A MIDI message on the SCHALTWERK destination (the effects' input).
    void midiIn(int status, int data1, int data2);

    // --- from the keyboard, for playWindow (KeyTrigger.hpp) ---------------------------------
    int lanes() const { return trackCount; }   ///< its tracks
    /// @brief @ref run, as playWindow calls it.
    void transport(bool running, std::int64_t now, Sink& sink) { (void)now; run(running, sink); }
    /// @brief Transport tick @p tick, heard at @p frame, for the tracks in @p lanes: gates end, then steps start. The
    ///        master track coming round brings the next pattern; without it in @p lanes, a waiting one comes at the bar.
    void playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, Sink& sink);
    void playFree(std::int64_t, std::int64_t, double, std::uint32_t, bool, Sink&) {}   ///< nothing: it has no clock of its own
    /// @brief The tracks in @p which from their first step, after their delay. @return true: each is on its own.
    bool startLanes(std::uint32_t which, std::uint32_t others, std::int64_t from);
    /// @brief The tracks in @p which stand at their first step. Their notes are let go of by the caller.
    void stopLanes(std::uint32_t which, std::uint32_t others);
    void onTheGrid() {}   ///< nothing: its tracks run on from where they are
    /// @brief A key is a START too, when it is not running.
    void keyStart()
    {
        if (!armed) pressStart();
    }
    std::int64_t cycleTicks(int track) const;   ///< once through its steps and octaves, with its delay

    /// @brief A recorded note on step @p s of track @p t (the step's offset from the track's note),
    ///        the step on.
    void recordStep(int t, int s, int note, int velocity);
    void recordRest(int t, int s);   ///< the step off; its values stay

    /// @brief The transport's tempo (the core's, every frame).
    void tellTempo(double bpm) { transportBpm = bpm; }
    /// @brief The tempo it wants the transport at, 0 for none; then none.
    int takeTempo() { const int t = tempoAsked; tempoAsked = 0; return t; }
    /// @brief Where what changes as it plays begins: the memory before it does not.
    std::size_t hotOffset() const { return static_cast<std::size_t>(reinterpret_cast<const char*>(&edit) - reinterpret_cast<const char*>(this)); }
    unsigned revision() const { return revisions; }   ///< bumped by every edit, every pattern called and by @ref load: what @ref save gives is new

    // --- memory: the non-volatile part, as JSON ----------------------------------------------
    std::string save() const;   ///< patterns that are not blank, songs, links, remote, the edit buffer
    bool load(const std::string& json);   ///< @return false, and nothing changed, when it is not such a memory
    bool dirty() const { return changed; }   ///< edited since the last @ref load or @ref clean
    void clean() { changed = false; }   ///< what is there has been saved

    // --- for tests and the App -----------------------------------------------------------------
    Pattern& editPattern() { return edit; }   ///< the edit buffer; a change through it is not marked
    const Pattern& stored(int n) const { return memory[static_cast<std::size_t>(n)]; }   ///< pattern @p n of the memory, 0 - 127
    Song& song(int n) { return songs[static_cast<std::size_t>(n)]; }   ///< song @p n of the memory, 0 - 15
    Song& songBuffer() { return songEdit; }   ///< the song being played and edited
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
