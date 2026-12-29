#pragma once

#include "ACID/SovietParts.hpp"
#include "NOTES/StepSeq.hpp"

/// @file Pif.hpp
/// @brief The PIF (Romny telephone works, USSR, 1980s): a toy transistor organ, as it was.

/// @brief The PIF: 24 keys, one note, five switches (power, VIBRATO, the registers M-1, 1-2 and
///        2-3) and two knobs (volume, tone). Nothing is added to the instrument; the core's step
///        sequencer plays its keys, and can move its switches and knobs; NOISE lets its own hum
///        and hiss, there whenever it is on, be heard.
///
/// The controls are the instrument's own. No schematic of it was found; what it does was measured
/// from a sample pack of one:
/// - the oscillator is the top register (2-3, C4 up): a pulse whose one half is fixed and whose
///   other the key sets, so it changes tone up the keyboard; two divider stages make the two below,
///   even squares, an octave apart (1-2 plays C3 up);
/// - a key starts and stops it at once, no envelope - but for the 50 ms its output takes to settle,
///   from loud or from soft, by how the dividers were left;
/// - each key is off by its own few cents, flat at the bottom and sharp at the top;
/// - its vibrato is slow (3.6 Hz), and wider up the keyboard; its speaker has no bass.
/// Estimated: which key plays of several (the highest), the knobs' ranges, and the amplifier (the
/// pifpaf reproduction's).
class Pif {
public:
    /// @brief The instrument's controls (VOLUME and TONE knobs 0..1, the rest switches), then the step sequencer's.
    enum Control : int {
        vibrato, regLow, regMid, regHigh, volume, tone, noise,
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
    /// @brief What position @p d of that switch goes to: -1 OFF, -2 PITCH, else a control.
    static int sqDestControl(int d);
    /// @brief A control: its key in the parameters' ids, its name, its positions (0: a knob, 0..1) and its default.
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);   ///< of control @p c, clamped into the list
    static const char* positionName(int c, int position);   ///< the name of @p position of switch @p c

    static constexpr int lowKey = 48, keyCount = 24;   ///< C3 up; other notes are folded into them by octaves
    static int keyOf(int note);                        ///< 0 .. 23
    static float keyHz(int key);                       ///< what a key should play in the top register
    /// @brief The TONE knob's low-pass: 350 Hz .. 20 kHz.
    static float toneHz(float k) { return 350.0f * std::pow(20000.0f / 350.0f, std::clamp(k, 0.0f, 1.0f)); }

    Pif();
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start from silence. Not while @ref render runs.
    void prepare(unsigned int sampleRate);
    /// @brief Control @p c to @p v: a knob 0..1, a switch its position. Any thread; an unknown @p c is ignored.
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    /// @brief As set, without what the sequencer adds; @p c is not checked.
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};   ///< the power: off, it plays its release out

    /// @brief A MIDI note down (velocity 0: up), for the next block; how hard makes no difference.
    /// One thread only: the queue has one producer. A full queue (64) drops the event.
    void noteOn(int note, int velocity) { keys.push(velocity > 0, note); }
    void noteOff(int note) { keys.push(false, note); }   ///< from the thread of @ref noteOn
    void allNotesOff() { panic.store(true, std::memory_order_release); }   ///< any thread: at the next block every key is let go

    /// @brief Render a block, the same in both channels. Audio thread.
    /// @return false when it rests (no key, a second silent); the block is then left as it was.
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

private:
    static constexpr int over = 4;
    std::array<std::atomic<float>, controlCount> controls;
    StepSeq seq;
    std::array<float, controlCount> modOff{};   ///< what the sequencer's pages add to the controls this block
    float rate = 48000.0f;
    soviet::KeyQueue keys;
    std::atomic<bool> panic{false}, gateLed{false};
    std::array<std::uint8_t, 128> held{};
    std::array<float, keyCount> keyTuned{};   ///< what each key does play there, found once

    bool div1 = false, div2 = false, sounding = false, vibWas = false;
    int keyNow = 0, tunedKey = -1;
    float cyclePhase = 0.0f, hzNow = 440.0f, dutyNow = 0.5f, top = 0.0f;
    float start1 = 0.0f, start2 = 0.0f, coupled = 0.0f, mixWas = 0.0f;
    float tonePole = 0.0f, couple = 0.0f, coupleIn = 0.0f;
    float lfoPhase = 0.0f, quiet = 1e9f, volNow = 0.0f;
    soviet::SetNoise setNoise;
    soviet::Decimator decimator;
    soviet::Biquad speakerLow, speakerHigh;
};
