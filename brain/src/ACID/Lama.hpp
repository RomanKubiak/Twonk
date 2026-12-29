#pragma once

#include "SovietParts.hpp"
#include "NOTES/StepSeq.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

/// @file Lama.hpp
/// @brief The ACID page's ACID LAMA: a singing monk, after AudioNerdz's Delay Lama of 2002, taken to an acid party.

/// @brief One voice (or a choir of up to six on the same note) that sings vowels, through an acid filter, a chorus,
///        a glitch box and an uneven stereo echo.
///
/// - The voice is formant wave functions (X. Rodet, IRCAM): each cycle of the throat starts a grain, five decaying
///   sines at the vowel's formants with a soft beginning, begun where in the sample the cycle fell. OOH, OH, AH, EH,
///   EE lie on one line that VOWEL (the pad's height, the pitch wheel) moves along.
/// - GLIDE slides at a constant rate, so an octave takes longer than a third; a note with none held before it starts
///   where it is. The keys: the last one struck sings, letting go of it returns to the one before.
/// - The acid part: a saw or a square an octave below (WAVE), and a four-stage ladder with its own decaying envelope
///   that a slid note does not start again.
/// - GLITCH cuts the sound into slices on the beat and, by chance, repeats, reverses, crushes, brakes or gates one.
class Lama {
public:
    enum Control : int {
        vowel, head, breath, throat, glide, vibDepth, vibRate, octave,
        chantDepth, chantRate, chantSync, chantShape,
        choir, detune, spread,
        attack, decay, sustain, release,
        wave, waveShape, cutoff, reso, envAmt, envDecay, drive,
        chorus, glitch, glitchRate, glitchHold,
        echo, echoTime, echoSync, echoBack,
        bendTo, padScale, padSpan, volume,
        padOn, padX,   // the pad: a finger is on it, and where along it (its height is the vowel)
        // the step sequencer (StepSeq): its controls in StepSeq's order from here
        sqKnobs,
        sqGates = sqKnobs + StepSeq::gates, sqFlows = sqKnobs + StepSeq::flows,
        sqRun = sqKnobs + StepSeq::run, sqSync, sqClock, sqWidth, sqDir, sqLength, sqTranspose, sqRange, sqQuant,
        sqDest, sqAmount = sqKnobs + StepSeq::amount, sqPage = sqKnobs + StepSeq::page,
        controlCount = sqKnobs + StepSeq::count
    };
    static int sqKnob(int page, int step) { return sqKnobs + StepSeq::knob(page, step); }
    static int sqGate(int step) { return sqGates + step; }
    static int sqFlow(int step) { return sqFlows + step; }
    /// @brief The destinations a page can take, and what position @p d is: -1 OFF, -2 PITCH, else a control.
    static int sqDestCount();
    static int sqDestControl(int d);
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);
    static const char* positionName(int c, int position);
    static std::string valueText(int c, float v);   ///< @brief A knob's value as its panel writes it: "320 ms".

    /// @brief A sound: its name and the controls that differ from their defaults.
    struct Preset {
        const char* name;
        std::vector<std::pair<int, float>> values;
    };
    static const std::vector<Preset>& presets();
    static bool ofSound(int c) { return c < volume; }   ///< @brief Whether a preset sets control @p c.

    Lama();
    void prepare(unsigned int sampleRate);
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};
    std::atomic<float> midiBend{0.0f};   ///< -1..1: the vowel, as the original's, or two semitones either way

    void noteOn(int note, int velocity) { keys.push(velocity > 0, note); }
    void noteOff(int note) { keys.push(false, note); }
    void allNotesOff() { panic.store(true, std::memory_order_release); }

    bool render(float* left, float* right, unsigned int frames);
    /// @brief The transport, for what is on the tempo. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running)
    {
        seq.setTransport(beat, beatsPerFrame, running);
        tBeat = beat, tPerFrame = beatsPerFrame, tRunning = running;
    }
    void sqMonitor(bool on) { seq.setMonitor(on); }
    void sqReset() { seq.reset(); }
    void sqAdvance() { seq.advance(); }
    void sqJump(int step) { seq.jump(step); }
    int sqStepShown() const { return seq.stepShown(); }
    bool sqHaltedShown() const { return seq.haltedShown(); }
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }
    // what its picture moves by
    float vowelShown() const { return vowelLed.load(std::memory_order_relaxed); }   ///< 0..1
    float pitchShown() const { return pitchLed.load(std::memory_order_relaxed); }   ///< a MIDI note, fractional
    float levelShown() const { return levelLed.load(std::memory_order_relaxed); }   ///< 0..1
    int glitchShown() const { return glitchLed.load(std::memory_order_relaxed); }   ///< @ref Trick

    enum Trick : int { none, repeat, reverse, crush, brake, chop, tricks };

    static constexpr int formants = 5;
    /// @brief The vowel's formants in Hz at @p v (0 OOH .. 1 EE).
    static std::array<float, formants> formantsAt(float v);
    static float cutoffHz(float k) { return 60.0f * std::pow(300.0f, k); }        ///< 60 Hz .. 18 kHz
    static float envSeconds(float k) { return 0.03f * std::pow(80.0f, k); }       ///< 30 ms .. 2.4 s
    static float timeSeconds(float k) { return k <= 0.0f ? 0.0f : 0.004f * std::pow(1000.0f, k); }   ///< 4 ms .. 4 s: ATTACK, DECAY, RELEASE
    static float glideSeconds(float k) { return k <= 0.005f ? 0.0f : k + 0.01f; } ///< an octave's, up to a second
    static float echoSeconds(float k) { return 0.03f * std::pow(33.0f, k); }      ///< 30 ms .. 1 s, the left's
    static double beatsOf(float k);                                               ///< on the tempo: 1/32 .. 1/1
    static const char* divisionName(float k);
    static float chantHz(float k) { return 0.05f * std::pow(200.0f, k); }         ///< 0.05 .. 10 Hz

