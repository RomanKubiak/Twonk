#pragma once

#include "NOTES/SEQ1601/Seq1601.hpp"

#include <array>
#include <cstdint>
#include <string>

class Parameter;
class Parameters;

/// @file DarkTime.hpp
/// @brief A step sequencer in the shape of the Doepfer Dark Time, as a source of notes.

/// @brief Two rows of eight knobs, each step with SKIP / OFF / ON and STOP / CONT / JUMP - the
///        sequencer the Pro-One, the Wasp and the PIF have inside them (StepSeq), on its own:
///        its rows play notes on any engine the 1601 can play.
///
/// LINK 2x(1-8) runs the rows side by side, each to its own engine; 1-16 runs one line of
/// sixteen to the first row's engine. RANGE spreads a knob over 1, 2 or 5 octaves; QUANTIZE
/// OFF plays every semitone, ON the major scale, SCALE the minor pentatonic; TRANSPOSE moves a
/// row an octave. SYNC INTERNAL runs at CLOCK's rate, TRANSPORT at its note value on the beat.
/// SKIP passes a step over, OFF is a step without a note, STOP halts the row after the step
/// until CONT, and a switch thrown to JUMP sends the row to its step on the next clock.
///
/// There can be any number of them. Its settings are "darktime.N.*" parameters, so sessions keep them. The app reads them once a
/// frame (@ref read) and clocks it from its step scheduler (@ref playTick, @ref playFree), ahead of
/// the sound, each step's notes on their frame; everything is on the UI thread.
class DarkTime {
public:
    static constexpr int rowSteps = 8, steps = 16, rows = 2;   ///< steps in a row, in both rows, and the rows
    /// @brief A step's upper switch, top to bottom: passed over, a step without a note, a note.
    enum Pad : int { padSkip, padOff, padOn };
    /// @brief Its other switch: the row halts after the step, goes on, or was sent to it.
    enum Flow : int { flowStop, flowCont, flowJump };
    /// @brief What clocks it: its own CLOCK in Hz, or the transport at CLOCK's note value.
    enum Sync : int { internal, synced };
    /// @brief Two rows of eight side by side, or one line of sixteen on the first row's target.
    enum Link : int { twoRows, sixteen };

    /// @brief Unit @p unit, from 0: its parameters are "darktime.<unit + 1>.*".
    explicit DarkTime(int unit = 0) : unit(unit) {}

    /// @brief Its settings, one parameter each, in this order.
    enum Setting : int { sKnob = 0, sPad = steps, sFlow = steps * 2, sTransA = steps * 3, sTransB, sRange, sQuant, sDirA, sDirB, sLink, sSync,
                         sClock, sWidth, sRun, sTargetA, sTargetB, sRootA, sRootB, sVel, settingCount };
    /// @brief A parameter for each @ref Setting, owned by Parameters.
    using Settings = std::array<Parameter*, settingCount>;
    /// @brief Unit @p unit's parameters added (again); where they are, to @ref read from.
    static Settings registerParameters(Parameters& params, int unit);
    /// @brief Retire every parameter of unit @p unit (from 0), when the unit is removed.
    static void retireParameters(Parameters& params, int unit);
    /// @brief "darktime.2.k5" for unit 1 (from 0), @p what "k5".
    static std::string key(int unit, const std::string& what);
    /// @brief The same for this unit.
    std::string key(const std::string& what) const { return key(unit, what); }

    /// @brief Its settings from the parameters, once a frame (before the scheduler runs).
    void read(const Settings& from);
    /// @brief Start and stop with the transport and RUN, and take the buttons. Every frame;
    ///        @p now: the frame being heard (STEP's note is timed from it; 0: now).
    void run(bool transportRunning, std::uint64_t now, Seq1601::NoteSink& notes);
    void stop(Seq1601::NoteSink& notes);     ///< @brief Let go of its notes, from the start again.
    void showUpTo(std::uint64_t frame);      ///< @brief The lights: the steps heard by @p frame.

    // --- the buttons ------------------------------------------------------------------------
    void startStop(Parameters& params);      ///< @brief START / STOP: RUN on or off.
    void cont() { contWanted = true; }       ///< @brief CONT: the halted rows go on.
    void reset() { resetWanted = true; }     ///< @brief RESET: the first step next.
    void step() { stepWanted = true; }       ///< @brief STEP: one step on, now.

