// SPDX-License-Identifier: GPL-3.0-or-later
/// @file
/// @brief prophet: a Sequential Prophet VS for twonk, on a Waveshare RP2350-Touch-LCD-2.8
/// (or a Pimoroni Pico Plus 2 with a PCM5102). upstream's provs engine (PicoVintageSynthCollection's
/// PicoFaceVS) played over USB-MIDI, edited from the core's Ctrlr panel and, on the Waveshare
/// board, from its touch screen.
///
/// One loop on core 0, as upstream runs it: USB, MIDI into the controller, the controller's
/// housekeeping, and rendering into whatever blocks of the audio ring are free. Nothing touches
/// the engine from anywhere else: the touch panel (core 1, src/Panel.cpp) only sends MIDI,
/// which this loop plays, and reads a copy of the state this loop publishes.
#include <cstdio>
#include <cstring>

#include "Audio.hpp"
#include "Board.hpp"
#include "Clock.hpp"
#include "Config.hpp"
#include "Controller.hpp"
#include "Flash.hpp"
#include "MidiParser.hpp"
#include "Panel.hpp"
#include "UsbMidi.hpp"
#include "pico/stdlib.h"
#include "provs/engine.h"
#include "tusb.h"
#include "vs_banks.h"          // generated: the .syx files in roms/, or empty
#include "vs_store.h"

namespace prophet::panel {
volatile std::uint32_t midiClock = 0;
volatile bool midiRunning = false;
}  // namespace prophet::panel

namespace {

provs::Engine engine;
vs::Store store;
prophet::Audio audio;

void render(float* out, int frames) { engine.render(out, frames); }
void flashBegin() {
    audio.quiet();
#if PROPHET_HAS_PANEL
    prophet::panel::pause();    // core 1 runs from flash
#endif
}
void flashEnd() {
#if PROPHET_HAS_PANEL
    prophet::panel::resume();
#endif
    audio.resume();
}

const prophet::ControllerHooks hooks{flashBegin, flashEnd, prophet::flash::loadSettings,
                                     prophet::flash::saveSettings};
prophet::Controller controller(engine, store, hooks);

/// The core's MIDI on its way to the controller, with the clock counted for the panel's
/// joystick recorder.
class Tap final : public prophet::MidiSink {
public:
    explicit Tap(prophet::MidiSink& to) : to(to) {}
    void noteOn(std::uint8_t c, std::uint8_t n, std::uint8_t v) override { to.noteOn(c, n, v); }
    void noteOff(std::uint8_t c, std::uint8_t n) override { to.noteOff(c, n); }
    void controlChange(std::uint8_t c, std::uint8_t cc, std::uint8_t v) override { to.controlChange(c, cc, v); }
    void programChange(std::uint8_t c, std::uint8_t p) override { to.programChange(c, p); }
    void pressure(std::uint8_t c, std::uint8_t v) override { to.pressure(c, v); }
    void pitchBend(std::uint8_t c, std::int16_t b) override { to.pitchBend(c, b); }
    void realtime(std::uint8_t s) override {
        switch (s) {
        case 0xF8: prophet::panel::midiClock = prophet::panel::midiClock + 1; break;
        case 0xFA: prophet::panel::midiClock = 0; prophet::panel::midiRunning = true; break;
        case 0xFB: prophet::panel::midiRunning = true; break;
        case 0xFC: prophet::panel::midiRunning = false; break;
        }
        to.realtime(s);
    }
    void sysEx(const std::uint8_t* d, std::size_t n) override { to.sysEx(d, n); }

private:
    prophet::MidiSink& to;
};
Tap tap(controller);
prophet::MidiParser parser(tap);
#if PROPHET_HAS_PANEL
prophet::MidiParser panelParser(controller);   // the touch panel's messages, kept apart

void publishPanel(std::uint32_t now) {
    prophet::panel::State s;
    const prophet::Settings& set = controller.settings();
    s.bank = set.bank;
    s.program = set.program;
    if (set.bank == prophet::Controller::bankVs) {
        s.count = static_cast<std::uint16_t>(provs::Engine::presetCount());
        char n[9];
        provs::Engine::presetName(set.program, n);
        std::snprintf(s.name, sizeof s.name, "%s", n);
    } else {
        s.count = static_cast<std::uint16_t>(provs::Engine::pvmPatchCount());
        const char* n = provs::Engine::pvmPatchName(set.program);
        std::snprintf(s.name, sizeof s.name, "%s", n ? n : "");
    }
    s.edited = controller.edited();
    std::memcpy(s.fields, controller.editBuffer(), sizeof s.fields);
    s.voices = static_cast<std::uint8_t>(engine.activeVoices());
    s.load = static_cast<std::uint8_t>(audio.load() > 255.f ? 255.f : audio.load());
    s.peak = static_cast<std::uint8_t>(audio.peakLoad() > 255.f ? 255.f : audio.peakLoad());
    s.underruns = audio.underruns();
    s.joyX = set.joyX;
    s.joyY = set.joyY;
    s.channel = set.rightChannel;
    s.usb = tud_mounted();
    (void)now;
    prophet::panel::publish(s);
}
#endif

}  // namespace

