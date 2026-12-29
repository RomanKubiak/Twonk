#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "ProOneBoard.hpp"
#include "NOTES/StepSeq.hpp"

/// @file ProOne.hpp
/// @brief A Sequential Circuits Pro-One: two VCOs, noise, a four-pole resonant lowpass, two ADSRs,
///        the LFO/CLOCK, the MODULATION matrix, glide, the arpeggiator and the 40-note sequencer -
///        and the mods of tellun.com/proone (oscillator A's triangle, coloured noise, inverted LFO
///        and sample & hold, resonance as a destination, the filter envelope inverted).

/// @brief One Pro-One (the ACID page has up to four): its panel, keys, sequencers and clock. The voice, and what each
///        knob does to it, is the board's (ProOneBoard.hpp).
///
/// As the operation manual (CM 100B, 5/81) has it:
///
/// - OSC A: one-octave FREQUENCY, four-position OCTAVE, SAW and PULSE switches (both on: summed,
///   neither: silent), PULSE WIDTH 0 - 100 % (silent at the ends), SYNC to OSC B. Always played
///   by the keyboard.
/// - OSC B: the same plus TRIANGLE, LO FREQ (sub-audio) and KYBD (off: it ignores the keys).
/// - MIXER: OSC A, OSC B and NOISE into the filter.
/// - FILTER: 24 dB/octave lowpass, self-oscillating from between 5 and 6 on RESONANCE; ENVELOPE AMOUNT
///   and KEYBOARD AMOUNT (tracking the keys at about 8).
/// - Two ADSRs, 1.4 ms to many seconds a stage, released from wherever the key lets go.
/// - LFO/CLOCK 0.17 - 30 Hz, SAW, TRIANGLE and PULSE switches (summed); it clocks the arpeggiator,
///   the sequencer and REPEAT.
/// - MODULATION: FIL ENV, OSC B and LFO, each an AMOUNT and a ROUTE (WHEEL or DIRECT); OSC A
///   FREQ, OSC A PW, OSC B FREQ, OSC B PW and FILTER each take the WHEEL bus (scaled by the mod
///   wheel), nothing, or the DIRECT bus. OSC B on OSC A FREQ is audio-rate FM.
/// - GLIDE: RATE, and AUTO (only between keys held legato).
/// - MODE: NORMAL (lowest key, single trigger) or RETRIG (the last key, a gate each); REPEAT
///   (gates at the clock rate); DRONE (the gate held on). With REPEAT or DRONE the keys only
///   change the pitch.
/// - ARPEGGIATE UP or UP/DOWN over the keys held, latched by RECORD while it runs.
/// - SEQUENCER: 40 notes shared by SEQ 1 and SEQ 2, recorded a key at a time (a rest: RECORD to
///   PLAY and back), played at the clock rate, transposed by a key from C1 (MIDI 48).
///
/// Settings from any thread (the parameters "proone.N.*"), notes from the MIDI thread through a
/// small queue, rendered on the audio thread; nothing allocates there.
class ProOne {
public:
    /// @brief Every control on the panel and the mods', as a value: a knob 0..1, a switch its
    ///        position (0 the top / left one as printed).
    enum Control : int {
        // MODULATION
        modEnvAmount, modEnvRoute, modOscBAmount, modOscBRoute, modLfoAmount, modLfoRoute,
        destAFreq, destAPw, destBFreq, destBPw, destFilter,
        // OSCILLATOR A
        aFreq, aOctave, aSaw, aPulse, aPw, aSync,
        // OSCILLATOR B
        bFreq, bOctave, bSaw, bTri, bPulse, bPw, bLoFreq, bKybd,
        // LFO/CLOCK, SEQUENCER, ARPEGGIATE, MODE
        lfoFreq, lfoSaw, lfoTri, lfoPulse, seqBank, seqRecord, arpMode, retrig, repeat, drone,
        // MIXER, GLIDE
        mixA, mixB, mixNoise, glideRate, glideAuto,
        // FILTER
        cutoff, resonance, filterEnv, filterKybd, fAttack, fDecay, fSustain, fRelease,
        // AMPLIFIER, and the right-hand column
        aAttack, aDecay, aSustain, aRelease, masterTune, volume,
        // the tellun mods, and the clock from the transport
        aTriMix, noiseColour, lfoSource, destRes, envInvert, clockSync,
        modWheel,
        // the step sequencer under the panel: per step a knob on each page and two switches,
        // then its own controls (see sqKnob, sqGate, sqFlow)
        sqKnobs,
        sqGates = sqKnobs + StepSeq::gates,   ///< SKIP / OFF / ON
        sqFlows = sqKnobs + StepSeq::flows,   ///< STOP / CONT / JUMP
        sqRun = sqKnobs + StepSeq::run, sqSync, sqClock, sqWidth, sqDir, sqLength, sqTranspose, sqRange, sqQuant,
        sqDest,                               ///< a page's destination: OFF, PITCH or a knob (sqDestControl)
        sqAmount = sqKnobs + StepSeq::amount, ///< a page's amount, 0..1 for -1..+1
        sqPage = sqKnobs + StepSeq::page,     ///< the page the screen shows
        controlCount = sqKnobs + StepSeq::count
    };
    /// @brief What a control is: its parameter key, name, positions (0: a knob) and default.
    struct Spec {
        const char* key;   ///< the end of its parameter's id, after "proone.N."
        const char* name;   ///< in capitals: "OSC A PULSE WIDTH"
        int positions;   ///< a switch's; 0: a knob, 0..1
        float def;   ///< a knob's 0..1 or a switch's position
    };
    static const Spec& spec(int c);   ///< of control @p c, clamped into the list
    /// @brief A switch's position names, top to bottom ("WH", "OFF", "DIR").
    static const char* positionName(int c, int position);

