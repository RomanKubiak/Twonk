// The vacmod cell: its scan (--describe), LEFT as the carrier and RIGHT as the modulator sample
// for sample the board's simulation (VacMod.hpp) run here, both outputs the same; and MIDI
// playing the APC: a note opens it at its pitch, the bend moves it, the mod wheel widens the
// pulse, the note's end closes it, and a note on another channel does nothing.
#include "CellHost.hpp"
#include "VacMod.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

constexpr unsigned int frames = 256;
constexpr float rate = 48000.0f;

bool waitFor(const std::function<bool()>& f, int ms)
{
    for (int i = 0; i < ms; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return f();
}

/// @brief The level of @p hz in @p x (Goertzel, Hann-windowed), as an amplitude.
float level(const std::vector<float>& x, float hz)
{
    const double w = 2.0 * M_PI * hz / rate, c = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0, wsum = 0.0;
    const std::size_t n = x.size();
    for (std::size_t i = 0; i < n; ++i) {
        const double win = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / (n - 1));
        wsum += win;
        const double s = x[i] * win + c * s1 - s2;
        s2 = s1, s1 = s;
    }
    return static_cast<float>(2.0 * std::sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / wsum);
}

float rms(const std::vector<float>& x)
{
    double a = 0.0;
    for (float v : x) a += static_cast<double>(v) * v;
    return x.empty() ? 0.0f : static_cast<float>(std::sqrt(a / x.size()));
}

float db(float a) { return 20.0f * std::log10(std::max(a, 1e-9f)); }

