#pragma once

#include "99E/Rack99.hpp"
#include "CELLS/FxLines.hpp"
#include "CORE/Few.hpp"
#include "ROLL/SynthPattern.hpp"
#include "CELLS/Synths.hpp"

#include <array>
#include <utility>
#include <cstdint>
#include <string>
#include <vector>

/// @file Seq1601.hpp
/// @brief An analogue step sequencer in the shape of the ARP 1601.

/// @brief Two rows of eight stages, three gate buses, and outputs that go anywhere.
///
/// The 1601 was not a note sequencer: it is two rows of control voltages and three gate
/// buses, and what they are patched to is up to you. Here that patching is in two places:
///
/// - Each output (A and B) is a **modulation source** - as are the three gate buses - so it
///   can drive any parameter of any engine from the MOD matrix, like an LFO.
/// - Each output can also **play notes** on an engine of its own choosing: an Odyssey voice,
///   an Evolver, or a 303. Its voltage is quantised to semitones and the note is gated by
///   the output's own gate bus, as a quantizer feeding a synth's CV and gate.
///
/// It runs on the Core, off the same transport tick as everything else.
class Seq1601 {
public:
    static constexpr int rowStages = 8;   ///< Stages in a row.
    static constexpr int stages = 8;      ///< Stages in a row (kept as the row's own count).
    static constexpr int rows = 2;        ///< Rows of control voltage: A and B.
    static constexpr int allStages = rowStages * rows;  ///< Sliders in all: the 1601's sixteen.
    static constexpr int gateBuses = 3;   ///< Gate buses: 1, 2 and 3.

    /// @brief The engines an output can play notes on, in list order (stored in sessions).
    enum Target : int {
        off = 0,
        oddy1, oddy2, oddy3,          ///< the Odyssey board's voices
        evoA, evoB, evoC, evoD,       ///< the Evolver units (the Teensy's two, two external)
        tb1, tb2, tb3, tb4,           ///< the 303s
        chip1, chip2, chip3, chip4, chip5, chip6, chip7, chip8,   ///< the CHIP slots
        vacmod1, vacmod2, vacmod3, vacmod4,                       ///< the VACMOD inserts on MIDI 1-4: their APC
        drone1, drone2,                                           ///< the drone synths
        proOne1, proOne2,                                         ///< the ACID page's first Pro-One (the second number: old sessions')
        mc202,                                                    ///< and its MC-202
        partials,                                                 ///< the DRONE page's PARTIALS
        wasp,                                                     ///< the ACID page's Wasp
        pif, laika,                                               ///< its PIF and its Laika
        poly,                                                     ///< the POLY page's synth
        slicer,                                                   ///< the LOOP page's SLICER
        fx1,                                                      ///< the insert effects that take MIDI, a line each (FxLines.hpp)
        moreSynths = fx1 + fxlines::count,                        ///< the ACID and POLY pages' synths past the first of each kind (Synths.hpp)
        rack1 = moreSynths + synths::more,                        ///< the 99€ page's modular rack, on its MIDI channel 1 (to 4)
        lama1 = rack1 + e99::channels,                            ///< the ACID page's Acid Lamas
        vcs31 = lama1 + synths::each,                             ///< and its VCS3s
        mangler1 = vcs31 + synths::each,                          ///< and its MANGLERs
        avr1 = mangler1 + synths::each,                           ///< and its AVRs
        targetCount = avr1 + synths::each
    };
    /// @brief The target of a synth that comes and goes: @p kind a synths::Kind, @p index from 0.
    static constexpr int synthTarget(int kind, int index)
    {
        if (kind == synths::lama) return lama1 + index;
        if (kind == synths::vcs3) return vcs31 + index;
        if (kind == synths::mangler) return mangler1 + index;
        if (kind == synths::avr) return avr1 + index;
        constexpr int first[synths::kinds] = {proOne1, wasp, pif, laika, lama1, vcs31, mangler1, avr1, poly};
        return index > 0 ? moreSynths + synths::moreOf(kind, index) : first[kind];
    }
    /// @brief The other way round: which synth @p target is, kind -1 when it is none that comes and goes.
    static constexpr synths::Id synthOf(int target)
    {
        for (int k = 0; k < synths::kinds; ++k)
            for (int i = 0; i < synths::each; ++i)
                if (synthTarget(k, i) == target) return {k, i};
        return {};
    }
    /// @brief Whether a list is to offer @p target: not a line without an effect, a synth that is not there, nor what is kept for old
    ///        sessions only (the second Pro-One, VACMOD 1-4).
    static bool targetOffered(int target);
    static std::string targetName(int target);   ///< @brief "OFF", "ODDY V1", "EVO A", "303-1"...

