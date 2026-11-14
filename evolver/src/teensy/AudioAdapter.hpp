/// @file
/// @brief Bridges the engine into the Teensy audio library.
#pragma once

#include <Audio.h>

#include "Config.hpp"
#include "Engine.hpp"

namespace evolver {

/// @brief An AudioStream that renders the engine into the audio shield.
///
/// AudioStream hands out 128 frames at a time, which is exactly
/// @ref audioBlock, so nothing has to be buffered across callbacks. Blocks are
/// int16 on the Teensy side and float in the engine; the conversion is the only
/// work this class does beyond calling @ref Engine::renderBlock.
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
