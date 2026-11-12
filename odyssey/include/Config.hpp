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
/// The RP2350B at 150 MHz comfortably runs 4; drop to 2 for heavy patches.
inline constexpr int voiceCount = 4;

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
