#pragma once

#include <cstdint>
#include <vector>

/// @file Sample.hpp
/// @brief A mono PCM sample a @ref Sampler voice can play.

/// @brief One mono PCM sample: float frames plus the rate they were captured at.
///
/// Owned by a @ref Sampler slot (loaded on the control thread) and read by voices on the audio
/// thread, so a slot must not be reloaded while a voice is still playing it.
struct Sample {
    std::vector<float> frames;        ///< Mono PCM in [-1, 1].
    unsigned int sampleRate = 48000;  ///< Rate @ref frames were captured at, in Hz.

    /// @brief Whether the slot holds playable audio.
    bool valid() const { return !frames.empty(); }

    /// @brief Number of frames.
    std::size_t length() const { return frames.size(); }
};
