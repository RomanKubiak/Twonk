#pragma once

#include "ACID/SovietParts.hpp"
#include "NOTES/StepSeq.hpp"

/// @file Laika.hpp
/// @brief The Laika: an ARP Odyssey's sections built from the PIF's Soviet parts.

/// @brief The Laika (the ACID page's, beside the PIF): two oscillators, LFO, sample and hold, ring
///        modulator, noise, mixer, low- and high-pass filters, amplifier, ADSR and AR.
///
/// An imagined instrument; each section as the parts would make it:
/// - the VCOs: KT315 exponential pairs into a capacitor a KT315 shorts - so the saw is bowed by the
///   transistor's finite output resistance, the reset's 2 us flattens the highest notes, and with
///   no oven the two drift a few cents against each other;
/// - the ring modulator, a K561LP2 exclusive-or of the two pulses;
/// - the noise, a KT315 base-emitter junction in breakdown; S/H, a KP303 switch and a capacitor
///   that droops, its OUTPUT LAG after it;
/// - the filter, a ladder of KT315 pairs: their saturation, their mismatch (even harmonics) and
///   5 % capacitors; its resonance, through a KT3107 stage, limits softly and oscillates at the top;
/// - the VCA, a KT315 differential pair: it saturates, and its offset thumps a little;
/// - the envelopes, capacitors charged through KT3107s.
///
/// With DUO on, two keys held play one oscillator each, as the Odyssey's do; the step sequencer is
/// duophonic the same way: a page on PITCH 1 plays VCO 1 (and VCO 2, unless another page has it),
/// a page on PITCH 2 plays VCO 2 - as it starts, A and B, with C on the filter.
class Laika {
public:
    /// @brief The panel's controls (a knob 0..1, a switch its position), then the step sequencer's.
    enum Control : int {
        v1Coarse, v1Fine, v1Fm1, v1Fm1Src, v1Fm2, v1Fm2Src, v1Pw, v1Pwm, v1PwmSrc, v1Kbd,
        v2Coarse, v2Fine, v2Fm1, v2Fm1Src, v2Fm2, v2Fm2Src, v2Pw, v2Pwm, v2PwmSrc, v2Sync,
        lfoFreq, glide, octave, duo,
        shA, shASrc, shB, shBSrc, shLag, shTrig,
        mixNoise, mixNoiseSrc, mix1, mix1Src, mix2, mix2Src, colour,
        vcfFreq, vcfRes, vcfKbd, vcfKbdSrc, vcfMod, vcfModSrc, vcfEnv, vcfEnvSrc,
        hpfFreq, vcaGain, vcaEnv, vcaSrc,
        arA, arR, arTrig, adsrA, adsrD, adsrS, adsrR, adsrTrig,
        volume, noise,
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
    /// @brief What position @p d of that switch goes to: -1 OFF, -2 PITCH 1 (VCO 1), -3 PITCH 2 (VCO 2), else a control.
    static int sqDestControl(int d);
    /// @brief A control: its key in the parameters' ids, its name, its positions (0: a knob, 0..1) and its default.
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);   ///< of control @p c, clamped into the list
    static const char* positionName(int c, int position);   ///< the name of @p position of switch @p c; "" for a knob

    Laika();
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start from silence. Not while @ref render runs.
    void prepare(unsigned int sampleRate);
    /// @brief Control @p c to @p v: a knob 0..1, a switch its position. Any thread; an unknown @p c is ignored.
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    /// @brief As set, without what the sequencer adds; @p c is not checked.
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};   ///< the power: off, it plays its release out
    std::atomic<float> midiBend{0.0f};   ///< -1..1: two semitones either way

    /// @brief A MIDI note down (velocity 0: up), for the next block; how hard makes no difference.
    /// One thread only: the queue has one producer. A full queue (64) drops the event.
    void noteOn(int note, int velocity) { keys.push(velocity > 0, note); }
    void noteOff(int note) { keys.push(false, note); }   ///< from the thread of @ref noteOn
    void allNotesOff() { panic.store(true, std::memory_order_release); }   ///< any thread: at the next block every key is let go

    /// @brief Render a block, the same in both channels. Audio thread.
    /// @return false when it rests (nothing held, the envelopes run down); the block is then left as it was.
    bool render(float* left, float* right, unsigned int frames);
    /// @brief The transport, for the sequencer's TEMPO. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running) { seq.setTransport(beat, beatsPerFrame, running); }
    void sqMonitor(bool on) { seq.setMonitor(on); }   ///< @brief Being recorded (StepSeq::setMonitor). Audio thread.
    void sqReset() { seq.reset(); }   ///< back to the first step. Any thread, as the next two: taken at the next block
    void sqAdvance() { seq.advance(); }   ///< one step on
    void sqJump(int step) { seq.jump(step); }   ///< to @p step (0..15), running again if a STOP halted it
    int sqStepShown() const { return seq.stepShown(); }   ///< -1, or the step it is on
    bool sqHaltedShown() const { return seq.haltedShown(); }   ///< a STOP switch halted it
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }   ///< a key, or the sequencer, holds the gate
    float lfoShown() const { return lfoLed.load(std::memory_order_relaxed); }   ///< 0..1, its sine; 0.5 the middle

    static float lfoHz(float k) { return 0.2f * std::pow(100.0f, k); }             ///< 0.2 .. 20 Hz
    static float attackSeconds(float k) { return 0.005f * std::pow(1000.0f, k); }  ///< 5 ms .. 5 s
    static float decaySeconds(float k) { return 0.010f * std::pow(800.0f, k); }    ///< 10 ms .. 8 s
    static float cutoffHz(float k) { return 16.0f * std::pow(1000.0f, k); }        ///< 16 Hz .. 16 kHz

    /// @brief The filter on its own (public for the tests): one oversampled step, its four stages'
    ///        coefficient @p g, the feedback @p k (4 is the edge of oscillation).
    struct Ladder {
        std::array<float, 4> s{};   ///< the stages' capacitors
        float process(float x, float g, float k);   ///< @p x in; @return the fourth stage
    };

private:
    std::array<std::atomic<float>, controlCount> controls;
    StepSeq seq;
    std::array<float, controlCount> modOff{};   ///< what the sequencer's pages add to the controls this block
    float rate = 48000.0f;
    int over = 4;
    soviet::KeyQueue keys;
    std::atomic<bool> panic{false}, gateLed{false};
    std::atomic<float> lfoLed{0.0f};
    std::array<int, 16> held{};
    int heldCount = 0, lowNote = 48, highNote = 48;
    bool gate = false, seqGate = false;

    struct Vco {
        float phase = 0.0f, semis = 48.0f, drift = 0.0f;
    };
    Vco a, b;
    std::uint32_t seed = 0x3157u;
    float white();
    float p0 = 0.0f, p1 = 0.0f, p2 = 0.0f;   ///< the pink filter
    float lfoPhase = 0.0f, sampled = 0.0f, shOut = 0.0f, saw1 = 0.0f, pulse1 = 1.0f, pulse2 = 1.0f, shMix = 0.0f;
    enum Stage { idle, attack, decay };
    Stage adsrStage = idle, arStage = idle;
    float adsrEnv = 0.0f, arEnv = 0.0f, quiet = 1e9f;

    Ladder ladder;
    soviet::SetNoise setNoise;
    soviet::Decimator decimator;
    float lastIn = 0.0f, hpIn = 0.0f, hpOut = 0.0f, dcIn = 0.0f, dcOut = 0.0f, level = 0.0f;
};
