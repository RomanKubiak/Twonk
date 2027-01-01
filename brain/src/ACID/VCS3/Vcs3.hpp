#pragma once

#include "ACID/SovietParts.hpp"
#include "NOTES/StepSeq.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

/// @file Vcs3.hpp
/// @brief The ACID page's VCS3: EMS's Voltage Controlled Studio of 1969, every source and treatment joined only by pins.

/// @brief Three oscillators, noise, a filter, a ring modulator, an envelope shaper, a spring and a stick, on a board of 16 by 16.
///
/// - The board: a row is an output, a column an input, and a pin at their crossing joins them. Nothing is joined without
///   one. What a pin carries may be a sound or a control, as the instrument has it, and every pin is summed at every sample, so
///   loops of them sing. A signal that goes round a loop is one sample (of twice the output's rate) late.
/// - Signals are in volts. Every frequency follows its control input at 0.32 V an octave.
/// - The oscillators' waves are those of the SEAM's Faust library (seam.vcs3.lib, Giuseppe Silvi), band-limited here.
/// - The filter is its diode ladder: M. Civolani and F. Fontana's equations of the circuit (DAFx 2008), four states.
/// - The keys are on row 8, INPUT CHANNEL 1: as a voltage, 0 at middle C. How hard they are struck is on row 9.
class Vcs3 {
public:
    static constexpr int rows = 16, columns = 16;   ///< of the board
    /// @brief The board's rows: what comes out.
    enum Row : int { rOsc1Sine, rOsc1Ramp, rOsc2Square, rOsc2Tri, rOsc3Square, rOsc3Tri, rNoise, rKeys, rTouch, rFilter, rTrapezoid, rSignal, rRing, rReverb, rStickX, rStickY };
    /// @brief The board's columns: signals into A to H, controls into I to P.
    enum Column : int { cMeter, cOut1, cOut2, cEnvelope, cRingA, cRingB, cReverb, cFilter, cFreq1, cFreq2, cFreq3, cDecay, cMix, cCutoff, cLevel1, cLevel2 };
    /// @brief A hole's pin: none, or one of three resistors.
    enum Pin : int { empty, white, yellow, green, pinKinds };
    static constexpr float pinGain[pinKinds] = {0.0f, 1.0f, 0.35f, 0.08f};   ///< how much of its row a pin lets through

