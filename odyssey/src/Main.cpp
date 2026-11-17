/// @file
/// @brief Firmware entry point: core 1 renders audio, core 0 runs USB control.
///
/// odyssey: a multitimbral ARP-Odyssey-style synth for the Waveshare Core2350B
/// (RP2350B + 8 MB PSRAM). Audio goes out an I2S PCM5102; all control arrives
/// over USB (MIDI + optional bulk link) from the rpi3b core.
#include <cstdio>

#include "Audio.hpp"
#include "hardware/clocks.h"
#include "Board.hpp"
#include "Config.hpp"
#include "Engine.hpp"
#include "Link.hpp"
#include "Midi.hpp"
#include "Psram.hpp"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "tusb.h"

namespace {

odyssey::Engine engine;
odyssey::Audio audio;
odyssey::Midi midi;
odyssey::Link link;

/// @brief Core 1: own the PIO/DMA/IRQ and render audio forever (IRQ-driven).
void core1Audio() {
    audio.init(engine);
    while (true)
        tight_loop_contents();  // the DMA IRQ does the rendering
}

}  // namespace

int main() {
    stdio_init_all();   // UART0 on GP0/GP1 (USB is TinyUSB, not stdio)

    const std::size_t psram = odyssey::Psram::init(odyssey::board::pinPsramCs);
    std::printf("odyssey: PSRAM %u MB, %d voices @ %d Hz\n",
                static_cast<unsigned>(psram / (1024 * 1024)),
                odyssey::voiceCount, odyssey::sampleRate);

    engine.init();
    multicore_launch_core1(core1Audio);

    tusb_init();
    midi.init(engine);
    link.init(engine);

    // Prove the I2S pads are actually being driven: sample each one and see it
    // change. Separates "the firmware is silent" from "the DAC is not wired".
    // DIN only moves when the data is non-zero, so this is re-checked every tick.
    auto pinActivity = [] {
        const unsigned pins[3] = {odyssey::board::pinI2sBck, odyssey::board::pinI2sLrck,
                                  odyssey::board::pinI2sDin};
        unsigned mask = 0;
        for (int i = 0; i < 3; i++) {
            const bool first = gpio_get(pins[i]);
            for (int n = 0; n < 4000; n++)
                if (gpio_get(pins[i]) != first) { mask |= 1u << i; break; }
        }
        return mask;
    };

    // The heartbeat: a short flash of the user LED once a second, but only while the audio
    // keeps rendering - a stalled engine leaves it dark, not blinking as if all were well.
    gpio_init(odyssey::board::pinLed);
    gpio_set_dir(odyssey::board::pinLed, GPIO_OUT);
    gpio_put(odyssey::board::pinLed, false);
    std::uint32_t heartbeatBlocks = 0;
    std::uint32_t lastBeat = 0;
    bool audioAlive = false;

    std::uint32_t last = 0;
    std::uint32_t lastBlocks = 0;
    while (true) {
        tud_task();     // TinyUSB device stack
        midi.task();    // drain + dispatch USB-MIDI
        link.task();    // drain the optional bulk control link

        std::uint32_t now = to_ms_since_boot(get_absolute_time());
        if (now - lastBeat >= 1000) {          // once a second: did the audio move?
            lastBeat = now;
            const std::uint32_t blocks = engine.blocksRendered();
            audioAlive = blocks != heartbeatBlocks;
            heartbeatBlocks = blocks;
        }
        gpio_put(odyssey::board::pinLed, audioAlive && now - lastBeat < 60);   // 60 ms flash
        if (now - last >= 100) {        // 10 Hz telemetry back to the host
            last = now;
            link.sendTelemetry(engine.loadPercent(), engine.activeVoices());
            // the same numbers as MIDI CCs, for a host with no bulk driver
            midi.sendStatus(engine.loadPercent(), engine.activeVoices(),
                            static_cast<unsigned>(psram / (1024 * 1024)));
            const std::uint32_t nowBlocks = engine.blocksRendered();
            midi.sendStageLoad(engine.voicePercent(), engine.chorusPercent(),
                               engine.delayPercent(),
                               static_cast<unsigned>(clock_get_hz(clk_sys) / 2000000u),
                               nowBlocks - lastBlocks);
            lastBlocks = nowBlocks;
            midi.sendPins(pinActivity());
            midi.sendPeak(engine.outputPeak());
        }
    }
}
