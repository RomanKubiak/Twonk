// Host tests: the MIDI parser, the controller as the core drives it, and the engine making sound
// through it.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "Controller.hpp"
#include "MidiParser.hpp"
#include "provs/engine.h"
#include "vs_banks.h"
#include "vs_store.h"

// ---- what the firmware's USB glue provides ---------------------------------------------------
static std::vector<std::uint8_t> sent;
std::size_t vs_sysex_room() { return 4096; }
void vs_sysex_write(const std::uint8_t* d, std::size_t n) { sent.insert(sent.end(), d, d + n); }

static int failures = 0;
#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::printf("FAIL %s:%d: %s - ", __FILE__, __LINE__, #cond);       \
            std::printf(__VA_ARGS__);                                          \
            std::printf("\n");                                                 \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

// ---- parser ---------------------------------------------------------------------------------
struct Log final : prophet::MidiSink {
    std::vector<std::string> events;
    void add(const char* fmt, int a, int b = 0, int c = 0) {
        char s[64];
        std::snprintf(s, sizeof s, fmt, a, b, c);
        events.emplace_back(s);
    }
    void noteOn(std::uint8_t ch, std::uint8_t n, std::uint8_t v) override { add("on %d %d %d", ch, n, v); }
    void noteOff(std::uint8_t ch, std::uint8_t n) override { add("off %d %d", ch, n); }
    void controlChange(std::uint8_t ch, std::uint8_t cc, std::uint8_t v) override { add("cc %d %d %d", ch, cc, v); }
    void programChange(std::uint8_t ch, std::uint8_t p) override { add("pc %d %d", ch, p); }
    void pressure(std::uint8_t ch, std::uint8_t v) override { add("at %d %d", ch, v); }
    void pitchBend(std::uint8_t ch, std::int16_t b) override { add("pb %d %d", ch, b); }
    void realtime(std::uint8_t s) override { add("rt %02X", s); }
    void sysEx(const std::uint8_t* d, std::size_t n) override { add("sx %d %02X", static_cast<int>(n), d[n - 2]); }
};

static void testParser() {
    Log rec;
    prophet::MidiParser p(rec);
    const std::uint8_t a[] = {0x91, 60, 100, 62, 0,           // running status, velocity 0 = off
                              0xF0, 0x01, 0xF8, 0x02, 0xF7,   // clock inside SysEx
                              0xB2, 7, 99, 0xE0, 0x00, 0x40, 0xC5, 3, 0xD1, 77};
    p.feed(a, sizeof a);
    const char* want[] = {"on 1 60 100", "off 1 62", "rt F8", "sx 4 02", "cc 2 7 99", "pb 0 0", "pc 5 3", "at 1 77"};
    CHECK(rec.events.size() == 8, "%zu events", rec.events.size());
    for (std::size_t i = 0; i < 8 && i < rec.events.size(); i++)
        CHECK(rec.events[i] == want[i], "event %zu: '%s' not '%s'", i, rec.events[i].c_str(), want[i]);

    // too long: dropped, and the parser carries on
    rec.events.clear();
    std::vector<std::uint8_t> big(prophet::sysExMax + 10, 0x10);
    big.front() = 0xF0;
    big.back() = 0xF7;
    p.feed(big.data(), big.size());
    p.feed(0x90); p.feed(64); p.feed(1);
    CHECK(p.droppedSysEx() == 1, "dropped %u", p.droppedSysEx());
    CHECK(rec.events.size() == 1 && rec.events[0] == "on 0 64 1", "after overflow: %zu", rec.events.size());
}

// ---- controller and engine ------------------------------------------------------------------
static prophet::Settings savedSettings;
static int saves = 0, flashBegins = 0;
static bool loadS(prophet::Settings& s) { if (!saves) return false; s = savedSettings; return true; }
static void saveS(const prophet::Settings& s) { savedSettings = s; ++saves; }
static void fb() { ++flashBegins; }
static void fe() {}

static float peak(provs::Engine& e, int frames) {
    std::vector<float> buf(2 * 64);
    float m = 0.f;
    for (int done = 0; done < frames; done += 64) {
        e.render(buf.data(), 64);
        for (float s : buf) {
            if (!std::isfinite(s)) return 1e9f;
            m = std::fmax(m, std::fabs(s));
        }
    }
    return m;
}

static void nrpn(prophet::MidiParser& p, int msb, int lsb, int value, int ch = 0) {
    const std::uint8_t m[] = {static_cast<std::uint8_t>(0xB0 | ch), 99, static_cast<std::uint8_t>(msb), 98,
                              static_cast<std::uint8_t>(lsb), 6, static_cast<std::uint8_t>(value)};
    p.feed(m, sizeof m);
}