    /// @brief Receives the notes an output plays, whichever engine it is.
    struct NoteSink {
        virtual ~NoteSink() = default;
        /// @brief @p note (MIDI) on engine @p target (a Seq1601::Target), now.
        virtual void noteOn(int target, int note, int velocity) = 0;
        /// @brief The same note let go of, now.
        virtual void noteOff(int target, int note) = 0;
        /// @brief The same, to be heard at frame @p frame of the audio clock (0: now). A sink
        ///        that cannot time them plays them now.
        virtual void noteOnAt(int target, int note, int velocity, std::uint64_t frame) { (void)frame; noteOn(target, note, velocity); }
        /// @brief The same for letting go.
        virtual void noteOffAt(int target, int note, std::uint64_t frame) { (void)frame; noteOff(target, note); }
        /// @brief The other channel messages (status without its channel).
        virtual void shortAt(int target, int status, int data1, int data2, std::uint64_t frame) { (void)target; (void)status; (void)data1; (void)data2; (void)frame; }
        /// @brief Which of the sequencer's lanes (a row, a track) the calls after it are for.
        virtual void lane(int lane) { (void)lane; }
        /// @brief A HIVE's hit: on a drum track or, @c gate of the step long, a synth.
        struct Hit {
            int lane = 0, target = 0;     ///< the octagon from 0; @c target as HiveView::targetKind has it
            int note = 60, velocity = 100;   ///< MIDI
            float gate = 0.5f;   ///< how much of the step a synth's note sounds
            double stepSeconds = 0.0, stepFrames = 0.0;   ///< the step's length, in both
            std::uint64_t frame = 0;   ///< when it is heard, 0: now
        };
        virtual void hit(const Hit& h) { (void)h; }   ///< a sink that plays none lets it by
    };

    /// @brief How the sixteen sliders are divided up, as the 1601's own switch does it.
    enum class Mode : std::uint8_t {
        split,   ///< 8/2: two rows of eight, run side by side
        single,  ///< 16/1: one run of sixteen, A then B
    };

    /// @brief Whether stages are played in order or picked at random.
    enum class Order : std::uint8_t { sequential, random };

    /// @brief What gate bus 3 does, beyond being a gate.
    enum class Bus3 : std::uint8_t {
        off,    ///< nothing: it is just a third gate
        skip,   ///< a stage with bus 3 set is passed over
        reset,  ///< a stage with bus 3 set sends the sequence back to the first
    };

    /// @brief One row's output.
    struct Row {
        std::array<float, stages> cv{};   ///< 0..1 per stage
        int target = off;                 ///< the engine it plays notes on, or off
        int gateBus = 0;                  ///< the bus that gates its notes
        int low = 36, span = 24;          ///< the note a slider plays at the bottom, and its travel in semitones
    };
    /// @brief The row's range made wide enough for @p note, its other notes kept.
    void reach(int row, int note);
    void setRange(int row, int low, int span);   ///< @brief Another range, the notes kept where they fit.
    void setNote(int row, int column, int note); ///< @brief The slider at @p column onto @p note, the range widened if it has to be.

    Seq1601();

    // --- edited state -------------------------------------------------------
    Row& row(int index);                      ///< @brief Row A or B.
    const Row& row(int index) const;          ///< @brief Row A or B, read-only.
    /// @brief Whether @p bus fires on stage @p stage, which is 0..allStages-1 - the same
    ///        sixteen gate switches the hardware has in a line above its sliders.
    bool gate(int bus, int stage) const;
    void setGate(int bus, int stage, bool on);///< @brief Set a gate.

    Mode mode() const { return runMode; }     ///< @brief 8/2 or 16/1.
    void setMode(Mode m);                     ///< @brief Set it, re-clamping the length.
    Order order() const { return runOrder; }  ///< @brief In order, or at random.
    void setOrder(Order o) { runOrder = o; }  ///< from the next step on
    Bus3 bus3() const { return bus3Mode; }    ///< @brief What the third bus does.
    void setBus3(Bus3 b) { bus3Mode = b; }    ///< from the next step on

    /// @brief The most stages this mode can run: eight per row, or all sixteen.
    int maxLength() const { return runMode == Mode::single ? allStages : rowStages; }
    /// @brief Whether the clock is on the slider at @p row, @p column.
    bool stagePlaying(int row, int column) const;

    int length() const { return steps; }      ///< @brief Stages played before looping.
    void setLength(int value);                ///< @brief Set the length, clamped to 1..@ref maxLength.
    int division() const { return divisionIndex; }  ///< @brief Index into SynthPattern::divisions.
    void setDivision(int index);                    ///< @brief Set the clock division.

    /// @brief START / STOP: whether it runs with the transport.
    bool enabled() const { return runEnabled; }
    void setEnabled(bool on) { runEnabled = on; }   ///< stopped, it lets go of its notes at the next window
    std::vector<std::string> save() const;    ///< @brief Its settings, a line each.
    void load(const std::string& line);       ///< @brief One of them back.