    /// @brief The panel's controls (a knob 0..1, a switch its position), then the step sequencer's. Those before
    ///        @c volume are what a preset sets.
    enum Control : int {
        freq1, shape1, sine1, ramp1,
        freq2, shape2, square2, tri2,
        freq3, shape3, square3, tri3,
        colour, noise, keysIn, touchIn,
        ring, cutoff, response, filter,
        attack, onTime, decay, off, trapezoid, signal,
        mix, reverb, tone1, tone2, mute1, mute2,
        rangeX, rangeY, stickX, stickY, level1, pan1, pan2, level2,
        glide, octave, retrig, drift,
        pins,   // two for each row: its holes A to H, then I to P, two bits a hole
        volume = pins + rows * 2,
        bendTo, button, meterTo,
        sqKnobs,
        sqGates = sqKnobs + StepSeq::gates, sqFlows = sqKnobs + StepSeq::flows,
        sqRun = sqKnobs + StepSeq::run, sqSync, sqClock, sqWidth, sqDir, sqLength, sqTranspose, sqRange, sqQuant,
        sqDest, sqAmount = sqKnobs + StepSeq::amount, sqPage = sqKnobs + StepSeq::page,
        controlCount = sqKnobs + StepSeq::count
    };
    static int sqKnob(int page, int step) { return sqKnobs + StepSeq::knob(page, step); }   ///< the control of @p step's knob (0..15) on @p page (0..2)
    static int sqGate(int step) { return sqGates + step; }   ///< the control of its SKIP / OFF / ON switch
    static int sqFlow(int step) { return sqFlows + step; }   ///< the control of its STOP / CONT / JUMP switch
    static int sqDestCount();   ///< positions of a page's destination switch
    static int sqDestControl(int d);   ///< @brief What position @p d of that switch goes to: -1 OFF, -2 PITCH, else a control.
    /// @brief A control: its key in the parameters' ids, its name, its positions (0: a knob, 0..1) and its default.
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);   ///< of control @p c, clamped into the list
    static const char* positionName(int c, int position);   ///< the name of @p position of switch @p c
    static std::string valueText(int c, float v);   ///< @brief A knob's value as its panel writes it: "320 MS".

    /// @name The board's pins
    /// @{
    static int pinControl(int row, int column) { return pins + row * 2 + column / 8; }   ///< the control a hole is in
    static int pinOf(float value, int column) { return static_cast<int>(value + 0.5f) >> (column % 8 * 2) & 3; }   ///< the hole's @ref Pin, in that control's value
    static float withPin(float value, int column, int pin)   ///< that value with another @ref Pin in the hole
    {
        const int at = column % 8 * 2;
        return static_cast<float>((static_cast<int>(value + 0.5f) & ~(3 << at)) | pin << at);
    }
    static const char* rowName(int row);         ///< "OSC 1 SINE"
    static const char* columnName(int column);   ///< "FILTER FREQ"
    /// @}

    /// @brief A sound: its name and the controls that differ from their defaults. The board is always among them.
    struct Preset {
        const char* name;
        std::vector<std::pair<int, float>> values;   ///< a @ref Control and its value; those left out go to their defaults
    };
    static const std::vector<Preset>& presets();   ///< the first is the defaults
    static bool ofSound(int c) { return c < volume; }   ///< @brief Whether a preset sets control @p c.

    Vcs3();
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start from silence. Allocates: not while @ref render runs.
    void prepare(unsigned int sampleRate);
    /// @brief Control @p c to @p v: a knob 0..1, a switch its position. Any thread; an unknown @p c is ignored.
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }   ///< as set, without what the sequencer adds; @p c is not checked
    std::atomic<bool> on{false};   ///< the power. It sounds by itself when its pins say so, without a key
    std::atomic<float> midiBend{0.0f};   ///< -1..1: two semitones either way, or the stick's left and right

    /// @brief A MIDI note down (velocity 0: up), for the next block. One thread only. A full queue (64) drops the event.
    void noteOn(int note, int velocity)
    {
        if (velocity > 0) struck[static_cast<std::size_t>(note & 127)].store(static_cast<std::uint8_t>(velocity), std::memory_order_relaxed);
        keys.push(velocity > 0, note);
    }
    void noteOff(int note) { keys.push(false, note); }   ///< from the thread of @ref noteOn
    void allNotesOff() { panic.store(true, std::memory_order_release); }   ///< any thread: at the next block every key is let go

    /// @brief Render a block, stereo. Audio thread.
    /// @return false when it rests (off, or long silent with no key held); the block is then left as it was.
    bool render(float* left, float* right, unsigned int frames);
    /// @brief The transport, for the sequencer. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running) { seq.setTransport(beat, beatsPerFrame, running); }
    void sqMonitor(bool m) { seq.setMonitor(m); }   ///< being recorded (StepSeq::setMonitor). Audio thread
    void sqReset() { seq.reset(); }   ///< back to the first step. Any thread, as the next two: taken at the next block
    void sqAdvance() { seq.advance(); }   ///< one step on
    void sqJump(int step) { seq.jump(step); }   ///< to @p step (0..15), running again if a STOP halted it
    int sqStepShown() const { return seq.stepShown(); }   ///< -1, or the step it is on
    bool sqHaltedShown() const { return seq.haltedShown(); }   ///< a STOP switch halted it
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }   ///< a key, the button or the sequencer holds the shaper open

    /// @brief What the panel shows, besides the rows' levels (0..15).
    enum Light : int { lTrapezoid = rows, lMeter, lOut1, lOut2, lHz1, lHz2, lHz3, lCutoff, lights };
    float light(int l) const { return lamps[static_cast<std::size_t>(l)].load(std::memory_order_relaxed); }   ///< the rows and outputs in volts, the trapezoid 0..1, the rest in Hz

    /// @name What the knobs mean
    /// @{
    static float hz(float k) { return std::pow(10.0f, 4.0f * k); }           ///< oscillators 1 and 2: 1 Hz .. 10 kHz
    static float dial(float f) { return std::log10(f) * 0.25f; }             ///< the other way round
    static float hz3(float k) { return 0.05f * hz(k); }                      ///< oscillator 3: 0.05 .. 500 Hz
    static float dial3(float f) { return dial(f * 20.0f); }                  ///< the other way round
    static float cutoffHz(float k) { return 5.0f * std::exp2(11.5f * k); }   ///< 5 Hz .. 14 kHz: where it whistles
    static float attackSeconds(float k) { return 0.002f * std::pow(500.0f, k); }    ///< 2 ms .. 1 s
    static float onSeconds(float k) { return 2.5f * k * k; }                        ///< 0 .. 2.5 s
    static float decaySeconds(float k) { return 0.003f * std::pow(5000.0f, k); }    ///< 3 ms .. 15 s
    static float offSeconds(float k) { return 0.01f * std::pow(500.0f, k / 0.97f); }   ///< 10 ms .. 5 s
    static bool manual(float k) { return k > 0.97f; }                               ///< OFF at its end: it waits for a key
    static float glideSeconds(float k) { return k <= 0.005f ? 0.0f : 0.005f * std::pow(200.0f, k); }   ///< 5 ms .. 1 s
    /// @}