/// @brief Run @p blocks of silence through @p host (waited for), the left output back.
std::vector<float> silence(CellHost& host, unsigned int blocks)
{
    std::vector<float> out, l(frames), r(frames);
    for (unsigned int b = 0; b < blocks; ++b) {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        CellHost::BlockOptions o;
        o.deadlineNs = CellHost::nowNs() + 1000000000;
        CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

void midi(CellHost& host, unsigned char a, unsigned char b, unsigned char c)
{
    cell::MidiEvent e{};
    e.bytes[0] = a, e.bytes[1] = b, e.bytes[2] = c;
    CHECK(host.sendMidi(0, e));
}

}  // namespace

int main()
{
    // the scan's answer
    {
        FILE* p = popen("./vacmod_test --describe", "r");
        CHECK(p != nullptr);
        std::string json;
        char buf[512];
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"vacmod\"") != std::string::npos);
        CHECK(json.find("\"category\":\"ring modulator\"") != std::string::npos);
        CHECK(json.find("\"modulator\"") != std::string::npos);
        CHECK(json.find("\"apc.pulse\"") != std::string::npos);
    }

    CellHost host("vacmod", "./vacmod_test", 0);
    CHECK(waitFor([&] { return host.live(); }, 5000));
    host.setSynchronous(true);
    const auto set = [&](const char* id, float v) {
        const int i = host.paramIndex(id);
        CHECK(i >= 0);
        host.setParam(0, i, v);
    };
    char text[64];
    CHECK(host.paramText(0, host.paramIndex("modulator"), text, sizeof text) && std::strcmp(text, "RIGHT IN") == 0);
    CHECK(host.paramText(0, host.paramIndex("carrier"), text, sizeof text) && std::strcmp(text, "LEFT IN") == 0);

    // LEFT the carrier, RIGHT the modulator: the board's own answer, on both outputs
    {
        vacmod::prepareTables();
        vacmod::Circuit board;
        board.prepare(rate);
        vacmod::Settings s;
        s.source = vacmod::Settings::track;
        s.carrierInput = true;
        s.clip = vacmod::Settings::silicon;
        s.drive = 0.25f;
        s.carrierHz = 20.0f * std::pow(250.0f, 0.55f);
        s.carrierLevel = 0.7f;
        s.balance = 0.5f;
        s.feedback = 0.0f;
        s.apcPitch = 0.5f;
        s.apcPulse = 0.3f;
        s.outputDb = -24.0f + 36.0f * (2.0f / 3.0f);
        std::vector<float> l(frames), r(frames), want(frames);
        std::vector<float> out;
        float worst = 0.0f, sides = 0.0f;
        for (unsigned int b = 0; b < 190; ++b) {   // about a second
            for (unsigned int i = 0; i < frames; ++i) {
                const double t = (b * frames + i) / static_cast<double>(rate);
                l[i] = static_cast<float>(0.5 * std::sin(2 * M_PI * 1000.0 * t));
                r[i] = static_cast<float>(0.5 * std::sin(2 * M_PI * 150.0 * t));
            }
            board.process(l.data(), want.data(), frames, s, r.data());
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            for (unsigned int i = 0; i < frames; ++i) {
                worst = std::max(worst, std::fabs(l[i] - want[i]));
                sides = std::max(sides, std::fabs(l[i] - r[i]));
            }
            out.insert(out.end(), l.begin(), l.end());
        }
        const std::vector<float> tail(out.end() - 24000, out.end());
        std::printf("vacmod cell: L x R worst %.2g, L-R %.2g, 850 Hz %.1f dB, 1150 Hz %.1f dB, late %llu\n", static_cast<double>(worst),
                    static_cast<double>(sides), static_cast<double>(db(level(tail, 850.0f))), static_cast<double>(db(level(tail, 1150.0f))),
                    static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(host.lateBlocks() == 0);
        CHECK(worst < 1e-5f);
        CHECK(sides == 0.0f);
        CHECK(level(tail, 850.0f) > 1e-3f && level(tail, 1150.0f) > 1e-3f);   // the sidebands of a ring modulator
    }

    // the APC as the modulator, heard alone (no carrier), played on MIDI
    set("modulator", 1.0f);
    set("carrier", 1.0f);
    set("car.level", 0.0f);
    set("drive", 0.15f);
    set("apc.pulse", 0.0f);
    set("midi", 1.0f);   // OMNI
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    silence(host, 40);
    const float quiet = rms(silence(host, 60));
    midi(host, 0x90, 81, 100);   // A5, 880 Hz
    silence(host, 40);
    const std::vector<float> played = silence(host, 120);
    const float f880 = level(played, 880.0f), knob = level(played, vacmod::apcHz(0.5f));
    midi(host, 0xE0, 0x7F, 0x7F);   // bent all the way up: two semitones
    silence(host, 40);
    const std::vector<float> bent = silence(host, 120);
    const float up = 880.0f * std::pow(2.0f, 2.0f / 12.0f);
    midi(host, 0xB0, 1, 127);   // the mod wheel: the pulse at its longest
    silence(host, 40);
    const std::vector<float> wide = silence(host, 120);
    std::vector<float> diff(wide.size());
    for (std::size_t i = 0; i < wide.size(); ++i) diff[i] = wide[i] - bent[i];
    midi(host, 0x80, 81, 0);
    silence(host, 60);
    const float closed = rms(silence(host, 60));
    std::printf("vacmod cell: no note %.1f dB, A5 %.1f dB at 880 (%.1f at the knob's pitch), bent %.1f dB at %.0f Hz (%.1f at 880), "
                "wheel moves it %.1f dB, released %.1f dB\n",
                static_cast<double>(db(quiet)), static_cast<double>(db(f880)), static_cast<double>(db(knob)),
                static_cast<double>(db(level(bent, up))), static_cast<double>(up), static_cast<double>(db(level(bent, 880.0f))),
                static_cast<double>(db(rms(diff)) - db(rms(bent))), static_cast<double>(db(closed)));
    CHECK(f880 > 1e-3f);                                   // the note sets the pitch
    CHECK(f880 > 4.0f * knob);                             // not the knob's
    CHECK(db(rms(played)) > db(quiet) + 30.0f);            // and opens the gate
    CHECK(level(bent, up) > 4.0f * level(bent, 880.0f));   // the bend moves it
    CHECK(rms(diff) > 0.1f * rms(bent));                   // the wheel changes the pulse
    CHECK(db(closed) < db(rms(played)) - 30.0f);           // the note's end closes it

    // CHANNEL 5: a note on channel 1 is not for it; one on channel 5 is
    set("midi", 6.0f);
    midi(host, 0xB0, 1, 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    midi(host, 0x90, 81, 100);
    silence(host, 40);
    const float other = rms(silence(host, 60));
    midi(host, 0x80, 81, 0);
    midi(host, 0x94, 81, 100);
    silence(host, 40);
    const float own = rms(silence(host, 60));
    std::printf("vacmod cell: channel 1 %.1f dB, channel 5 %.1f dB\n", static_cast<double>(db(other)), static_cast<double>(db(own)));
    CHECK(db(own) > db(other) + 30.0f);

    if (failures == 0) std::printf("test_vacmod_cell: all passed\n");
    return failures == 0 ? 0 : 1;
}
