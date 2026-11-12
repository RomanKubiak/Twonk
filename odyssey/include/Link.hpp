/// @file
/// @brief Optional low-latency control link over the USB vendor bulk interface.
#pragma once

#include <cstdint>

namespace odyssey {

class Engine;

/// @brief Reads packed @ref LinkSet frames from the vendor bulk endpoint for
/// audio-rate modulation, and sends telemetry back. Optional: if the host never
/// opens the vendor interface the synth runs fully on USB-MIDI. Call @ref task
/// from the main loop after tud_task().
class Link {
public:
    /// @brief Bind to the engine to apply parameter frames to.
    /// @param engine the engine (kept by reference).
    void init(Engine& engine) { this->engine = &engine; }

    /// @brief Drain and apply any queued @ref LinkSet frames.
    void task();

    /// @brief Send a small status frame back to the host.
    /// @param loadPercent engine DSP load, 0..100.
    /// @param activeVoices voices sounding.
    void sendTelemetry(std::uint32_t loadPercent, std::uint32_t activeVoices);

private:
    Engine* engine = nullptr;
    std::uint8_t acc[64]{};     ///< partial-frame accumulator
    std::uint32_t have = 0;
};

}  // namespace odyssey