static void testController() {
    static provs::Engine engine;
    static vs::Store store;
    const prophet::ControllerHooks hooks{fb, fe, loadS, saveS};
    static prophet::Controller ctl(engine, store, hooks);
    prophet::MidiParser p(ctl);
    engine.init(44100.0);
    ctl.init(kVsEmbeddedBanks, kVsEmbeddedBankSize);
    std::printf("bank: %d VS programs, %d Mini patches\n", provs::Engine::presetCount(), provs::Engine::pvmPatchCount());

    // silence, then a note sounds, then it ends
    CHECK(peak(engine, 4410) < 1e-4f, "silent before a note");
    p.feed(0x90); p.feed(60); p.feed(100);
    const float on = peak(engine, 22050);
    CHECK(on > 0.01f && on < 1.5f, "a note sounds: peak %g", on);
    CHECK(engine.activeVoices() == 1, "one voice: %d", engine.activeVoices());
    p.feed(0x80); p.feed(60); p.feed(0);
    peak(engine, 44100 * 6);
    CHECK(engine.activeVoices() == 0, "released: %d voices", engine.activeVoices());

    // eight voices, all finite
    for (int n = 0; n < 8; n++) { p.feed(0x90); p.feed(static_cast<std::uint8_t>(48 + 3 * n)); p.feed(90); }
    const float chord = peak(engine, 22050);
    CHECK(chord > 0.01f && chord < 4.f, "eight voices: peak %g", chord);
    CHECK(engine.activeVoices() == 8, "eight voices: %d", engine.activeVoices());
    p.feed(0xB0); p.feed(123); p.feed(0);
    peak(engine, 44100 * 6);

    // volume through the settings block: 0 is silent
    nrpn(p, prophet::settingsNrpnMsb, static_cast<int>(prophet::Setting::volume), 0);
    CHECK(ctl.settings().volume == 0, "volume %u", ctl.settings().volume);
    p.feed(0x90); p.feed(60); p.feed(100);
    CHECK(peak(engine, 8820) < 1e-4f, "volume 0 is silent");
    p.feed(0x80); p.feed(60); p.feed(0);
    peak(engine, 44100 * 6);
    nrpn(p, prophet::settingsNrpnMsb, static_cast<int>(prophet::Setting::volume), 80);

    // a parameter over MIDI (field 0x0C, the filter cutoff), then Write to slot 5, then select it
    const std::uint8_t before = ctl.editBuffer()[0x0C];
    nrpn(p, 0, 0x0C, before > 50 ? 10 : 120);
    CHECK(ctl.edited() && ctl.editBuffer()[0x0C] != before, "cutoff %u -> %u", before, ctl.editBuffer()[0x0C]);
    const std::uint8_t cutoff = ctl.editBuffer()[0x0C];
    nrpn(p, prophet::settingsNrpnMsb, static_cast<int>(prophet::Setting::write), 5);
    CHECK(provs::Engine::presetCount() >= 6, "bank grew to %d", provs::Engine::presetCount());
    CHECK(ctl.program() == 5 && !ctl.edited(), "selected 5: %u", ctl.program());
    p.feed(0xC0); p.feed(0);
    p.feed(0xC0); p.feed(5);
    CHECK(ctl.editBuffer()[0x0C] == cutoff, "stored cutoff %u, want %u", ctl.editBuffer()[0x0C], cutoff);

    // edit buffer request -> a program dump F0 01 0A 05 <164 nibbles> F7, which loads back
    sent.clear();
    const std::uint8_t req[] = {0xF0, 0x01, 0x00, 0x7E, 0xF7};
    p.feed(req, sizeof req);
    for (int i = 0; i < 50; i++) ctl.poll(1000 + i);
    CHECK(sent.size() == provs::Engine::kVsDumpBytes, "dump %zu bytes, want %d", sent.size(), provs::Engine::kVsDumpBytes);
    if (sent.size() == provs::Engine::kVsDumpBytes) {
        CHECK(sent[0] == 0xF0 && sent[1] == 0x01 && sent[2] == 0x0A && sent[3] == 5 && sent.back() == 0xF7, "header");
        std::vector<std::uint8_t> dump = sent;
        dump[3] = 9;                                  // load it as program 9
        p.feed(dump.data(), dump.size());
        CHECK(provs::Engine::presetCount() >= 10, "loaded into 9: count %d", provs::Engine::presetCount());
        CHECK(provs::Engine::vsProgram(9)[0x0C] == cutoff, "program 9 cutoff %u", provs::Engine::vsProgram(9)[0x0C]);
    }

    // mode 3 on channel 4: other channels are ignored
    nrpn(p, prophet::settingsNrpnMsb, static_cast<int>(prophet::Setting::midiMode), 1);
    nrpn(p, prophet::settingsNrpnMsb, static_cast<int>(prophet::Setting::rightChannel), 3);
    p.feed(0x90); p.feed(60); p.feed(100);
    peak(engine, 2205);
    CHECK(engine.activeVoices() == 0, "channel 1 ignored in mode 3 on 4: %d", engine.activeVoices());
    p.feed(0x93); p.feed(60); p.feed(100);
    peak(engine, 2205);
    CHECK(engine.activeVoices() == 1, "channel 4 plays: %d", engine.activeVoices());
    p.feed(0x83); p.feed(60); p.feed(0);
    peak(engine, 44100 * 6);

    // flash: programs and settings written once quiet and silent, with the audio held
    const int beginsBefore = flashBegins;
    ctl.poll(100000);
    CHECK(saves >= 1, "settings saved: %d", saves);
    CHECK(flashBegins > beginsBefore, "audio held for the flash writes");
    CHECK(savedSettings.midiMode == 1 && savedSettings.rightChannel == 3, "saved mode %u ch %u",
          savedSettings.midiMode, savedSettings.rightChannel);

    // a restart finds the stored bank and settings
    static provs::Engine engine2;
    static prophet::Controller ctl2(engine2, store, hooks);
    engine2.init(44100.0);
    provs::Engine::resetVsBank();
    ctl2.init(kVsEmbeddedBanks, kVsEmbeddedBankSize);
    CHECK(provs::Engine::presetCount() >= 10 && provs::Engine::vsProgram(9)[0x0C] == cutoff,
          "after restart: count %d", provs::Engine::presetCount());
    CHECK(ctl2.settings().midiMode == 1 && ctl2.settings().rightChannel == 3, "settings back");
}

int main() {
    testParser();
    testController();
    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all passed\n");
    return 0;
}
