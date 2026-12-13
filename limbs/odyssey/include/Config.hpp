/// @file
/// @brief Engine-wide constants and small shared helpers.
#pragma once

#include <cstdint>

namespace odyssey {

/// Sample rate of the whole engine (matches the PCM5102 and the sample packs).
inline constexpr int sampleRate = 48000;

/// Frames rendered per block from the I2S DMA IRQ (~1.33 ms of latency).
inline constexpr int audioBlock = 64;

/// Number of independent, monophonic voices, each on its own MIDI channel.
///
/// Two: the most the instrument is played with (the core's CTRLR page allows two ODDY
/// instances, brain/ctrlr6/oddy maxInstances). The chip will carry four, but at four the
/// voices alone are 78% of real time and the chorus and delay take it to 93%; three
/// left about a fifth free; two leave room to make each sound better. Every voice is
/// duophonic anyway.
inline constexpr int voiceCount = 2;

/// Samples between control-rate updates inside a block.
///
/// Modulation, pitch and filter coefficients are recomputed every this many
/// samples rather than every sample; at 48 kHz that is a 3 kHz control rate,
/// which is far above anything an LFO or envelope needs and keeps the
/// per-sample loop down to the oscillators, filter and VCA.
#ifndef ODYSSEY_CONTROL_BLOCK
#define ODYSSEY_CONTROL_BLOCK 16
#endif
inline constexpr int controlBlock = ODYSSEY_CONTROL_BLOCK;

/// Modulation-matrix slots per voice.
inline constexpr int modSlots = 8;

/// @brief Output bus a voice is routed to.
enum class OutRoute : std::uint8_t { left = 0, right = 1, stereo = 2 };

/// @brief Clamp a sample to [-1, 1].
/// @param x input sample.
/// @return the clamped value.
inline float clampUnit(float x) {
    return x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x);
}

}  // namespace odyssey