private:
    static constexpr int singers = 6;
    static constexpr int ringSize = 4096;
    struct Singer {
        std::array<float, ringSize> ring{};   ///< grains to come, summed
        double phase = 1.0;                   ///< of the throat's cycle
        float drift = 0.0f, driftTo = 0.0f, vib = 0.0f, jitter = 1.0f;
        int driftIn = 0;
        std::uint32_t seed = 1;
    };
    struct Ladder {   ///< four one-poles and a feedback that saturates, at twice the rate
        std::array<float, 4> s{};
        float last = 0.0f;
        float run(float x, float g, float k)
        {
            float y = 0.0f;
            for (int o = 0; o < 2; ++o) {
                const float in = soviet::softTanh(0.5f * (o ? 2.0f * x : x + last) - k * s[3]);
                s[0] += g * (in - s[0]);
                s[1] += g * (s[0] - s[1]);
                s[2] += g * (s[1] - s[2]);
                s[3] += g * (s[2] - s[3]);
                y += s[3];
            }
            last = x;
            return 0.5f * y;
        }
    };
    static float dice(std::uint32_t& seed);   ///< 0..1
    void grain(Singer& s, unsigned at, float late, float hz, float headNow, float breathNow, float throatNow);
    void glitchBlock(float* left, float* right, unsigned int frames, float amount);
    float padNote(float x) const;             ///< the note at @p x of the pad, on its scale

    std::array<std::atomic<float>, controlCount> controls;
    StepSeq seq;
    std::array<float, controlCount> modOff{};
    float rate = 48000.0f;
    soviet::KeyQueue keys;
    std::atomic<bool> panic{false}, gateLed{false};
    std::atomic<float> vowelLed{0.0f}, pitchLed{48.0f}, levelLed{0.0f};
    std::atomic<int> glitchLed{0};
    double tBeat = 0.0, tPerFrame = 0.0, freeBeat = 0.0;
    bool tRunning = false;

    std::array<int, 16> held{};
    int heldCount = 0;
    bool gate = false;
    std::array<Singer, singers> choirs;
    unsigned ringAt = 0;
    float pitch = 48.0f, target = 48.0f, vowelNow = 0.5f, vowelTo = 0.5f, headNow = 0.5f, bendNow = 0.0f;
    std::array<float, formants> hzOf{};   ///< the vowel's now
    enum Stage { idle, rising, falling, letting } stage = idle;
    float env = 0.0f, acid = 0.0f, quiet = 1e9f, level = 0.0f;
    float chantPhase = 0.0f, chantHeld = 0.0f;
    long long chantStep = -1;
    std::uint32_t seed = 0x1A3Au;
    double wavePhase = 0.0;
    Ladder ladderL, ladderR;
    float cutNow = 1.0f, resNow = 0.0f, waveNow = 0.0f, volNow = 0.0f, driveNow = 0.0f, echoNow = 0.0f, backNow = 0.0f, chorusNow = 0.0f;
    float dcL = 0.0f, dcR = 0.0f, dcInL = 0.0f, dcInR = 0.0f;
    std::vector<float> chorL, chorR;      ///< the chorus's lines
    unsigned chorAt = 0;
    float chorPhase = 0.0f;
    std::vector<float> echoL, echoR;
    unsigned echoAt = 0;
    float tapL = 0.0f, tapR = 0.0f, toneL = 0.0f, toneR = 0.0f;
    // the glitch box
    std::vector<float> tapeL, tapeR;      ///< what went through it, the last seconds
    unsigned tapeAt = 0;
    long long slice = -1;
    int trick = none, trickLength = 0;
    unsigned trickBase = 0;
    std::array<float, 2> tapJump{};
    float jumpFall = 0.97f, crushL = 0.0f, crushR = 0.0f, brakeAt = 0.0f, brakeSpeed = 1.0f;
    int crushIn = 0, crushEvery = 8, into = 0;
    bool holdWas = false;
};
