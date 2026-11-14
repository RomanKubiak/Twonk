/// @file
/// @brief Bridges the engine into the Teensy audio library.
#pragma once

#include <Audio.h>

#include "Config.hpp"
#include "Engine.hpp"

namespace evolver {

/// The engine and the audio library have to agree about the sample rate. They
/// are set in different files - one in Config.hpp, one as a build flag - so the
/// agreement is checked here rather than assumed.
static_assert(static_cast<int>(AUDIO_SAMPLE_RATE_EXACT) == sampleRate,
              "AUDIO_SAMPLE_RATE_EXACT must match evolver::sampleRate");
static_assert(AUDIO_BLOCK_SAMPLES == audioBlock,
              "AUDIO_BLOCK_SAMPLES must match evolver::audioBlock");

/// @brief An AudioStream that renders the engine into the audio shield.
///
/// AudioStream hands out 128 frames at a time, which is exactly
/// @ref audioBlock, so nothing has to be buffered across callbacks. Blocks are
/// int16 on the Teensy side and float in the engine; the conversion is the only
/// work this class does beyond calling @ref Engine::renderBlock.
///
/// @note The hardware's converters are 24-bit and this path is 16, which is a
///       gap that matters more than it looks: the tuned feedback loop runs
///       through the converters on the real instrument, so whatever they do to
///       the signal happens once per trip around it.
class AudioAdapter : public AudioStream {
public:
    /// @brief Construct the adapter around an engine.
    /// @param engineIn the engine to render; it must outlive this object.
    explicit AudioAdapter(Engine& engineIn) : AudioStream(0, nullptr), engine(engineIn) {}

    /// @brief Render one block into the two output channels.
    /// @note Called from the audio interrupt: nothing here may allocate or block.
    void update() override;

private:
    Engine& engine;
    float left[audioBlock] = {};
    float right[audioBlock] = {};
};

}  // namespace evolver
