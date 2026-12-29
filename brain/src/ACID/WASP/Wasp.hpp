#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "NOTES/StepSeq.hpp"

/// @file Wasp.hpp
/// @brief The EDP Wasp (Electronic Dream Plant, 1978), as its owner's manual has it
///        (wasp/EDP-Wasp-Manualsmall.pdf, the controls by their numbers in its Fig. 1).

/// @brief The Wasp (the ACID page's fourth instrument): a monophonic synth.
///
/// The voice (manual sections II - IX):
/// - two oscillators, each FT 32' - 2' (five octaves) and OFF / SAW / PULSE (8, 9). Osc 1's pulse
///   WIDTH runs 10 - 50 % (6); osc 2 has a PITCH (7) from nearly an octave down to 3 - 4 semitones up
///   instead, and its rectangle is a square;
/// - digital pseudo-random NOISE (11), mixed in with them;
/// - the CONTROL OSC: 1 - 100 Hz (10), sine, rising and falling saw, square, noise, or noise sampled
///   and held at its rate (13), on both oscillators' pitch by up to a tone (PITCH MOD, 12) and on
///   the filter by +- (16);
/// - the FILTER, the part that made the Wasp's sound: LO / BAND / HI (15), FREQ (14), Q (17), the
///   control oscillator (16) and the control envelope (18) on it, both + or -, and the keyboard;
/// - the VCA ENV: linear attack 3 ms - 2 s (19), exponential decay 3 ms - 12 s (21) that is also
///   the release, SUSTAIN LEVEL (23) - fully anticlockwise, REPEAT (attack / decay cycles while a
///   key is held);
/// - the CONTROL ENV: started from the VCA envelope after a DELAY of up to 1 s (24 - fully
///   anticlockwise, REPEAT), linear attack and decay 15 ms - 6 s (20, 22), no sustain;
/// - BEND about a semitone either way with a 90 degree dead band (1), on the oscillators and the
///   filter; TUNE about a tone either way (2, the preset under BEND); GLIDE up to 3 s over two
///   octaves (3), a lag on each oscillator's pitch after the control oscillator joins it - so its
///   square has its edges rounded, and the two oscillators, each on a lag of its own (osc 2's taken
///   a fifth slower, as two circuits' parts differ), drift apart while they glide: both as the
///   manual describes them; VOLUME (25).
///
/// The filter: the manual's data (section IX) are 12 dB an octave in high- and low-pass, 6 dB in
/// band-pass (of fixed bandwidth), Q "from maximally flat to the verge of oscillation", an
/// "automatic overload limiter", the turnover proportional to the control oscillator, the control
/// envelope, the knob and the keyboard. The Wasp's state-variable filter is built from CMOS
/// inverters run as amplifiers (their low, finite gain and soft, lopsided clipping) behind OTAs
/// (the tanh of their input pair), and that is how it is modelled here:
/// - two integrators, each an OTA's current into an inverter: the OTA's input saturates (tanh), the
///   inverter's output saturates softly and unevenly - it reaches further toward one rail than the
///   other, so it adds even harmonics as it clips;
/// - the integrators leak (the inverters' open-loop gain, about 24), which caps the Q near 12: the
///   filter rings hard at full Q and does not quite oscillate;
/// - the summing amplifier that makes the high-pass is an inverter too;
/// - the loop's saturation is the overload limiter: the louder it rings, the more it is held down;
/// - band-pass with its damping fixed (Q 1), as the manual has it, Q acting in LO and HI;
/// - the cutoff 30 Hz - 16 kHz, limited at both ends;
/// - four times oversampled (two at 88.2 / 96 kHz) so the clipping does not alias.
///
/// Settings from any thread; notes from the MIDI thread (a small queue); rendered on the audio
/// thread, nothing allocated there.
class Wasp {
public:
    /// @brief The panel's controls (a knob 0..1, a switch its position), then the step sequencer's.
    enum Control : int {
        bend, tune, glide,
        osc1Ft, osc1Width, osc1Wave,
        osc2Ft, osc2Pitch, osc2Wave,
        lfoFreq, pitchMod, noise, lfoWave,
        filterFreq, filterMode, filterQ, filterLfo, filterEnv,
        vcaAttack, vcaDecay, vcaSustain,
        envAttack, envDecay, envDelay,
        volume,
        // the step sequencer (StepSeq): its controls in StepSeq's order from here
        sqKnobs,
        sqGates = sqKnobs + StepSeq::gates, sqFlows = sqKnobs + StepSeq::flows,
        sqRun = sqKnobs + StepSeq::run, sqSync, sqClock, sqWidth, sqDir, sqLength, sqTranspose, sqRange, sqQuant,
        sqDest, sqAmount = sqKnobs + StepSeq::amount, sqPage = sqKnobs + StepSeq::page,
        controlCount = sqKnobs + StepSeq::count
    };
    /// @brief The control of @p step's knob (0..15) on @p page (0..2).
    static int sqKnob(int page, int step) { return sqKnobs + StepSeq::knob(page, step); }
    static int sqGate(int step) { return sqGates + step; }   ///< the control of its SKIP / OFF / ON switch
    static int sqFlow(int step) { return sqFlows + step; }   ///< the control of its STOP / CONT / JUMP switch
    static int sqDestCount();   ///< positions of a page's destination switch
    /// @brief What position @p d of that switch goes to: -1 OFF, -2 PITCH, -3 PITCH OSC 2 (the last position:
    ///        oscillator 2 alone), else a knob (a control).
    static int sqDestControl(int d);
    /// @brief A control: its parameter key, its name, its positions (0: a knob, 0..1) and default.
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);   ///< of control @p c, clamped into the list
    static const char* positionName(int c, int position);   ///< the name of @p position of switch @p c; "" for a knob

    Wasp();
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start from silence. Not while @ref render runs.
    void prepare(unsigned int sampleRate);

    // --- settings, any thread ---------------------------------------------------------------------
    /// @brief Control @p c to @p v: a knob 0..1, a switch its position. Any thread; an unknown @p c is ignored.
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    /// @brief As set, without what the sequencer adds; @p c is not checked.
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};   ///< the power: off, it plays its release out
    std::atomic<float> midiBend{0.0f};   ///< MIDI pitch bend, -1..1: a semitone either way, as BEND

    // --- notes, one producer (MIDI, or the screen's keys) --------------------------------------------
    /// @brief A MIDI note down (velocity 0: up), for the next block; how hard makes no difference.
    /// One thread only: the queue has one producer. A full queue (64) drops the event.
    void noteOn(int note, int velocity);
    void noteOff(int note);   ///< from the thread of @ref noteOn
    void allNotesOff();   ///< any thread: at the next block every key is let go

    // --- audio thread --------------------------------------------------------------------------------
    /// @brief Render a block, the same in both channels. Audio thread.
    /// @return false when it is off and its release is over; the block is then left as it was.
    bool render(float* left, float* right, unsigned int frames);
    /// @brief The transport, for the sequencer's TEMPO. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running) { seq.setTransport(beat, beatsPerFrame, running); }

    // --- the step sequencer's buttons and lights, any thread ------------------------------------
    void sqMonitor(bool on) { seq.setMonitor(on); }   ///< @brief Being recorded (StepSeq::setMonitor). Audio thread.
    void sqReset() { seq.reset(); }   ///< back to the first step. Any thread, as the next two: taken at the next block
    void sqAdvance() { seq.advance(); }   ///< one step on
    void sqJump(int step) { seq.jump(step); }   ///< to @p step (0..15), running again if a STOP halted it
    int sqStepShown() const { return seq.stepShown(); }   ///< -1, or the step it is on
    bool sqHaltedShown() const { return seq.haltedShown(); }   ///< a STOP switch halted it

    // --- for the screen ------------------------------------------------------------------------------
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }   ///< a key, or the sequencer, holds the gate
    float lfoShown() const { return lfoLed.load(std::memory_order_relaxed); }   ///< 0..1, its wave as it is now; 0.5 the middle

    // --- the knobs' laws, from the manual's figures ----------------------------------------------------
    static float vcaAttackSeconds(float k);   ///< 3 ms .. 2 s
    static float vcaDecaySeconds(float k);    ///< 3 ms .. 12 s (to -40 dB)
    static float envSeconds(float k);         ///< 15 ms .. 6 s (the control envelope's attack and decay)
    static float envDelaySeconds(float k);    ///< 0 .. 1 s (0 below the REPEAT click)
    static float lfoHz(float k);              ///< 1 .. 100 Hz
    static float cutoffHz(float k);           ///< 30 Hz .. 16 kHz at C3
    static float glideSeconds(float k);       ///< 0 .. 3 s over two octaves
    static float osc2Semis(float k);          ///< -11 .. +4 semitones
    static float bendSemis(float k);          ///< the knob's dead band, then +-1
    static bool repeatAt(float k) { return k < 0.02f; }   ///< SUSTAIN LEVEL and DELAY: the click

    /// @brief The filter on its own (public for the tests): one oversampled step of @p x, the
    ///        output of @p mode (0 LO, 1 BAND, 2 HI), @p g the integrators' gain (tan(pi fc / fs)),
    ///        @p k the knob's damping (the inverters' leak is added to it).
    struct Filter {
        float s1 = 0.0f, s2 = 0.0f;   ///< the two integrators' states
        float process(float x, float g, float k, int mode);   ///< @return the output @p mode chose
    };

