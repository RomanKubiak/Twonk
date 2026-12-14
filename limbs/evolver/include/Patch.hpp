/// @file
/// @brief The decoded form of a program: what the engine reads per sample.
#pragma once

#include "Config.hpp"
#include "DelayLines.hpp"
#include "Distortion.hpp"
#include "Highpass.hpp"
#include "ExternalInput.hpp"
#include "Mod.hpp"

#include <cstdint>

namespace evolver {

/// @brief Shape of an analog oscillator (1 and 2).
///
/// The hardware's shape parameter runs 0 - 102: three named waves, then a
/// pulse whose width is the rest of the range.
enum class AnalogWave : std::uint8_t { sawtooth = 0, triangle, sawTriangle, pulse };

/// @brief What a digital oscillator (3 and 4) reads.
///
/// The hardware has one answer; this engine offers two, because they are
/// genuinely different instruments rather than two settings of one. See
/// @ref PpgTable.
enum class DigitalMode : std::uint8_t {
    vsShape = 0,    ///< one of the 128 Prophet VS waveshapes, as the Evolver has
    ppgSweep,       ///< a position swept through a PPG-style table
    ppgStepped,     ///< the same, stepping between waves rather than blending
};

/// @brief Shape of an LFO.
enum class LfoWave : std::uint8_t { triangle = 0, reverseSaw, sawtooth, pulse, random };

/// @brief How many poles the lowpass runs with.
///
/// Two poles is twelve decibels an octave and cannot self-oscillate, because
/// two cascaded sections never reach the half turn of phase the loop needs.
/// Four is twenty-four, and does.
enum class FilterPoles : std::uint8_t { twelveDb = 0, twentyFourDb };

/// @brief One oscillator.
///
/// All four share frequency, tuning, level and glide; the rest is whichever
/// half of the instrument this one belongs to. Oscillators 1 and 2 are analog
/// and hardwired to the left and right channels; 3 and 4 are digital and
/// hardwired the same way, which is what makes the Evolver stereo from the
/// oscillators down rather than at the end.
struct OscPatch {
    float semitone = 36.0f;     ///< 0 - 120 from the hardware, as semitones
    float fine = 0.0f;          ///< -50 .. +50 cents
    float level = 0.0f;         ///< 0..1
    float glide = 0.0f;         ///< seconds: the time constant of its slide to a new note (0: none)
    bool glideFingered = false; ///< 101 - 199: slide only between notes played legato
    bool keyOff = false;        ///< 200: this oscillator does not follow the keys

    AnalogWave wave = AnalogWave::sawtooth;  ///< oscillators 1 and 2
    float pulseWidth = 0.5f;    ///< oscillators 1 and 2, pulse only
    bool sync = false;          ///< oscillator 1 only: reset by oscillator 2

    std::uint8_t shape = 0;     ///< oscillators 3 and 4 in @ref DigitalMode::vsShape
    int shapeMod = 0;           ///< Shape Mod (74 / 78): 0 off, 1 - 4 the sequence that moves the shape
    DigitalMode mode = DigitalMode::vsShape;
    std::uint8_t table = 0;     ///< PPG modes: which wavetable
    float wavePosition = 0.0f;  ///< PPG modes: 0..1 across that table's waves
    float fmAmount = 0.0f;      ///< octaves the other digital oscillator's full swing moves this one
    float ringAmount = 0.0f;    ///< the product of the other digital oscillator added, x this
    float ringCarrier = 1.0f;   ///< what is left of the oscillator itself under ring modulation
    float ringStep = 0.0f;      ///< Ring Mod as set, 0 - 100 (the matrix adds steps to it)
};

/// @brief A delay-decay envelope with the four familiar stages.
struct EnvPatch {
    float delay = 0.0f;         ///< seconds before the attack starts
    float attack = 0.002f;      ///< seconds: the whole rise, a straight ramp
    float decay = 0.2f;         ///< seconds: the time constant of its fall towards sustain
    float sustain = 0.7f;       ///< 0..1
    float release = 0.2f;       ///< seconds: the time constant of its fall to silence
    float amount = 1.0f;        ///< how far it moves its destination, -1..1
    float velocity = 0.0f;      ///< how much velocity scales @ref amount
    bool linear = false;        ///< Exp/Lin Env (88): straight decay and release instead of curved
    /// The stages' 0 - 110 steps the times came from, which the attack / decay / release
    /// destinations add to (-1: not set from a program, the time is left as it is)
    float attackStep = -1.0f, decayStep = -1.0f, releaseStep = -1.0f;
};

/// @brief One LFO, with the routing the hardware builds in for it.
struct LfoPatch {
    float rateHz = 1.0f;
    LfoWave wave = LfoWave::triangle;
    bool synced = false;        ///< locked to the clock rather than free
    float cyclesPerStep = 0.0f; ///< synced: cycles each sequencer step (1/32 ... 16)
    bool keySync = false;       ///< amount over 100: the LFO starts over at each note
    float step = 50.0f;         ///< Frequency as set (free), 0 - 150: the matrix adds steps to it
    float amountStep = 0.0f;    ///< Amount as set, 0 - 100: the matrix adds steps to it
    FixedRoute route;           ///< its own amount and destination
};

/// @brief The stereo filter pair.
struct FilterPatch {
    float semitone = 100.0f;    ///< lowpass cutoff in semitone steps
    float resonance = 0.0f;     ///< 0..1
    float keyAmount = 0.0f;     ///< 0..1 keyboard tracking
    float envAmount = 0.0f;     ///< -1..1 from the filter envelope
    float split = 0.0f;         ///< -1..1 separation between left and right
    FilterPoles poles = FilterPoles::twentyFourDb;

