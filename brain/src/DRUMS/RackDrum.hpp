#pragma once

#include <cstddef>
#include <cstdint>

/// @file RackDrum.hpp
/// @brief The ATTACK drum model: one sound of the Waldorf RackAttack.

/// @brief One RackAttack sound: two oscillators with FM, a mixer with ring modulation and the
///        crack modulator, a multimode filter with drive, an amplifier with pan, two envelopes and
///        two LFOs - the device's voice, played monophonically.
///
/// The settings are the device's own 0..127 values, as its sound dumps hold them (bytes 3..91 of
/// a sound, see tools/rack_kits.py), so a factory sound is reproduced by copying its numbers.
/// The bipolar amounts are 0..127 with 64 as zero.
///
/// Signal path, as in the manual:
///
///     osc 2 ---------+---------------------------------> osc 2 level (MIX 2 + its modulation) --+
///       |  FM        |                                                                          |
///       v            v                                                                          v
///     osc 1 ---> ring modulator (osc 1 x osc 2) ------------------------------------------> mixer
///       +--------------------------------------------------------> osc 1 level (MIX 1) --------^
///
///     mixer (saturates above 100 %) -> crack modulator -> filter -> drive -> amplifier (env 2) -> pan
///
/// Envelope 2 is the amplifier's envelope; VOLUME MOD adds a modulation on top of it.
/// The sample shapes (closed and open hi-hat, crash) are synthesized: the device's samples are not
/// at hand. Each is a cluster of square waves and noise, with its own decay.
///
/// What is measured, and what is a guess: the pitch scale (2 semitones a step, from C-11, 0.0079 Hz,
/// to D10, 18.7 kHz, FINE adding up to 200 cents), the cutoff scale (a semitone a step, 64 being
/// 440 Hz), the crack speed (1 Hz..5 kHz) and the drive (up to 60 dB) follow the manual. The times
/// of the envelopes and LFOs, the depth of the modulations and the FM curve are fitted to the
/// manual's examples and the factory sounds.
///
/// @note @ref hit and @ref process run on the audio thread and never allocate.
class RackDrum {
public:
    /// @brief The oscillator shapes.
    enum Shape : int { triangle, sine, square, saw, sampleHold, noise, hatClosed, hatOpen, crash, shapeCount };
    /// @brief Where an oscillator's waveform starts on a hit.
    enum Start : int { peakUp, peakDown, zero, freeRunning, startCount };
    /// @brief The modulation sources.
    enum Source : int { env1, env2, lfo1, lfo2, sourceCount };
    /// @brief The control sources (only velocity and keytrack exist here: there is no wheel or pedal).
    enum Control : int { velocity, modWheel, pressure, breath, foot, keytrack, controlCount };
    /// @brief The filter types.
    enum FilterType : int { bypass, lowPass, bandPass, highPass, notch, shelf, bell, sampleRate, filterTypeCount };
    /// @brief The LFO shapes.
    enum LfoShape : int { lfoSine, lfoTriangle, lfoSquare, lfoSaw, lfoRandom, lfoSampleHold, lfoShapeCount };
    static constexpr int syncCount = 25;  ///< LFO sync: OFF, KEY, then 8 bars down to 1/64 triplet.
    static constexpr int crackInfinite = 50;  ///< The crack length that never stops.

    /// @brief One oscillator's settings.
    struct Osc {
        int shape = sine;        ///< @ref Shape.
        int pitch = 90;          ///< 0..127: 2 semitones a step, 0 = C-11 (0.0079 Hz), 90 = C4.
        int fine = 0;            ///< 0..127: up to 200 cents more.
        int start = peakUp;      ///< @ref Start.
        int pitchMod = 64;       ///< Bipolar: pitch modulation by @ref pitchSource (100 %: 48 semitones).
        int pitchCtl = 64;       ///< Bipolar: more of it, scaled by @ref pitchControl.
        int pitchSource = env1;  ///< @ref Source.
        int pitchControl = velocity;  ///< @ref Control.
    };

    /// @brief An envelope's settings.
    struct Env {
        int attack = 0;   ///< 0..127; 0 is instant.
        int decay = 80;   ///< 0..127.
        int sustain = 0;  ///< 0..127.
        int release = 0;  ///< 0..127; 0 is the device's "ignored": no release on the key's release.
        int shape = 0;    ///< 0..127: exponential, linear, inverse exponential, cosine.
    };

    /// @brief An LFO's settings.
    struct Lfo {
        int speed = 32;         ///< 0..127.
        int shape = lfoSine;    ///< @ref LfoShape.
        int sync = 0;           ///< 0 OFF, 1 KEY, 2.. a note value at the tempo.
    };

