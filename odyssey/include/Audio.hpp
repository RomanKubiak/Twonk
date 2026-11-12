/// @file
/// @brief I2S output stage: PIO master + ping-pong DMA feeding the engine.
#pragma once

#include <cstdint>

#include "Config.hpp"

namespace odyssey {

class Engine;

/// @brief Drives the PCM5102 over I2S, rendering @ref audioBlock frames per DMA
/// IRQ by calling Engine::renderBlock. 16-bit samples in 32-bit I2S slots at
/// @ref sampleRate.
///
/// @note Construct and @ref init this on the core that should service the audio
/// IRQ (core 1 in this firmware).
class Audio {
public:
    /// @brief Set up PIO + DMA + IRQ and start the stream.
    /// @param engine the engine to render from (kept by reference).
    void init(Engine& engine);

private:
    static void dmaIrqTrampoline();
    void dmaIrq();
    void render(int bank);

    Engine* engine = nullptr;
    /// Two 32-bit words per frame (left then right), each holding the 16-bit
    /// sample in its top half; see src/i2s.pio.
    std::uint32_t buf[2][audioBlock * 2]{};
    int dmaCh[2]{};
    unsigned sm = 0;
    float renderLeft[audioBlock]{};
    float renderRight[audioBlock]{};

    static Audio* instance;     ///< for the C IRQ trampoline
};

}  // namespace odyssey