    float highpassSemitone = 0.0f;  ///< two-pole highpass, 0 = out of the way
    /// Where the highpass sits, which the hardware folds into its one control
    /// the same way it does for the distortion.
    DistortionPlace highpassPlace = DistortionPlace::beforeFilter;
};

/// @brief The tuned feedback loop around the filters.
struct FeedbackPatch {
    float semitone = 0.0f;      ///< 0 - 43, F0 to C4
    float amount = 0.0f;        ///< 0..1
    bool grunge = false;        ///< nastier at high levels, nothing at low ones
};

/// @brief One tap of the delay.
struct DelayTap {
    float timeSeconds = 0.2f;
    int syncSetting = 0;        ///< Time 151 - 166 (synced to the program's steps), else 0
    float level = 0.0f;         ///< 0..1
};

/// @brief The delay as a whole.
struct DelayPatch {
    DelayTap tap[delayTapCount];
    float feedbackToDelay = 0.0f;   ///< summed taps back to the line's input
    float feedbackToFilter = 0.0f;  ///< summed taps back to the filter input
};

/// @brief The external audio input.
struct InputPatch {
    float volume = 0.0f;        ///< 0..1
    InputMode mode = InputMode::stereo;
    int hack = 0;               ///< 0 - 14
};

/// @brief Everything one voice needs.
struct Patch {
    OscPatch osc[oscCount];
    float noiseLevel = 0.0f;    ///< 0..1
    /// How far the oscillators are allowed to wander, 0 - 5 as the hardware
    /// counts it. The manual is blunt that the real ones do not drift at all,
    /// so this is deliberate untidiness rather than a flaw being reproduced.
    float slop = 0.0f;

    FilterPatch filter;
    FeedbackPatch feedback;
    DelayPatch delay;
    InputPatch input;

    EnvPatch filterEnv;
    EnvPatch vcaEnv;
    EnvPatch env3;
    FixedRoute env3Route;       ///< envelope 3 has no job of its own
    FixedRoute seqRoute[4];     ///< Seq 1 - 4 Destination: each row straight to its destination
    LfoPatch lfo[lfoCount];
    ModSlot mod[modSlots];      ///< the four general-purpose slots
    /// The seven routes with a fixed source (program parameters 114 - 127): input peak, input
    /// envelope follower, velocity, mod wheel, pressure, breath, foot - each its amount and
    /// destination.
    ModSlot controllerRoute[7];
    float bendRange = 2.0f;     ///< Pitch Wheel Range, semitones each way
    float audioMod = 0.0f;      ///< Filter Audio Mod (82): osc 1 into the left cutoff, osc 2 the right, 0..1

    float vcaLevel = 0.8f;      ///< 0..1: VCA Env Amount, how far the envelope opens the amplifier
    float vcaBase = 0.0f;       ///< 0..1: VCA Level, where the amplifier sits with no envelope (a drone)
    float pan = 0.0f;           ///< -1 left .. +1 right
    float programVolume = 0.8f; ///< 0..1
    int tempo = 120;            ///< Program Tempo, BPM: what synced LFOs count steps by
    int clockDivide = 6;        ///< Program Clock Divide: a step's length (6: a sixteenth)

    float distortion = 0.0f;    ///< 0..1
    DistortionPlace distortionPlace = DistortionPlace::afterAmplifier;
    int outputHack = 0;         ///< 0 - 14
    /// Key Off / Transpose: 0 the oscillators ignore the key (each plays its own frequency as a
    /// note number), 1 - 73 the key moved -36 .. +36 semitones (37: as played).
    int keyTranspose = 37;
    /// Output Pan 0 - 6: St1 (left channel fully left, right fully right), St2, St3, mono,
    /// then the same reversed.
    int outputPan = 0;
};

}  // namespace evolver
