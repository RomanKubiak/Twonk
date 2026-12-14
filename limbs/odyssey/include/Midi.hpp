/// @file
/// @brief USB-MIDI transport: drains USB-MIDI packets and drives the engine.
#pragma once

#include <cstddef>
#include <cstdint>

#include "Proto.hpp"

namespace odyssey {

class Engine;

/// @brief Parses incoming USB-MIDI packets (notes, CC, pitch-bend, real-time
/// clock) and dispatches them to the engine. Call @ref task from the main loop
/// after tud_task().
class Midi {
public:
    /// @brief Bind to the engine to dispatch into.
    /// @param engine the engine (kept by reference).
    void init(Engine& engine) { this->engine = &engine; }

    /// @brief Drain and dispatch any queued USB-MIDI packets.
    void task();

    /// @brief Feed one raw MIDI byte stream fragment of SysEx. Exposed for tests.
    /// @param byte the next byte of the stream.
    void sysexByte(std::uint8_t byte);

    /// @brief Send the status heartbeat as CCs on @ref statusChannel.
    ///
    /// The only way to see inside the synth without a vendor-bulk driver on the
    /// host (debug stdio goes to a UART nothing is attached to), so the core -
    /// or just `amidi -d` - can watch the load and know the engine is running.
    /// @param loadPercent engine DSP load, 0..100.
    /// @param activeVoices voices sounding.
    /// @param psramMb detected PSRAM in Mbyte (0 = none, delay disabled).
    void sendStatus(unsigned loadPercent, unsigned activeVoices, unsigned psramMb);

    /// @brief Send the per-stage load breakdown as CCs on @ref statusChannel.
    /// @param voicePercent share of real time the voices took.
    /// @param chorusPercent share the chorus took.
    /// @param delayPercent share the BBD delay took.
    /// @param halfClockMhz clk_sys in MHz halved, so it fits a 7-bit CC.
    /// @param blocksPer100ms blocks rendered in the last 100 ms (75 at 48 kHz).
    void sendStageLoad(unsigned voicePercent, unsigned chorusPercent, unsigned delayPercent,
                       unsigned halfClockMhz, unsigned blocksPer100ms);

    /// @brief Report which I2S pads were seen toggling (bit 0 BCK, 1 LRCK, 2 DIN).
    void sendPins(unsigned mask);

    /// @brief Report the last block's output peak, 0..1, as a 0..127 CC.
    void sendPeak(float peak);

    static constexpr unsigned statusChannel = 15;  ///< MIDI channel 16, kept clear of the voices.
    static constexpr unsigned ccLoad = 20;         ///< DSP load, 0..100.
    static constexpr unsigned ccVoices = 21;       ///< voices sounding.
    static constexpr unsigned ccPsram = 22;        ///< PSRAM in Mbyte.
    static constexpr unsigned ccClock = 23;        ///< clk_sys in MHz, halved.
    static constexpr unsigned ccVoiceLoad = 24;    ///< load share of the voices.
    static constexpr unsigned ccChorusLoad = 25;   ///< load share of the chorus.
    static constexpr unsigned ccDelayLoad = 26;    ///< load share of the BBD delay.
    static constexpr unsigned ccPins = 28;         ///< I2S pads seen toggling, as a bit mask.
    static constexpr unsigned ccDelayTime = 31;    ///< in: BBD delay time, 0..127 over its range.
    static constexpr unsigned ccTestTone = 30;     ///< in: 1 kHz test tone level, 0 = off.
    static constexpr unsigned ccPeak = 29;         ///< output peak of the last block, 0..127.
    static constexpr unsigned ccBlockRate = 27;    ///< blocks rendered per 100 ms (75 at 48 kHz).

private:
    /// Accumulates a SysEx message across USB packets, which carry at most
    /// three data bytes each. Anything longer than a known message is dropped.
    std::uint8_t sysex[sysexSetLength]{};
    std::size_t sysexHave = 0;
    bool inSysex = false;

    Engine* engine = nullptr;
};

}  // namespace odyssey