    // --- the step sequencer -----------------------------------------------------------------
    /// 16 steps; on each of its 3 pages a step has a knob, and each page goes to a destination -
    /// PITCH (then the sequencer plays the voice: the gates from the steps' ON switches and the
    /// PULSE WIDTH, the keys transposing it) or any of the panel's knobs, its step's value
    /// added there, scaled by the page's amount. It runs FREE at its CLOCK, or on the
    /// transport's beat at the CLOCK's note value (TEMPO).
    static constexpr int sqSteps = StepSeq::steps, sqPages = StepSeq::pages;   ///< pages of knobs, 3
    /// @brief The control of @p step's knob (0..15) on @p page (0..2).
    static int sqKnob(int page, int step) { return sqKnobs + page * sqSteps + step; }
    static int sqGate(int step) { return sqGates + step; }   ///< the control of its SKIP / OFF / ON switch
    static int sqFlow(int step) { return sqFlows + step; }   ///< the control of its STOP / CONT / JUMP switch
    static int sqDestCount();   ///< positions of a page's destination switch
    /// @brief What position @p d of that switch goes to: -1 OFF, -2 PITCH, -3 PITCH OSC B (the last position:
    ///        oscillator B alone), else a knob (a control).
    static int sqDestControl(int d);
    static float sqHz(float k);   ///< the CLOCK knob on FREE: steps a second, 0.25 .. 40
    static double sqBeats(float k);   ///< the CLOCK knob on TEMPO: beats a step, 1/1 .. 1/32
    static const char* sqDivisionName(float k);   ///< the same as text: "1/16"

    void sqMonitor(bool on) { seq.setMonitor(on); }   ///< @brief Being recorded (StepSeq::setMonitor). Audio thread.
    void sqReset() { seq.reset(); }             ///< @brief Back to the first step.
    void sqAdvance() { seq.advance(); }         ///< @brief One step on, now.
    /// @brief To step @p step now (its JUMP switch), running again if a STOP halted it.
    void sqJump(int step) { seq.jump(step); }
    int sqStepShown() const { return seq.stepShown(); }   ///< -1, or the step it is on
    bool sqHaltedShown() const { return seq.haltedShown(); }   ///< a STOP switch halted it

    /// @brief The transport, for TEMPO: its beat at the block's first frame, beats per frame,
    ///        and whether it plays. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running) { seq.setTransport(beat, beatsPerFrame, running); }

    static constexpr int memorySize = 40;   ///< the sequencer's notes, both banks
    static constexpr int rest = -1;          ///< a step that plays nothing

    ProOne();
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start from silence. Not while @ref render runs.
    void prepare(unsigned int sampleRate);