    /// @brief A sound, in the device's ranges.
    struct Settings {
        Osc osc[2];   ///< Osc 1 and osc 2.
        int fm = 0;              ///< 0..127: osc 2 phase-modulates osc 1, up to 8 cycles.
        int fmMod = 64;          ///< Bipolar.
        int fmCtl = 64;          ///< Bipolar.
        int fmSource = env1;     ///< @ref Source.
        int fmControl = velocity;   ///< @ref Control, which scales @c fmCtl.
        int mix1 = 100;          ///< 0..127: osc 1 level.
        int mix2 = 0;            ///< 0..127: osc 2 level.
        int ring = 0;            ///< 0..127: ring modulator level.
        int osc2Mod = 64;        ///< Bipolar: osc 2 level modulation.
        int osc2Ctl = 64;        ///< Bipolar.
        int osc2Source = env1;   ///< @ref Source of @c osc2Mod.
        int osc2Control = velocity;   ///< @ref Control of @c osc2Ctl.
        int crackMix = 0;        ///< 0..127.
        int crackSpeed = 64;     ///< 0..127: 1 Hz..5 kHz.
        int crackLength = 3;     ///< 1..49 cycles, `crackInfinite`: never ends (0 counts as 1).
        int filterType = lowPass;   ///< @ref FilterType.
        int cutoff = 127;        ///< 0..127: a semitone a step, 64 = 440 Hz.
        int reso = 0;            ///< 0..127; above 113 the filter rings on by itself.
        int drive = 0;           ///< 0..127: up to 60 dB into a saturator, after the filter.
        int keytrack = 64;       ///< Filter keytrack, 64 = none, 96 = +100 %.
        int cutMod[2] = {64, 64};   ///< Bipolar: the cutoff's two modulations ...
        int cutCtl[2] = {64, 64};   ///< ... and more of each, scaled by its control.
        int cutSource[2] = {env1, lfo1};   ///< @ref Source of each.
        int cutControl[2] = {velocity, velocity};   ///< @ref Control of each.
        int volume = 100;        ///< 0..127.
        int volMod = 64;         ///< Bipolar: more amplitude modulation, over envelope 2.
        int volSource = env2;   ///< @ref Source of @c volMod.
        int pan = 64;            ///< 0 left, 64 centre, 127 right.
        int panMod = 64;   ///< Bipolar: moves the pan by @c panSource.
        int panCtl = 64;   ///< Bipolar: more of it, scaled by @c panControl.
        int panSource = lfo2;   ///< @ref Source.
        int panControl = velocity;   ///< @ref Control.
        Env env[2];   ///< The second is the amplifier's.
        Lfo lfo[2];   ///< LFO 1 and LFO 2.
        bool lfo1OneShot = false;  ///< LFO 1 runs a single cycle: a third envelope.
        int lfo2Mod = 64;          ///< Bipolar: LFO 2 speed by @ref lfo2Control.
        int lfo2Control = velocity;   ///< @ref Control.
        int transpose = 0;         ///< Semitones, -48..48.
    };

    /// @brief What the step that fires a hit changes.
    struct Hit {
        float level = 1.0f;      ///< Velocity, in [0, 1]: the output level and the VEL control source.
        float pitch = 0.0f;      ///< Pitch offset, semitones (also the KEY control source).
        float cutoff = 0.0f;     ///< Offset of the cutoff, in [-1, 1] (64 steps).
        float reso = 0.0f;       ///< Offset of the resonance, in [-1, 1] (64 steps).
        float decay = 0.0f;      ///< Offset of the envelopes' decays and releases, in [-1, 1] (32 steps).
        std::uint32_t gate = 0;  ///< Frames before the key is released.
    };

    RackDrum();

    /// @brief Set the output sample rate, while stopped.
    void setSampleRate(unsigned int rate);
    /// @brief The tempo the synced LFOs follow. Any thread.
    void setTempo(float bpm) { tempo = bpm > 1.0f ? bpm : 120.0f; }

    /// @brief Take new settings: once a block while sounding, and before a hit.
    void update(const Settings& settings);
    /// @brief Strike the sound now, with @p settings.
    void hit(const Settings& settings, const Hit& hit);
    /// @brief Add @p frames samples of the sound to @p left and @p right.
    void process(float* left, float* right, unsigned int frames);
    /// @brief Whether it still makes sound.
    bool sounding() const;