    void restart() { resetPending = true; }   ///< @brief RESET: the next step is the first stage.
    void step() { stepPending = true; }       ///< @brief STEP: one stage on, now.

    // --- running ------------------------------------------------------------
    /// @brief Advance, and play the notes the outputs call for.
    /// @param tick    Transport tick (24 PPQN).
    /// @param running Whether the transport is playing.
    /// @param notes   Where the notes go.
    void update(std::int64_t tick, bool running, NoteSink& notes);

    // --- running from the audio clock (the app's step scheduler) -------------
    /// @brief Start or stop with the transport (and its own START / STOP), and take a pending
    ///        STEP; every frame. The clock steps come from @ref stepAt.
    void run(bool transportRunning, NoteSink& notes);
    /// @brief One clock step, its notes to be heard at @p frame. The scheduler calls it, a
    ///        little ahead, on every tick that is a multiple of @ref ticksPerStep.
    void stepAt(std::uint64_t frame, NoteSink& notes);
    // --- from the keyboard, for playWindow (KeyTrigger.hpp) -------------------
    int lanes() const { return rows; }   ///< its rows, whether they are run as two or as one
    /// @brief @ref run, as playWindow calls it.
    void transport(bool running, std::int64_t now, NoteSink& notes) { (void)now; run(running, notes); }
    /// @brief Transport tick @p tick, heard at @p frame: a clock step, when one falls on it and @p lanes is not empty.
    void playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, NoteSink& notes);
    void playFree(std::int64_t, std::int64_t, double, std::uint32_t, bool, NoteSink&) {}   ///< nothing: it has no clock of its own
    /// @brief Back to the first stage on tick @p from, unless a row of @p others is playing: the two share one clock.
    ///        @return whether it did.
    bool startLanes(std::uint32_t which, std::uint32_t others, std::int64_t from);
    /// @brief The rows in @p which play nothing now; with no @p others it stands at its start. Their notes are let go
    ///        of by the caller.
    void stopLanes(std::uint32_t which, std::uint32_t others);
    void onTheGrid() { origin = 0; }   ///< count the steps from the transport's tick 0
    void keyStart() {}   ///< nothing: START / STOP stays as it is
    /// @brief Once through its length, in ticks; skipped stages are not taken off.
    std::int64_t cycleTicks(int) const { return static_cast<std::int64_t>(steps) * ticksPerStep(); }
    int ticksPerStep() const;   ///< @brief Transport ticks a clock step lasts, at the division.
    /// @brief What the screen and the outputs show: the steps heard by frame @p frame.
    void showUpTo(std::uint64_t frame);
    /// @brief Let go of every note it holds.
    void stop(NoteSink& notes);

    int currentStage() const { return shownStage; }   ///< @brief Playing stage (as heard), or -1 when stopped.
    /// @brief The note output @p row plays from the slider at @p column.
    int noteFor(int row, int column) const;
    /// @brief Output @p row's voltage now, 0..1: the stage it is on, held when stopped.
    float output(int row) const;
    /// @brief Whether gate bus @p bus is open now: the stage it is on has it, and it runs.
    bool gateOpen(int bus) const;

private:
    void enter(int newStage, NoteSink& notes);
    int advance(int from) const;              ///< the next position, honouring order and skip
    int gateIndex(int row, int position) const;  ///< which of the sixteen gates a row reads
    float cvAt(int row, int position) const;  ///< the voltage a row puts out at @p position
    int quantise(int row, float cv) const;    ///< a voltage of @p row's output as a note

    std::array<Row, rows> rowData{};
    std::array<std::array<bool, allStages>, gateBuses> gates{};
    Mode runMode = Mode::split;
    Order runOrder = Order::sequential;
    Bus3 bus3Mode = Bus3::off;
    std::uint32_t randomSeed = 0x3f8a1c2du;
    int steps = 8;
    int divisionIndex = SynthPattern::defaultDivision;
    bool runEnabled = true;
    bool resetPending = false;
    bool stepPending = false;

    int stage = -1;
    int lastStage = 0;                        ///< the stage the outputs hold while stopped
    std::int64_t lastTick = -1;
    bool wasRunning = false;
    std::array<int, rows> sounding{-1, -1};   ///< each output's note, -1 for none
    std::array<int, rows> soundingTarget{off, off};
    std::int64_t origin = 0;                  ///< the tick its first step falls on
    std::uint64_t noteFrame = 0;              ///< the frame the step being entered is heard at (0: now)
    // what is heard: a step scheduled ahead shows when its frame comes
    int shownStage = -1, shownLast = 0;
    std::array<Two<std::uint64_t, int>, 16> shownQueue{};
    int shownCount = 0;
};
