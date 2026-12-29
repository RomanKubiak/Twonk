#pragma once

#include <array>
#include <bitset>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

/// @file StepSeq.hpp
/// @brief A 16-step, 3-page analogue-style step sequencer that lives inside a synth (the Pro-One's,
///        the Wasp's): its controls are a block in the synth's own control list.

/// @brief The step sequencer: 16 steps, each a knob on every one of 3 pages and two switches -
///        SKIP / OFF / ON (passed over, no gate, a gate) and STOP / CONT / JUMP (it halts there
///        after playing it, it goes on, it goes there at once) - and its own controls: RUN,
///        FREE at its CLOCK or on the transport's beat at the CLOCK's note value (SYNC), PULSE
///        WIDTH, DIRECTION, LENGTH, and for the pitch TRANSPOSE, RANGE and QUANTIZE.
///
/// Each page goes to a destination: OFF, PITCH - then the sequencer plays the synth's voice,
/// the gates from the steps' ON switches and the PULSE WIDTH, the keys transposing it - or one
/// of the synth's knobs, the step's value (by the page's amount, -1..+1) added to the knob's.
///
/// The synth keeps the controls (atomics, set from any thread) at @ref Offset from its first
/// one, and on the audio thread calls @ref begin once a block, @ref sample once a frame.
class StepSeq {
public:
    static constexpr int steps = 16, pages = 3;   ///< steps in a page, and the pages
    /// @brief Where each control sits from the synth's first sequencer control.
    enum Offset : int {
        knobs = 0,                    ///< page * steps + step
        gates = knobs + pages * steps,///< SKIP / OFF / ON
        flows = gates + steps,        ///< STOP / CONT / JUMP
        run = flows + steps, sync, clock, width, dir, length, transpose, range, quant,
        dest,                         ///< a page's: 0 OFF, 1 PITCH, 2.. the synth's knobs
        amount = dest + pages,        ///< a page's, 0..1 for -1..+1
        page = amount + pages,        ///< the page the screen shows
        count
    };
    static int knob(int pg, int st) { return knobs + pg * steps + st; }   ///< a step's knob, as an @ref Offset

    /// @brief Control @p o's parameter key ("sqa1", "sqrun"...), name, positions (0: a knob) and
    ///        default; @p destCount the destinations a page can take, @p destDef / @p amountDef
    ///        the pages' defaults.
    static void describe(int o, std::string& key, std::string& name, int& positions, float& def, int destCount,
                         const float (&destDef)[pages], const float (&amountDef)[pages]);
    /// @brief A switch's position name; nullptr for a page's destination (the synth names those).
    static const char* positionName(int o, int position);

    static float hz(float k);                   ///< FREE: the CLOCK knob's rate, 0.25 .. 40 Hz
    static double beats(float k);               ///< TEMPO: its note value in beats, 1/1 .. 1/32
    static const char* divisionName(float k);   ///< "1/16", "1/8T"...

    // --- any thread: the buttons, and what it is doing --------------------------------------------
    void reset() { resetReq.fetch_add(1, std::memory_order_relaxed); }   ///< RESET: the first step next
    void advance() { stepReq.fetch_add(1, std::memory_order_relaxed); }   ///< STEP: one step on, also when it stands
    /// @brief To step @p st (from 0) at once, struck there.
    void jump(int st) { jumpTo.store(st, std::memory_order_relaxed); jumpReq.fetch_add(1, std::memory_order_release); }
    int stepShown() const { return led.load(std::memory_order_relaxed); }   ///< -1, or the step it is on
    bool haltedShown() const { return haltLed.load(std::memory_order_relaxed); }   ///< a STOP step holds it

    // --- audio thread ------------------------------------------------------------------------------
    /// @brief The transport at the start of the block, in beats; before @ref begin, every block.
    void setTransport(double beat, double beatsPerFrame, bool running) { tBeat = beat; tPerFrame = beatsPerFrame; tRunning = running; }
    /// @brief The block's settings, the buttons and the switches' edges. @p controls: the synth's
    ///        first sequencer control.
    void begin(const std::atomic<float>* controls, float sampleRate);
    /// @brief A page on PITCH, its clock running: it plays the voice - unless it is being recorded
    ///        and a key is held: then the keys do, to be heard as they are played.
    bool driving() const { return drive && !(monitored && keysDown.any()); }
    void setMonitor(bool on) { monitored = on; }   ///< @brief It is being recorded.
    bool monitoring() const { return monitored; }  ///< as @ref setMonitor left it
    /// @brief A key went down or up: before @ref driving is asked, every block.
    void key(bool on, int note) { keysDown.set(static_cast<std::size_t>(note & 127), on); }
    void keysUp() { keysDown.reset(); }   ///< all of them up
    /// @brief A synth of two voices: destination @p d is the second one's pitch (its place in
    ///        addTo's list a -1). Set once, before anything plays.
    void setSecondPitch(int d) { secondDest = d; }
    bool drivesFirst() const { return driving() && first; }     ///< a page on PITCH, the first voice's
    bool drivesSecond() const { return driving() && second; }   ///< a page on the second voice's
    float semis2() const { return pitch2; }                 ///< what those play, as @ref semis
    /// @brief A key while it plays the voice: it transposes it (@p semis from the synth's C).
    void keyShift(int semis) { shift = monitored ? 0 : semis; }
    /// @brief What the pages on PITCH play: semitones over the synth's C (the keys' and TRANSPOSE in).
    float semis() const { return pitch; }
    /// @brief Add the pages' values to the knobs they go to: @p mod per synth control, @p destKnobs
    ///        the synth's knob for destination 2, 3...
    void addTo(float* mod, const std::vector<int>& destKnobs) const;
    /// @brief Frame @p i of the block: @return a gate starts (a new step that is ON, or a jump).
    bool sample(unsigned i);
    bool gate() const { return stepGate && (tie || through < pw); }   ///< the gate now
    void end();   ///< after the block: the lights

private:
    float get(int o) const { return c[o].load(std::memory_order_relaxed); }
    int sw(int o) const { return static_cast<int>(get(o) + 0.5f); }
    void updatePitch();   ///< the pages' semitones at the step it is on
    int next(int len);    ///< the step after this one, -1 none (all skipped)
    void land(int st);    ///< on @p st: its gate; a STOP halts it there
    float random();       ///< 0..1

    const std::atomic<float>* c = nullptr;
    float rate = 48000.0f;
    int pos = -1, dirNow = 1, len = steps, shift = 0;
    double phase = 0.0, through = 0.0;
    long long lastDiv = 0;
    bool divKnown = false, halted = false, wasRun = false, wasTransport = false;
    bool stepGate = false, landed = false, trig = false;
    bool runOn = false, tempo = false, clockOn = false, drive = false, tie = false;
    float pw = 0.5f, hzNow = 4.0f, pitch = 0.0f, pitch2 = 0.0f;
    int secondDest = -1;
    bool first = false, second = false;
    bool monitored = false;
    std::bitset<128> keysDown;
    double divBeats = 0.25;
    std::array<int, steps> flowWas{};
    std::uint32_t seed = 0x9E3779B9u;
    unsigned resetSeen = 0, stepSeen = 0, jumpSeen = 0;
    std::atomic<unsigned> resetReq{0}, stepReq{0}, jumpReq{0};
    std::atomic<int> jumpTo{-1};
    double tBeat = 0.0, tPerFrame = 0.0;
    bool tRunning = false;
    std::atomic<int> led{-1};
    std::atomic<bool> haltLed{false};
};
