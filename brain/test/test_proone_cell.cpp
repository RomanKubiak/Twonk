// The proone cell end to end (built next to this test as proone_test): its scan (--describe),
// its panel's ids against its parameters, and MIDI playing it through the host: a note opens it
// at its pitch (A-440 for MIDI 69), the bend moves it past the wheel's deadband, the note's end
// closes it, a note on another channel does nothing, the dial texts; and AUDIO IN: the slot's
// signal through the board's filter when EXT INPUT is on, silence from it when it is off.
#include "CellHost.hpp"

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

/// @brief Run @p blocks through @p host (waited for) with a sine of @p hz at @p amp on both
///        inputs (0: silence); the left output back, and whether right matched it.
std::vector<float> run(CellHost& host, unsigned int blocks, float hz = 0.0f, float amp = 0.0f)
{
    static std::size_t at = 0;
    std::vector<float> out, l(frames), r(frames);
    for (unsigned int b = 0; b < blocks; ++b) {
        for (unsigned int i = 0; i < frames; ++i, ++at)
            l[i] = r[i] = amp * static_cast<float>(std::sin(2.0 * M_PI * hz * static_cast<double>(at) / rate));
        CellHost::BlockOptions o;
        o.deadlineNs = CellHost::nowNs() + 1000000000;
        CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
        for (unsigned int i = 0; i < frames; ++i) CHECK(l[i] == r[i]);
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
    // the scan's answer, and the panel: every control it names is a parameter or a meter of the cell
    std::string json;
    {
        FILE* p = popen("./proone_test --describe", "r");
        CHECK(p != nullptr);
        char buf[512];
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"proone\"") != std::string::npos);
        CHECK(json.find("\"category\":\"synth\"") != std::string::npos);
        CHECK(json.find("\"cutoff\"") != std::string::npos);
        CHECK(json.find("\"to.filter\"") != std::string::npos);
    }
    {
        FILE* f = std::fopen(PANEL_JSON, "r");
        CHECK(f != nullptr);
        std::string panel;
        char buf[512];
        while (f && std::fgets(buf, sizeof buf, f)) panel += buf;
        if (f) std::fclose(f);
        int controls = 0;
        for (const char* key : {"\"param\": \"", "\"meter\": \""}) {
            for (std::size_t at = panel.find(key); at != std::string::npos; at = panel.find(key, at + 1)) {
                const std::size_t from = at + std::strlen(key), to = panel.find('"', from);
                const std::string id = panel.substr(from, to - from);
                if (json.find("\"" + id + "\"") == std::string::npos) {
                    std::printf("panel.json names %s, which the cell does not have\n", id.c_str());
                    ++failures;
                }
                ++controls;
            }
        }
        std::printf("proone cell: its panel names %d controls\n", controls);
        CHECK(controls >= 55);   // every parameter is somewhere on it
    }

    CellHost host("proone", "./proone_test", 0);
    CHECK(waitFor([&] { return host.live(); }, 5000));
    host.setSynchronous(true);
    const auto set = [&](const char* id, float v) {
        const int i = host.paramIndex(id);
        CHECK(i >= 0);
        host.setParam(0, i, v);
    };
    char text[64];
    CHECK(host.paramText(0, host.paramIndex("a.octave"), text, sizeof text) && std::strcmp(text, "1") == 0);
    CHECK(host.paramText(0, host.paramIndex("channel"), text, sizeof text) && std::strcmp(text, "ANY") == 0);
    CHECK(host.paramText(0, host.paramIndex("to.filter"), text, sizeof text) && std::strcmp(text, "OFF") == 0);

    // a plain sawtooth, the filter open, no envelope on it
    set("cutoff", 1.0f), set("filter.env", 0.0f), set("filter.kybd", 0.0f), set("a.release", 0.0f), set("mix.a", 0.4f);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    run(host, 20);
    CHECK(host.paramText(0, host.paramIndex("cutoff"), text, sizeof text) && std::strcmp(text, "10.0") == 0);
    const float quiet = rms(run(host, 40));
    midi(host, 0x90, 69, 100);
    run(host, 20);
    const std::vector<float> played = run(host, 120);
    const float f440 = level(played, 440.0f), f880 = level(played, 880.0f);
    midi(host, 0xE0, 0x7F, 0x7F);   // the wheel all the way up
    run(host, 20);
    const std::vector<float> bent = run(host, 120);
    float bentHz = 0.0f, bentLevel = 0.0f;
    for (float hz = 440.0f; hz < 800.0f; hz *= 1.003f)
        if (const float l = level(bent, hz); l > bentLevel) bentLevel = l, bentHz = hz;
    midi(host, 0xE0, 0x00, 0x48);   // a nudge: inside the deadband
    run(host, 20);
    const std::vector<float> nudged = run(host, 120);
    midi(host, 0xE0, 0x00, 0x40);
    midi(host, 0x80, 69, 0);
    run(host, 40);
    const float closed = rms(run(host, 40));
    std::printf("proone cell: no note %.1f dB; A4 %.1f dB at 440, %.1f dB at 880; bent to %.0f Hz (%.1f semitones); "
                "nudged %.1f dB at 440; released %.1f dB\n",
                static_cast<double>(db(quiet)), static_cast<double>(db(f440)), static_cast<double>(db(f880)), static_cast<double>(bentHz),
                12.0 * std::log2(static_cast<double>(bentHz) / 440.0), static_cast<double>(db(level(nudged, 440.0f))), static_cast<double>(db(closed)));
    CHECK(db(quiet) < -80.0f);
    CHECK(f440 > 0.03f);
    CHECK(f880 > 0.3f * f440 && f880 < 0.7f * f440);   // a sawtooth: its second harmonic half the first
    CHECK(bentHz > 440.0f * 1.3f && bentHz < 440.0f * 1.7f);   // a fifth or so
    CHECK(level(nudged, 440.0f) > 0.8f * f440);        // D101/D102: a nudge does not move it
    CHECK(db(closed) < -70.0f);

    // another channel's notes are not its own
    set("channel", 5.0f);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    run(host, 4);
    CHECK(host.paramText(0, host.paramIndex("channel"), text, sizeof text) && std::strcmp(text, "5") == 0);
    midi(host, 0x90, 69, 100);
    run(host, 20);
    const float other = rms(run(host, 40));
    midi(host, 0x94, 69, 100);
    run(host, 20);
    const float own = rms(run(host, 40));
    midi(host, 0x94, 69, 0);
    midi(host, 0x80, 69, 0);
    run(host, 40);
    std::printf("proone cell: channel 1 %.1f dB, channel 5 %.1f dB\n", static_cast<double>(db(other)), static_cast<double>(db(own)));
    CHECK(db(other) < -70.0f && own > 0.03f);

    // AUDIO IN: the slot's signal is nothing to it until EXT INPUT is on; then it goes through the
    // preamp (clipping: 0.1 V in, the knob at 10) and the filter, gated by DRONE
    set("mix.a", 0.0f), set("mix.noise", 1.0f), set("drone", 1.0f), set("cutoff", 0.45f);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    run(host, 40, 220.0f, 0.1f);
    const std::vector<float> noise = run(host, 80, 220.0f, 0.1f);
    set("ext", 1.0f);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    run(host, 40, 220.0f, 0.1f);
    const std::vector<float> through = run(host, 80, 220.0f, 0.1f);
    std::printf("proone cell: 220 Hz at AUDIO IN: %.1f dB with EXT INPUT off (noise), %.1f dB on; its third harmonic %.1f dB under it\n",
                static_cast<double>(db(level(noise, 220.0f))), static_cast<double>(db(level(through, 220.0f))),
                static_cast<double>(db(level(through, 220.0f)) - db(level(through, 660.0f))));
    CHECK(rms(noise) > 0.003f);                                      // the noise source
    CHECK(level(through, 220.0f) > 10.0f * level(noise, 220.0f));    // the input
    CHECK(level(through, 660.0f) > 0.03f * level(through, 220.0f));  // through a preamp that clips it

    std::printf("proone cell: late %llu, restarts %u\n", static_cast<unsigned long long>(host.lateBlocks()), host.restarts());
    CHECK(host.restarts() == 0);
    if (failures == 0) std::printf("test_proone_cell: all passed\n");
    return failures ? 1 : 0;
}
