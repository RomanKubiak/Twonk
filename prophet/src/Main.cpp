// SPDX-License-Identifier: GPL-3.0-or-later
/// @file
/// @brief prophet: a Sequential Prophet VS for groovecan, on a Pimoroni Pico Plus 2 with a
/// PCM5102. upstream's provs engine (PicoVintageSynthCollection's PicoFaceVS) played over
/// USB-MIDI; no panel - the core and its Ctrlr panel are the panel.
///
/// One loop on core 0, as upstream runs it: USB, MIDI into the controller, the controller's
/// housekeeping, and rendering into whatever blocks of the audio ring are free. Nothing touches
/// the engine from anywhere else.
#include <cstdio>

#include "Audio.hpp"
#include "Board.hpp"
#include "Clock.hpp"
#include "Config.hpp"
#include "Controller.hpp"
#include "Flash.hpp"
#include "MidiParser.hpp"
#include "UsbMidi.hpp"
#include "pico/stdlib.h"
#include "provs/engine.h"
#include "tusb.h"
#include "vs_banks.h"          // generated: the .syx files in roms/, or empty
#include "vs_store.h"

namespace {

provs::Engine engine;
vs::Store store;
prophet::Audio audio;

void render(float* out, int frames) { engine.render(out, frames); }
void flashBegin() { audio.quiet(); }
void flashEnd() { audio.resume(); }

const prophet::ControllerHooks hooks{flashBegin, flashEnd, prophet::flash::loadSettings,
                                     prophet::flash::saveSettings};
prophet::Controller controller(engine, store, hooks);
prophet::MidiParser parser(controller);

}  // namespace

int main() {
    const prophet::clock::Report clk = prophet::clock::init();   // before anything takes a clock
    stdio_init_all();                                             // UART0 on GP0/GP1
    std::printf("prophet: clk_sys %lu Hz, flash %s timing %08lx (boot %08lx)%s\n",
                static_cast<unsigned long>(clk.sysHz), clk.quad ? "quad" : "not quad",
                static_cast<unsigned long>(clk.timing), static_cast<unsigned long>(clk.bootTiming),
                clk.verified ? "" : " UNVERIFIED");

    gpio_init(prophet::board::pinLed);
    gpio_set_dir(prophet::board::pinLed, GPIO_OUT);

    engine.init(static_cast<double>(prophet::sampleRate));
    controller.init(kVsEmbeddedBanks, kVsEmbeddedBankSize);
    std::printf("prophet: %d VS programs, %d Pro VS Mini patches, program %u\n",
                provs::Engine::presetCount(), provs::Engine::pvmPatchCount(),
                static_cast<unsigned>(controller.program()));

    tusb_init();
    audio.init(render);

    std::uint32_t lastReport = 0, lastNote = 0, lastBeat = 0, beatBlocks = 0;
    bool alive = false;
    while (true) {
        tud_task();
        prophet::usbmidi::task(parser);
        const std::uint32_t now = to_ms_since_boot(get_absolute_time());
        if (controller.poll(now)) lastNote = now;
        audio.fill();

        // LED: a short flash a second while the audio runs, held on for a moment after a note
        if (now - lastBeat >= 1000) {
            lastBeat = now;
            alive = audio.blocks() != beatBlocks;
            beatBlocks = audio.blocks();
        }
        gpio_put(prophet::board::pinLed, (alive && now - lastBeat < 60) || now - lastNote < 80);

        if (now - lastReport >= 5000) {
            lastReport = now;
            std::printf("prophet: load %.0f%% peak %.0f%%, voices %d, underruns %lu\n",
                        static_cast<double>(audio.load()), static_cast<double>(audio.peakLoad()),
                        engine.activeVoices(), static_cast<unsigned long>(audio.underruns()));
        }
    }
}
