/// @file
/// @brief Engine-wide constants for the Evolver simulation.
#pragma once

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

/// Voices this unit contributes to the chain.
///
/// A real Evolver is one voice; a chain of them is the polyphony. This board
/// stands in for several chained units at once, so the count is how many of
/// them it pretends to be. Four is a starting point, not a measurement - what
/// the 600 MHz M7 actually carries has to be measured once the voice is real.
inline constexpr int voiceCount = 4;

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

}  // namespace evolver