int main() {
    const prophet::clock::Report clk = prophet::clock::init();   // before anything takes a clock
    stdio_init_all();                                             // UART0 on GP0/GP1
    std::printf("prophet: clk_sys %lu Hz, flash %s timing %08lx (boot %08lx)%s\n",
                static_cast<unsigned long>(clk.sysHz), clk.quad ? "quad" : "not quad",
                static_cast<unsigned long>(clk.timing), static_cast<unsigned long>(clk.bootTiming),
                clk.verified ? "" : " UNVERIFIED");

    if constexpr (prophet::board::pinBatEn >= 0) {    // stay on when running from the battery
        gpio_init(prophet::board::pinBatEn);
        gpio_set_dir(prophet::board::pinBatEn, GPIO_OUT);
        gpio_put(prophet::board::pinBatEn, true);
    }
    if constexpr (prophet::board::pinLed >= 0) {
        gpio_init(prophet::board::pinLed);
        gpio_set_dir(prophet::board::pinLed, GPIO_OUT);
    }

    engine.init(static_cast<double>(prophet::sampleRate));
    controller.init(kVsEmbeddedBanks, kVsEmbeddedBankSize);
    std::printf("prophet: %d VS programs, %d Pro VS Mini patches, program %u\n",
                provs::Engine::presetCount(), provs::Engine::pvmPatchCount(),
                static_cast<unsigned>(controller.program()));

#if PROPHET_HAS_PANEL
    prophet::panel::start();
#endif
    tusb_init();
    audio.init(render);

    std::uint32_t lastReport = 0, lastStatus = 0, lastNote = 0, lastBeat = 0, beatBlocks = 0;
    [[maybe_unused]] std::uint32_t lastPublish = 0;
    bool alive = false;
    while (true) {
        tud_task();
        prophet::usbmidi::task(parser);
#if PROPHET_HAS_PANEL
        {
            std::uint8_t m[3];
            int n = 0;
            for (int i = 0; i < 16 && prophet::panel::takeMidi(m, n); ++i) {
                panelParser.feed(m, static_cast<std::size_t>(n));
                // parameters transmit: the core's panel learns what was edited here, the joystick
                // (by hand, or the recorder playing) and the program too (its NRPNs and changes only)
                const std::uint8_t kind = m[0] & 0xF0;
                if ((controller.settings().midiParams & 2) && (kind == 0xB0 || kind == 0xC0) && prophet::usbmidi::room() >= static_cast<std::size_t>(n))
                    prophet::usbmidi::write(m, static_cast<std::size_t>(n));
            }
        }
#endif
        const std::uint32_t now = to_ms_since_boot(get_absolute_time());
        if (controller.poll(now)) lastNote = now;
        audio.fill();

        // LED: a short flash a second while the audio runs, held on for a moment after a note
        if (now - lastBeat >= 1000) {
            lastBeat = now;
            alive = audio.blocks() != beatBlocks;
            beatBlocks = audio.blocks();
        }
        if constexpr (prophet::board::pinLed >= 0)
            gpio_put(prophet::board::pinLed, (alive && now - lastBeat < 60) || now - lastNote < 80);
#if PROPHET_HAS_PANEL
        if (now - lastPublish >= 50) {
            lastPublish = now;
            publishPanel(now);
        }
#endif

        // the load for the core's top bar (brain/src/CONFIG/DeviceStatus.cpp), once a second: not into the
        // middle of a dump
        if (now - lastStatus >= 1000 && !controller.sending() && prophet::usbmidi::room() >= 8) {
            lastStatus = now;
            const auto seven = [](float v) { return static_cast<std::uint8_t>(v < 0.f ? 0.f : v > 127.f ? 127.f : v); };
            const std::uint8_t m[8] = {0xF0, 0x7D, 'P', 1, seven(audio.load()), seven(audio.peakLoad()),
                                       seven(static_cast<float>(engine.activeVoices())), 0xF7};
            if (tud_mounted()) prophet::usbmidi::write(m, sizeof m);
        }

        if (now - lastReport >= 5000) {
            lastReport = now;
            std::printf("prophet: load %.0f%% peak %.0f%%, voices %d, underruns %lu\n",
                        static_cast<double>(audio.load()), static_cast<double>(audio.peakLoad()),
                        engine.activeVoices(), static_cast<unsigned long>(audio.underruns()));
        }
    }
}
