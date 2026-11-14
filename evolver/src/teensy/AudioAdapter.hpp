/// @file
/// @brief Bridges the engine into the Teensy audio library.
#pragma once

#include <OpenAudio_ArduinoLibrary.h>

#include "Config.hpp"
#include "Engine.hpp"

namespace evolver {

/// The engine and the audio library have to agree about the sample rate. The
/// float library takes it at runtime, but the stock library's codec driver
/// still reads the compile-time define when it sets the codec's own clock, so
/// both are set and both are checked.
static_assert(static_cast<int>(AUDIO_SAMPLE_RATE_EXACT) == sampleRate,
              "AUDIO_SAMPLE_RATE_EXACT must match evolver::sampleRate");

/// @brief An AudioStream_F32 that renders the engine and takes the audio input.
///
/// The float library rather than the stock one, for one reason that matters:
/// its I2S path carries 32-bit words and scales from float by 2^31, where the
/// stock library's carries 16. The Evolver's own converters are 24-bit, so a
/// 16-bit link was the one place this build threw away more than the hardware
/// does.
///
/// Two inputs and two outputs: the inputs are the external audio the Evolver
/// can process instead of, or alongside, its own oscillators.
class AudioAdapter : public AudioStream_F32 {
public:
    /// @brief Construct the adapter around an engine.
    /// @param engineIn the engine to render; it must outlive this object.
    /// @note The sample rate and block size reach the library through
    ///       @ref AudioSettings_F32 on the I2S blocks and the memory pool, not
    ///       through here.
    explicit AudioAdapter(Engine& engineIn)
        : AudioStream_F32(2, inputQueue), engine(engineIn) {}

    /// @brief Render one block, after passing on any external audio.
    /// @note Called from the audio interrupt: nothing here may allocate or block.
    void update() override;

private:
    Engine& engine;
    audio_block_f32_t* inputQueue[2] = {nullptr, nullptr};
    float silence[audioBlock] = {};
};

}  // namespace evolver