private:
    static constexpr int chunk = 16;             ///< output frames the knobs and the keys are looked at after
    static constexpr float octaveVolts = 0.32f;
    static float dice(std::uint32_t& s);         ///< -1..1

    /// @brief A tone control: in its middle nothing, below it the highs go, above it the lows.
    struct Tone {
        float lp = 0.0f, hp = 0.0f, gl = 1.0f, gh = 0.0f;
        void tune(float k, float rate, float floorHz);
        float run(float x)
        {
            lp += gl * (x - lp);
            hp += gh * (lp - hp);
            return lp - hp;
        }
    };
    /// @brief The diode ladder, in units of its diodes' voltage.
    struct Ladder {
        float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f, last = 0.0f;
        float run(float in, float hzNow, float k, float dt);
    };
    /// @brief One of the two springs: a line whose lows come back before its highs, and back again.
    struct Spring {
        static constexpr int stages = 16;
        std::array<std::array<float, 8>, stages> x{}, y{};
        std::vector<float> line;
        std::size_t at = 0;
        int stretch = 5, phase = 0;
        float tone = 0.0f, block = 0.0f;
        void prepare(float rate, float seconds);
        float run(float in);
    };
    /// @brief Two samples into one, with nothing folded down from over the output's range.
    struct Halve {
        std::array<float, 8> x{}, y{};
        float run(float first, float second);
    };
    struct Oscillator {
        double phase = 0.0;
        float drift = 0.0f, driftTo = 0.0f;
        int driftIn = 0;
    };
    enum Stage { waiting, rising, open, falling };

    std::array<std::atomic<float>, controlCount> controls;
    std::array<std::atomic<std::uint8_t>, 128> struck{};
    std::array<std::atomic<float>, lights> lamps{};
    StepSeq seq;
    std::array<float, controlCount> modOff{};
    soviet::KeyQueue keys;
    std::atomic<bool> panic{false}, gateLed{false};

    float rate = 48000.0f, inner = 96000.0f;   ///< the output's rate, and the board's
    int over = 2;                              ///< one by the other
    std::array<int, 16> held{};
    int heldCount = 0;
    bool gate = false, buttonWas = false;
    float pitch = 0.0f, target = 0.0f, touch = 0.0f;   ///< semitones over middle C; how hard, 0..1
    std::array<Oscillator, 3> osc;
    std::array<float, rows> v{};               ///< the rows, in volts
    Stage stage = waiting;
    float env = 0.0f, stageTime = 0.0f;
    Ladder ladder;
    Tone noiseTone, tone1Of, tone2Of;
    std::array<Spring, 2> springs;
    float springIn = 0.0f, springOut = 0.0f, springWas = 0.0f;
    Halve halveL, halveR;
    float meterNow = 0.0f, volNow = 0.0f, quiet = 0.0f;
    std::array<float, sqKnobs> knob{};         ///< the knobs, smoothed
    std::array<float, sqKnobs> asRested{};     ///< the controls while it is silent: a change wakes it
    std::uint32_t seed = 0xE351969u;
};
