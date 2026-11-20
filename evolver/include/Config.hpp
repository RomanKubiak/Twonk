/// @file
/// @brief Engine-wide constants for the Evolver simulation.
#pragma once

#include <cmath>
#include <cstdint>

namespace evolver {

/// Sample rate, which is the hardware's: the Evolver digitises its analog
/// section through 24-bit converters at 48 kHz, and a unit that is supposed to
/// chain with one should not be running at a different rate from it.
///
/// The Teensy audio library defaults to 44.1 kHz, so the Teensy build overrides
/// AUDIO_SAMPLE_RATE_EXACT to match. On Teensy 4 that define is guarded, so a
/// build flag is enough; AudioAdapter asserts the two agree rather than trusting
/// it, because the failure would otherwise be a quiet half-semitone of pitch
/// error and delay times that are 9% wrong.
inline constexpr int sampleRate = 48000;

/// Frames per block. AudioStream hands out 128 frames at a time, so matching it
/// means the adapter never has to buffer across callbacks.
inline constexpr int audioBlock = 128;

/// Voices in one Evolver instance.
///
/// A real (mono) Evolver is one voice, and that is what each instance is: the
/// board runs @ref instanceCount separate Evolvers, each on its own MIDI
/// channel and its own pair of inputs and outputs, rather than one pretending
/// to be a chain. Building with -D EVOLVER_VOICES=4 makes an instance a
/// four-unit chain again, as the poly chain work used it.
#ifndef EVOLVER_VOICES
#define EVOLVER_VOICES 1
#endif
inline constexpr int voiceCount = EVOLVER_VOICES;

/// Evolvers the board runs: one per audio board, each with its own PSRAM chip
/// for its delay.
inline constexpr int instanceCount = 2;

/// Samples between control-rate updates inside a block.
///
/// Envelopes, LFOs and filter coefficients move at this rate rather than per
/// sample; 128/8 = 16 updates per block is about 5.5 kHz, far above anything a
/// modulator needs.
inline constexpr int controlBlock = 8;

/// Stereo output pairs the board drives.
///
/// Two, which is what two Rev D audio shields give through the quad I2S
/// classes: four channels. A pair of 4x4 boards would raise this and nothing
/// else - the routing is written against the count, not against two.
inline constexpr int outputPairs = 2;

/// Output channels, which is the pairs in stereo.
inline constexpr int outputChannels = outputPairs * 2;

/// Stereo input pairs the board takes.
inline constexpr int inputPairs = 2;

/// Oscillators per voice: two digital (1, 2) then two analog (3, 4).
inline constexpr int oscCount = 4;

/// LFOs per voice, as the hardware has.
inline constexpr int lfoCount = 4;

/// Steps in the sequencer, which has four parallel rows against one length.
inline constexpr int seqSteps = 16;
inline constexpr int seqRows = 4;

/// @brief Clamp a sample to [-1, 1].
inline float clampUnit(float x) { return x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x); }

/// @brief @p x wrapped into [0, 1) - in one step, whatever it is.
///
/// A phase wrapped with `while (phase >= 1) phase -= 1` hangs the moment it is
/// huge or infinite (subtracting one no longer changes it), and it hangs in the
/// audio interrupt, which takes the whole board with it. This always returns,
/// and anything that is not a number starts the phase over at 0.
inline float wrapUnit(float x) {
    if (x >= 0.0f && x < 1.0f) return x;
    x -= std::floor(x);
    return (x >= 0.0f && x < 1.0f) ? x : 0.0f;
}

}  // namespace evolver