    // --- settings, any thread ---------------------------------------------------------------
    /// @brief Control @p c to @p v: a knob 0..1, a switch its position. An unknown @p c is ignored.
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    /// @brief As set, without what the sequencer adds; @p c is not checked.
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};   ///< the power: off, it fades out
    std::atomic<float> bend{0.0f};        ///< the pitch wheel, -1..1 (a fifth each way)
    std::atomic<bool> transportRunning{false};   ///< for CLOCK on TEMPO: stopped, the LFO is the clock
    std::atomic<float> transportTempo{120.0f};   ///< BPM; on TEMPO the clock is its sixteenths

    // --- notes, one producer (the MIDI thread or the screen's keys) ----------------------------
    /// @brief A MIDI note down (velocity 0: up), for the next block; how hard makes no difference.
    /// A full queue (64) drops the event.
    void noteOn(int note, int velocity);
    void noteOff(int note);   ///< the key up
    void allNotesOff();   ///< any thread: at the next block every key is let go, the arpeggiator's latched ones too

    // --- the sequencer's memory: the audio thread records it, the session keeps it ---------------
    /// @brief The memory as it is now: @p notes (rest for a rest), SEQ 1's length then SEQ 2's.
    void memory(std::array<int, memorySize>& notes, int& seq1, int& seq2) const;
    /// @brief Replace the memory (a session loaded); the lengths are clamped to fit.
    void setMemory(const std::array<int, memorySize>& notes, int seq1, int seq2);
    /// @brief Bumped each time the audio thread records into the memory.
    unsigned memoryVersion() const { return memVersion.load(std::memory_order_acquire); }

    // --- audio thread ------------------------------------------------------------------------
    /// @brief Render a block (mono, into both). @return false when it is off and silent.
    bool render(float* left, float* right, unsigned int frames);

    // --- for the screen ----------------------------------------------------------------------
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }   ///< the voice's gate, as the LED
    /// @brief The MIDI note sounding, after the glide; -1 before the first block.
    int noteShown() const { return noteLed.load(std::memory_order_relaxed); }
    int stepShown() const { return stepLed.load(std::memory_order_relaxed); }   ///< -1, or the step playing
    /// @brief 0..1, a triangle in the LFO's phase, whatever its wave.
    float lfoShown() const { return lfoLed.load(std::memory_order_relaxed); }

    /// @brief The knobs of a panel set before the voice was the board (sessions until December 2026), moved to where
    ///        it sounds the nearest to what it did: the board's knobs have the schematic's laws.
    static void convert(std::array<float, controlCount>& values);

private:
    std::array<std::atomic<float>, controlCount> controls;
    float rate = 48000.0f;
    static void convertOne(std::array<float, controlCount>& values);
    struct Player;

    // the note queue (single producer, the audio thread consumes)
    struct Event { std::uint8_t on, note, velocity; };
    std::array<Event, 64> queue{};
    std::atomic<unsigned> qHead{0}, qTail{0};
    std::atomic<bool> panic{false};
    void push(Event e);

    // keys and what they play (audio thread)
    std::array<int, 16> held{};   ///< the keys down, in the order they went
    int heldCount = 0;
    std::array<int, 16> latched{};   ///< the arpeggiator's notes, latched by RECORD
    int latchedCount = 0;
    bool latching = false;
    void keyDown(int note);
    void keyUp(int note);

    // the sequencer's memory (written here, read by the screen through memory())
    std::array<std::atomic<int>, memorySize> mem;
    std::atomic<int> len1{0}, len2{0};
    std::atomic<unsigned> memVersion{0};
    void record(int bank, int note);
    int recordedThisTake = 0;
    bool wasRecording = false;
    float sinceToPlay = 10.0f;   ///< seconds since RECORD went to PLAY (a rest if it comes back soon)
    int lastBank = 1;            ///< the bank switch last block (1: OFF)

    // the clock and what it drives
    double clockPhase = 0.0;     ///< the transport's (CLOCK on TEMPO)
    bool clockWas = false;       ///< the LFO's square a sample ago
    bool arpRunning = false;     ///< the arpeggiator has a key: its first one started the clock
    int arpIndex = -1, arpDir = 1, seqIndex = -1;
    int transpose = 0;           ///< the sequencer's, from C1
    int stepNote = -1;           ///< what the arpeggiator or the sequencer plays
    bool stepGate = false;

    // the voice
    int keyNote = 48;            ///< the pitch the keyboard asks for (MIDI note)
    bool keyGate = false, gateWas = false;
    p1::Board board;
    float fade = 0.0f;           ///< the power switch, without a click
    static constexpr float outGain = 0.65f;   ///< as loud in the mixer as the Pro-One before it

    // the step sequencer, and what its pages add to the knobs this block
    StepSeq seq;
    std::array<float, controlCount> modOff{};

    std::atomic<bool> gateLed{false};
    std::atomic<int> noteLed{-1}, stepLed{-1};
    std::atomic<float> lfoLed{0.0f};
};