    int shownStep(int row) const { return shown[static_cast<std::size_t>(row)]; }   ///< -1, or 0..15
    bool halted(int row) const { return held[static_cast<std::size_t>(row)]; }      ///< a STOP step holds it until CONT, STEP or a new start
    bool running() const { return runOn; }   ///< RUN as last read, whether or not the transport runs
    /// @brief The note step @p s plays (the knob, RANGE, QUANTIZE, TRANSPOSE and ROOT).
    int noteOf(int s) const;
    /// @brief What CLOCK reads: "4.0 Hz", or "1/16" synced.
    std::string clockText() const;
    int linked() const { return link; }   ///< a @ref Link
    /// @brief The MIDI note its knobs count from; linked 1-16, the first row's for both.
    int rootOf(int row) const { return root[static_cast<std::size_t>(link == sixteen ? 0 : row)]; }

    // --- from the keyboard, for playWindow (KeyTrigger.hpp) ---------------------------------
    /// @brief Its rows: two, or one when it is linked 1-16.
    int lanes() const { return link == sixteen ? 1 : rows; }
    /// @brief @ref run, as playWindow calls it; @p now in audio frames.
    void transport(bool running, std::int64_t now, Seq1601::NoteSink& notes) { run(running, static_cast<std::uint64_t>(now), notes); }
    /// @brief Transport tick @p tick, heard at @p frame: when CLOCK is synced and a step falls on it, a step
    ///        of the rows whose bits are set in @p lanes.
    void playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, Seq1601::NoteSink& notes);
    /// @brief SYNC INTERNAL: every step of CLOCK from @p now up to @p horizon (audio frames, @p rate a second).
    ///        With @p atOnce the notes go out for frame 0, which is now.
    void playFree(std::int64_t now, std::int64_t horizon, double rate, std::uint32_t lanes, bool atOnce, Seq1601::NoteSink& notes);
    /// @brief Put the rows in @p which back before their first step. The rows share one clock: it starts over at
    ///        tick @p from only when none of @p others is playing. @return whether it did.
    bool startLanes(std::uint32_t which, std::uint32_t others, std::int64_t from);
    /// @brief The rows in @p which stand before their first step again. Their notes are let go of by the caller.
    void stopLanes(std::uint32_t which, std::uint32_t others);
    void onTheGrid() { origin = 0; }   ///< count the steps from the transport's tick 0
    void keyStart() {}   ///< nothing: it has no START that a key would have to press
    /// @brief Once through, in ticks at CLOCK's note value; SKIP and STOP are not reckoned with.
    std::int64_t cycleTicks(int) const { return static_cast<std::int64_t>(link == sixteen ? steps : rowSteps) * ticksPerStep(); }

    int target(int row) const { return targets[static_cast<std::size_t>(row)]; }   ///< what it plays, a Seq1601::Target

private:
    void clockStep(std::uint64_t frame, double stepFrames, Seq1601::NoteSink& notes, std::uint32_t lanes = 3u);
    int nextStep(int row);
    void land(int row, int s, std::uint64_t frame, double stepFrames, Seq1601::NoteSink& notes);
    float random01();
    int ticksPerStep() const;

    int unit;
    // the settings, read once a frame
    std::array<float, steps> knob{};
    std::array<int, steps> pad{}, flow{}, flowWas{};
    std::array<int, rows> transpose{}, direction{}, targets{}, root{};
    int range = 0, quantize = 0, link = twoRows, sync = synced, velocity = 100;
    float clock = 0.5f, width = 0.5f;
    bool runOn = true, readOnce = false;
    // what it is doing
    std::array<int, rows> pos{-1, -1};
    std::array<bool, rows> held{};
    std::array<int, rows> jumpTo{-1, -1};
    std::array<int, rows> sounding{-1, -1}, soundingTarget{};
    bool contWanted = false, resetWanted = false, stepWanted = false, wasPlaying = false;
    double freeNext = -1.0;
    std::int64_t origin = 0;   ///< the tick a first step falls on
    std::uint32_t seed = 0x2545F491u;
    // the lights, as heard
    std::array<int, rows> shown{-1, -1};
    struct Shown { std::uint64_t frame; int a, b; };
    std::array<Shown, 32> queue{};
    int queued = 0;
};
