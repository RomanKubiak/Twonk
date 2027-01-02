#pragma once

#include "ACID/SovietParts.hpp"
#include "NOTES/StepSeq.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// @file Mangler.hpp
/// @brief The ACID page's MANGLER: a line of arithmetic heard as sound, looped, bent and crushed.

/// @brief Bytebeat: a formula of t, the count of samples, whose low byte is the sound. The instrument of limbs/mangler, its own
///        engine (limbs/mangler/pico/src: formula, effects, distortion, stereo) with keys, an envelope and a sequencer round it.
///
/// - The formula is C's: t, p and q (the two big knobs, 0 to 255), c (0 at the left, 1 at the right), whole numbers of 32 bits.
///   It is part of the sound, kept in the controls themselves (@ref text), so a session, a preset and a MIDI lock have it. One
///   that is not a formula (yet) leaves the last one playing.
/// - Two chains, left and right: the formula or the loop taken of it, pitch shift, octaves below, shaper, filter, ring
///   modulator, compressor, decimator, crusher; then delay, width and pan.
/// - It runs at a rate of its own, 8 to 48 kHz; a key changes how fast t runs, as a tape's speed.
class Mangler {
public:
    /// @brief The panel's controls (a knob 0..1, a switch its position), then the step sequencer's. Those before
    ///        @c volume are what a preset sets.
    enum Control : int {
        p, q, rate, clock, smooth,
        speed, shift, snap, loopLength, quant, sub, subOct, subMix, fm, fmHz, fmTrack,
        shape, drive, filter, cutoff, res, track, envTo, envDecay,
        ring, ringHz, ringTrack, comp, threshold, ratio, attackMs, releaseMs, makeup, decimate, bits,
        width, haas, pan,
        attack, release, glide, octave, keysAs, restart,
        text,   // the formula, three letters in each
        volume = text + 48, loop,
        sqKnobs,
        sqGates = sqKnobs + StepSeq::gates, sqFlows = sqKnobs + StepSeq::flows,
        sqRun = sqKnobs + StepSeq::run, sqSync, sqClock, sqWidth, sqDir, sqLength, sqTranspose, sqRange, sqQuant,
        sqDest, sqAmount = sqKnobs + StepSeq::amount, sqPage = sqKnobs + StepSeq::page,
        controlCount = sqKnobs + StepSeq::count
    };
    static constexpr int textControls = volume - text, longest = textControls * 3;   ///< letters a formula may have
    enum Clock : int { asIs, tuned, tempo };   ///< t's speed: the rate as it is; middle C in tune; 4096 steps of t a beat
    static int sqKnob(int page, int step) { return sqKnobs + StepSeq::knob(page, step); }   ///< the control of @p step's knob (0..15) on @p page (0..2)
    static int sqGate(int step) { return sqGates + step; }   ///< the control of its SKIP / OFF / ON switch
    static int sqFlow(int step) { return sqFlows + step; }   ///< the control of its STOP / CONT / JUMP switch
    static int sqDestCount();   ///< positions of a page's destination switch
    static int sqDestControl(int d);   ///< @brief What position @p d of that switch goes to: -1 OFF, -2 PITCH, else a control.
    /// @brief A control: its key in the parameters' ids, its name, its positions (0: a knob, 0..1) and its default.
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);   ///< of control @p c, clamped into the list
    static const char* positionName(int c, int position);   ///< the name of @p position of switch @p c
    static std::string valueText(int c, float v);   ///< @brief A control's value as its panel writes it: "320 MS", "LP".

    /// @name The formula in the controls
    /// @{
    static constexpr std::string_view letters = " 0123456789abcdefghijklmnopqrstuvwxyz+-*/%&|^~<>=!()";   ///< what it may be written with: a letter's number is its place, from 1
    static bool writable(char c) { return letters.find(c) != std::string_view::npos; }   ///< small letters only
    static std::array<float, textControls> packed(std::string_view formula);   ///< the controls' values; what is not @ref writable is left out, what is too long cut
    /// @brief The formula in the controls' values, @p at(k) the one of text + k.
    template <class At> static std::string unpacked(At&& at)
    {
        std::string s;
        for (int k = 0; k < textControls; ++k) {
            const int v = static_cast<int>(at(k) + 0.5f);
            for (int n = 0; n < 3; ++n) {
                const int l = v >> (6 * n) & 63;
                if (l == 0 || l > static_cast<int>(letters.size())) return s;
                s += letters[static_cast<std::size_t>(l - 1)];
            }
        }
        return s;
    }
    /// @brief Is it one? @return where it stops being one, from 1, and why in @p why; 0: it is.
    static int wrong(const std::string& formula, std::string& why);
    /// @brief The formula's bytes at @p count places of t from @p from on, every @p step: for a picture. None when it is wrong.
    static std::vector<std::uint8_t> drawn(const std::string& formula, int p, int q, int c, std::uint32_t from, std::uint32_t step, int count);
    /// @}

    /// @brief A sound: its name, its formula, and the controls that differ from their defaults.
    struct Preset {
        const char* name;
        std::vector<std::pair<int, float>> values;   ///< a @ref Control and its value (the formula's too); those left out go to their defaults
    };
    static const std::vector<Preset>& presets();   ///< the first is the defaults
    static bool ofSound(int c) { return c < volume; }   ///< @brief Whether a preset sets control @p c.

    Mangler();
    ~Mangler();
    Mangler(const Mangler&) = delete;
    Mangler& operator=(const Mangler&) = delete;
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start from silence. Allocates: not while @ref render runs.
    void prepare(unsigned int sampleRate);
    /// @brief Control @p c to @p v: a knob 0..1, a switch its position. Any thread; an unknown @p c is ignored.
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }   ///< as set, without what the sequencer adds; @p c is not checked
    void setFormula(std::string_view formula);   ///< all its controls
    std::atomic<bool> on{false};   ///< the power. It sounds by itself unless KEYS are its gate
    std::atomic<float> midiBend{0.0f};   ///< -1..1: two semitones either way

    /// @brief A MIDI note down (velocity 0: up), for the next block. One thread only. A full queue (64) drops the event.
    void noteOn(int note, int velocity) { keys.push(velocity > 0, note); }
    void noteOff(int note) { keys.push(false, note); }   ///< from the thread of @ref noteOn
    void allNotesOff() { panic.store(true, std::memory_order_release); }   ///< any thread: at the next block every key is let go

    /// @brief Render a block, stereo. Audio thread.
    /// @return false when it rests (off, or no key held where keys are its gate); the block is then left as it was.
    bool render(float* left, float* right, unsigned int frames);
    /// @brief The transport, for the sequencer and the tempo. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running)
    {
        seq.setTransport(beat, beatsPerFrame, running);
        perFrame = beatsPerFrame, started = started || (running && !rolling), rolling = running;
    }
    void sqMonitor(bool m) { seq.setMonitor(m); }   ///< being recorded (StepSeq::setMonitor). Audio thread
    void sqReset() { seq.reset(); }   ///< back to the first step. Any thread, as the next two: taken at the next block
    void sqAdvance() { seq.advance(); }   ///< one step on
    void sqJump(int step) { seq.jump(step); }   ///< to @p step (0..15), running again if a STOP halted it
    int sqStepShown() const { return seq.stepShown(); }   ///< -1, or the step it is on
    bool sqHaltedShown() const { return seq.haltedShown(); }   ///< a STOP switch halted it
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }   ///< it is heard: a key, the sequencer, or DRONE

    /// @brief What the panel shows.
    enum Light : int { lLeft, lRight, lHz, lLooping, lLoopAt, lEnvelope, lights };
    float light(int l) const { return lamps[static_cast<std::size_t>(l)].load(std::memory_order_relaxed); }   ///< levels 0..1; the pitch heard, Hz or 0; 0, 1 (waiting for its beat) or 2; the loop's place, 0..1

    /// @brief What goes out, sample by sample, for the panel's tube: memory shared with the core.
    struct View {
        static constexpr unsigned size = 2048;
        std::atomic<std::uint32_t> written{0};   ///< samples ever
        std::atomic<std::uint32_t> t{0};         ///< the formula's
        std::array<std::atomic<std::int8_t>, size> left{}, right{};   ///< a ring, at the engine's rate
    };
    View* view = nullptr;   ///< where to write it, or null. Set from the audio thread; not owned

    /// @name What the controls mean
    /// @{
    static constexpr int rates = 7;
    static int rateHz(int position);   ///< 8000 .. 48000
    static int byte(float k) { return static_cast<int>(std::lround(std::min(std::max(k, 0.0f), 1.0f) * 255.0f)); }   ///< P, Q and the mixes, 0..255
    static float logHz(float k, float low, float high) { return low * std::pow(high / low, k); }
    static float cutoffHz(float k) { return logHz(k, 20.0f, 20000.0f); }
    static float driveOf(float k) { return std::pow(64.0f, k); }               ///< 1 .. 64
    static float attackSeconds(float k) { return 0.001f * std::pow(1000.0f, k); }    ///< 1 ms .. 1 s
    static float releaseSeconds(float k) { return 0.003f * std::pow(1000.0f, k); }   ///< 3 ms .. 3 s
    static float decaySeconds(float k) { return 0.02f * std::pow(200.0f, k); }       ///< 20 ms .. 4 s
    static float glideSeconds(float k) { return k <= 0.005f ? 0.0f : 0.005f * std::pow(200.0f, k); }   ///< 5 ms .. 1 s
    /// @brief How much faster than one a sample t runs at middle C, by @ref Clock, at @p hz of the engine and @p beatsPerSecond.
    static double pace(int clock, double hz, double beatsPerSecond);
    /// @}

private:
    struct Engine;   ///< the limb's own, two chains (Mangler.cpp)
    void listen();   ///< a new formula, once it stands still
    void block();    ///< the engine's next samples

    std::array<std::atomic<float>, controlCount> controls;
    std::array<std::atomic<float>, lights> lamps{};
    StepSeq seq;
    std::array<float, controlCount> modOff{};
    soviet::KeyQueue keys;
    std::atomic<bool> panic{false}, gateLed{false};
    std::unique_ptr<Engine> engine;

    float outRate = 48000.0f;
    std::array<int, 16> held{};
    int heldCount = 0;
    bool gate = false, rolling = false, started = false;
    double perFrame = 0.0;                     ///< beats
    float pitch = 0.0f, target = 0.0f;         ///< semitones from middle C
    float amp = 0.0f, env = 0.0f, volNow = 0.0f, quiet = 0.0f;
    std::array<float, textControls> heard{}, playing{};   ///< the formula's controls a block ago, and of the one that plays
    double phase = 1.0;                        ///< between two of the engine's samples
    std::array<float, 2> now{}, before{}, dcIn{}, dcOut{};
};