private:
    std::array<std::atomic<float>, controlCount> controls;
    float rate = 48000.0f;
    int over = 4;   ///< the filter's oversampling

    // the keys
    struct KeyEvent { std::uint8_t on, note; };
    std::array<KeyEvent, 64> keys{};
    std::atomic<unsigned> keyHead{0}, keyTail{0};
    std::atomic<bool> panic{false};
    std::array<int, 16> held{};
    int heldCount = 0;
    int note = 48;
    bool gate = false;

    // the oscillators: phases, and each one's frequency gliding at its own pace
    double phase1 = 0.0, phase2 = 0.0;
    float hz1 = 130.8f, hz2 = 130.8f;
    std::uint32_t lfsr = 0x1u;   ///< the noise's shift register
    float noiseValue();

    // the control oscillator
    double lfoPhase = 0.0;
    float lfoHeld = 0.0f;        ///< RANDOM: the noise held at its rate

    // the envelopes
    enum Stage { idle, attackStage, decayStage, sustainStage, releaseStage };
    Stage vcaStage = idle;
    float vcaEnv = 0.0f;
    enum CStage { cIdle, cDelay, cAttack, cDecay };
    CStage ctlStage = cIdle;
    float ctlEnv = 0.0f, ctlTime = 0.0f;
    void trigger();

    // the filter, its input's interpolation, the decimator after it
    Filter filter;
    float lastIn = 0.0f;
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    std::array<Biquad, 2> decimator;
    float dcIn = 0.0f, dcOut = 0.0f, levelSmooth = 0.0f;

    StepSeq seq;
    std::array<float, controlCount> modOff{};   ///< what the sequencer's pages add to the knobs this block
    bool seqGate = false;                       ///< the sequencer's gate, last frame

    std::atomic<bool> gateLed{false};
    std::atomic<float> lfoLed{0.0f};
};