    /// @brief Frequency of an oscillator at @p pitch and @p fine, in Hz.
    static float pitchHz(float pitch, float fine);
    /// @brief An envelope's attack time at @p value, in seconds.
    static float attackSeconds(float value);
    /// @brief An envelope's decay (or release) time at @p value, in seconds.
    static float decaySeconds(float value);
    /// @brief The filter's cutoff at @p value, in Hz.
    static float cutoffHz(float value);
    /// @brief The crack modulator's speed at @p value, in Hz.
    static float crackHz(float value);
    /// @brief An LFO's speed at @p value, in Hz.
    static float lfoHz(float value);
    /// @brief An LFO sync setting (from 2) as its length in beats.
    static float syncBeats(int sync);
    /// @brief The FM depth at @p value (0..127), in cycles of osc 1's phase.
    static float fmCycles(float value);

    /// @brief How a setting reads on the screen (the kinds of @ref valueText).
    enum class Display : int { number, bipolar, percent, pitch, fine, attack, time, release, fm, cutoff, keytrack, drive, crackSpeed, crackLength, lfoSpeed, pan, semitones };
    /// @brief Write @p value as text for a setting of kind @p display.
    static void valueText(Display display, float value, char* out, std::size_t size);

private:
    struct Envelope {
        enum class Stage { idle, attack, decay, sustain, release };
        Stage stage = Stage::idle;
        float value = 0.0f;       ///< Output.
        float progress = 0.0f;    ///< Of the stage, 1 at its start, falling to 0.
        float step = 0.0f;        ///< Taken from @ref progress each frame.
        float expo = 1.0f;        ///< 10^(-3(1 - progress)): the exponential curve.
        float expoStep = 1.0f;    ///< Its factor per frame.
        float inverse = 1.0f;     ///< 10^(-3 progress): the inverse curve.
        float inverseStep = 1.0f; ///< Its factor per frame.
        float from = 1.0f;        ///< Level the stage starts at.
        float to = 0.0f;          ///< Level it falls to.
        float shape = 0.0f;       ///< 0..1.
        float attackStep = 1.0f;
        float decaySeconds = 0.1f;
        float sustain = 0.0f;
        float releaseSeconds = 0.0f;  ///< 0: no release (the device's "ignored").

        void start(float rate);
        void fall(float target, float seconds, float rate);
        float tick(bool gate, float rate);
    };

    struct LfoState {
        float phase = 0.0f;   ///< 0..1.
        float value = 0.0f;   ///< Output, -1..1.
        float held = 0.0f;    ///< S&H and random: the current value.
        float target = 0.0f;  ///< Random: where it glides.
        bool done = false;    ///< A one-shot cycle has run.
    };

    float rate = 48000.0f;
    float tempo = 120.0f;
    Settings s;
    Hit current;
    std::uint32_t gate = 0;
    bool active = false;

    Envelope env[2];
    LfoState lfo[2];

    // the oscillators
    std::uint32_t phase[2] = {0, 0};
    float inc[2] = {0.0f, 0.0f};    ///< Phase increment per frame, as 32-bit phase.
    float polarity[2] = {1.0f, 1.0f};
    float held[2] = {0.0f, 0.0f};   ///< S&H value.
    std::uint32_t lastPhase[2] = {0, 0};
    float noiseLow[2] = {0.0f, 0.0f};
    float noiseCoef[2] = {1.0f, 1.0f};
    bool noiseHigh[2] = {false, false};
    std::uint32_t metal[2][6] = {};  ///< The sample shapes' square waves.
    float metalHigh[2] = {0.0f, 0.0f};
    float metalLevel[2] = {1.0f, 1.0f};
    float metalCoef[2] = {1.0f, 1.0f};
    std::uint32_t noiseState = 0x2F6E2B1Au;

    // the levels, the crack, the filter
    float osc2Out = 0.0f;
    float crackPhase = 0.0f;
    float crackInc = 0.0f;
    int crackLeft = 0;
    float low1 = 0.0f, low2 = 0.0f;
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, damping = 2.0f, boost = 1.0f, filterG = 0.1f;
    float holdValue = 0.0f, holdPhase = 0.0f, holdInc = 1.0f;
    float driveGain = 0.0f;
    float level1 = 0.0f, level2 = 0.0f, ringLevel = 0.0f, crackMix = 0.0f;
    float fmDepth = 0.0f;
    float panLeft = 1.0f, panRight = 1.0f;
    float volGain = 0.0f, volMod = 0.0f;
    float declick = 0.0f, declickCoef = 0.0f, last = 0.0f;
    float lastLeft = 1.0f, lastRight = 1.0f;

    float white();
    float control(int which) const;
    float source(int which) const;
    void configure();
    void controlUpdate(unsigned int frames);
    float oscillator(int index, std::uint32_t offset, float dt);
    void tickLfos(unsigned int frames);
};
