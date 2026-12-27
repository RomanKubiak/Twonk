/// @file
/// @brief The Evolver's step sequencer: four rows of sixteen steps against one clock.
#pragma once

#include <cstdint>

namespace evolver {

/// @brief Trigger Select (program parameter 54), in the hardware's order.
enum class Trigger : std::uint8_t {
    all = 0,        ///< the steps and the keys both trigger the envelopes
    seq,            ///< only the steps do; a key sets the pitch
    midi,           ///< only the keys do; the steps only modulate
    midiReset,      ///< as midi, and a key starts the rows over
    combo,          ///< the steps trigger while a key is held; the rows run on without one
    comboReset,     ///< as combo, and a key starts the rows over
    extEnv,         ///< the external input triggers (not modelled: as midi)
    extEnvReset,    ///< (as midiReset)
    extSeq,         ///< the external input runs the sequencer (not modelled: as seq)
    extSeqReset,    ///< (as seq, with a reset on start)
    seqOnce,        ///< a key runs the rows once through, to step 1 again; the steps trigger
    seqOnceReset,   ///< the same, and a key during the pass starts it over
    extOnce,        ///< (as seqOnce)
    keyStep,        ///< each key triggers, and while it runs moves the rows one step on
};

/// @brief One instance's sequencer.
///
/// It runs from MIDI Start (or Continue) to Stop in every mode; a key alone never starts it. A start
/// takes hold on the next clock tick, and so does a key that starts the rows over: in the Rst
/// modes every key does, in the others the first one after a start with no key held.
///
/// The clock is 24 ticks a quarter note, from MIDI clock while it arrives and from the
/// program's tempo otherwise; a step is the program's Clock Divide in ticks (the swing values
/// alternate a long and a short step). Each row runs on its own: a step value of 101 (RST)
/// sends that row back to its first step, so the rows can have different lengths; 102 (OFF)
/// on row 1 is a rest - no trigger, the value before it stays. Values 0 - 100 are the step's value.
class Sequencer {
public:
    static constexpr int rows = 4;
    static constexpr int steps = 16;
    static constexpr std::uint8_t reset = 101;   ///< a row starts over here
    static constexpr std::uint8_t rest = 102;    ///< row 1: no trigger on this step

    /// @brief What a block of the sequencer did.
    struct Events {
        bool gateOn = false;    ///< a step that triggers began (retrigger the envelopes)
        bool gateOff = false;   ///< the triggered step's gate ended
        bool stepped = false;   ///< the rows moved (the values changed)
    };

    void setTrigger(int value);
    void setTempo(int bpm);
    void setDivide(int value);
    /// @brief Step @p index (row * 16 + step) to its raw value, as a dump carries it.
    void setStep(int index, std::uint8_t value);

    // --- MIDI, from the main loop (the board) or the tests -------------------------------
    void midiStart();               ///< 0xFA: from the first step
    void midiContinue();            ///< 0xFB
    void midiStop();                ///< 0xFC
    void midiClock();               ///< 0xF8: one tick
    /// @brief A key went down (a note-on that this instance plays). @return whether the key
    ///        itself should trigger the envelopes (Trigger Select decides).
    bool keyDown();
    /// @brief The last key held came up.
    void keyUp();
    /// @brief Whether, in this Trigger Select, a key gates the envelopes itself.
    bool keysTrigger() const;
    /// @brief Forget every key (all notes off).
    void keysReleased() { keysHeld = 0; }
    /// @brief Keys held now.
    int held() const { return keysHeld; }

    /// @brief Run @p frames samples at @p fs. Ticks from MIDI clock are taken as they came;
    ///        without MIDI clock for a while, the program's tempo makes them.
    Events advance(int frames, float fs);

    /// @brief Row @p row's value now, 0..1 (a rest or reset reads as 0).
    float value(int row) const;
    /// @brief Row @p row's value now in steps of the hardware's 0 - 100.
    int raw(int row) const;
    bool running() const { return isRunning; }
    Trigger triggerMode() const { return trigger; }   ///< Trigger Select as the program set it
    int position(int row) const { return pos[row]; }
    /// @brief Row @p row's current step as stored: 0 - 100, or @ref reset / @ref rest.
    std::uint8_t stepValue(int row) const { return row >= 0 && row < rows ? at(row, pos[row]) : 0; }

private:
    int ticksPerStep() const;       ///< this step's length (swing alternates)
    void moveOn();                  ///< every row a step on
    void restart();                 ///< every row to its first step
    bool stepsTrigger() const;      ///< whether this mode's steps gate the envelopes now
    std::uint8_t at(int row, int step) const { return data[row * steps + step]; }

    void startStep(Events& e);      ///< the current step begins: trigger it if it should
    bool isOnce() const;            ///< a mode that plays one pass a key
    void holdValues();              ///< note the rows' values, for the rests to come

    std::uint8_t data[rows * steps] = {};
    int pos[rows] = {};
    Trigger trigger = Trigger::all;
    int tempo = 120;
    int divide = 6;                 ///< 16n
    std::uint8_t lastValue[rows] = {};   ///< each row's last value that was not a rest or a reset
    bool isRunning = false;         ///< between MIDI Start and Stop
    bool starting = false;          ///< the first step begins on the next tick
    bool firstKey = false;          ///< started with no key held, and none came since
    bool once = false;              ///< a once mode's pass is asked for or under way
    bool wrapped = false;           ///< ...and has come round to step 1
    int tick = 0;                   ///< ticks into the current step
    int gateTicks = 0;              ///< ticks left on the triggered step's gate
    bool gateOpen = false;
    bool swingLong = true;          ///< which half of a swung pair this step is
    double internalTicks = 0.0;     ///< the tempo clock, fractional ticks owed
    double sinceMidiClock = 1e9;    ///< seconds since the last MIDI clock

    // The board's main loop calls the MIDI side while the audio interrupt runs advance():
    // each counter has one writer (the loop counts, advance() takes), so nothing is lost
    // when the interrupt lands between a read and a write.
    volatile std::uint32_t clockSeen = 0, startSeen = 0, stopSeen = 0, continueSeen = 0, keyDownSeen = 0;
    volatile bool startedKeyless = false;   ///< no key was held at the last start
    volatile int keysHeld = 0;      ///< written by the loop only
    std::uint32_t clockTaken = 0, startTaken = 0, stopTaken = 0, continueTaken = 0, keyDownTaken = 0;
};

}  // namespace evolver
