/// @file
/// @brief Bridges the Evolver instances into the Teensy audio library.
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

static_assert(instanceCount == outputPairs && instanceCount == inputPairs,
              "one stereo pair in and out per instance");

/// @brief An AudioStream_F32 that runs every Evolver instance on its own pair.
///
/// Instance @c i takes input channels 2i and 2i+1 - its audio board's line in -
/// as its external input, and renders onto output channels 2i and 2i+1, the
/// same board's line out. Two Rev D shields through the quad I2S classes make
/// that four in and four out; the float library's 32-bit link keeps more of the
/// signal than the Evolver's own 24-bit converters would lose.
class AudioAdapter : public AudioStream_F32 {
public:
    /// @brief Construct the adapter around the instances.
    /// @param engines @ref instanceCount engines; they must outlive this object.
    explicit AudioAdapter(Engine* engines)
        : AudioStream_F32(inputPairs * 2, inputQueue), engines(engines) {}

    /// @brief Render one block of every instance, after handing each its input.
    /// @note Called from the audio interrupt: nothing here may allocate or block.
    void update() override;

    /// @brief Let the instances render. Until then every block is skipped: the I2S objects
    ///        start the audio interrupt while the globals are still being built, before
    ///        setup() has given the engines their memory, and an engine run then reads
    ///        through a null delay line.
    void start() { running = true; }

    /// @brief Blocks rendered since start-up, for the heartbeat.
    std::uint32_t blocks() const { return rendered; }

    /// @brief The loudest output sample of instance @p i since the last call, then reset.
    float takePeak(int i);

    /// @brief The loudest input sample of instance @p i since the last call, then reset.
    float takeInputPeak(int i);

private:
    Engine* engines;
    audio_block_f32_t* inputQueue[inputPairs * 2] = {};
    float silence[audioBlock] = {};
    volatile bool running = false;
    volatile std::uint32_t rendered = 0;
    volatile float peak[instanceCount] = {};
    volatile float inputPeak[instanceCount] = {};
};

}  // namespace evolver
