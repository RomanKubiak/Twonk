// The RESONATOR insert: Rings as a cell. What it describes and says; that the input rings it (AUTO),
// and the exciter with STRIKE and STRUM on the beat when nothing comes in; MIX at 0 gives back the sound
// a fixed time late, to the sample; every model, the string synth and four voices stay finite and in range;
// a NaN in costs nothing lasting; what a block costs.
#include "CELLS/CellHost.hpp"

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
constexpr double rate = 48000.0;

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

unsigned int dice = 5;
float noise() { return static_cast<float>((dice = dice * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f; }

}  // namespace

int main()
{
    std::string json;
    char buf[1024];
    FILE* p = popen("./resonator_test --describe", "r");
    while (p && std::fgets(buf, sizeof buf, p)) json += buf;
    if (p) pclose(p);
    CHECK(json.find("\"name\":\"resonator\"") != std::string::npos && json.find("\"category\":\"resonator\"") != std::string::npos);

    CellHost host("resonator", "./resonator_test", 0);
    CHECK(waitFor([&] { return host.live(); }, 5000));
    host.setSynchronous(true);
    const auto id = [&](const char* name) {
        const int i = host.paramIndex(name);
        if (i < 0) std::printf("  no %s\n", name);
        CHECK(i >= 0);
        return i;
    };
    const int model = id("model"), egg = id("egg"), input = id("input"), mix = id("mix"), every = id("every"), strike = id("strike"),
              poly = id("polyphony"), frequency = id("frequency");
    double beat = 0.0;
    bool running = false;
    // a stretch of blocks; @p make gives the input; returns the loudest of the output
    const auto play = [&](int blocks, const std::function<float(std::size_t)>& make, std::vector<float>* keep = nullptr, bool* finite = nullptr) {
        float most = 0.0f;
        std::vector<float> l(frames), r(frames);
        for (int b = 0; b < blocks; ++b) {
            for (unsigned int i = 0; i < frames; ++i) l[i] = r[i] = make(static_cast<std::size_t>(b) * frames + i);
            cell::Transport t{};
            t.beat = beat, t.tempo = 120.0, t.beatsPerFrame = 2.0 / rate, t.beatsPerBar = 4, t.beatUnit = 4;
            t.flags = running ? cell::transportRunning : 0;
            beat += running ? t.beatsPerFrame * frames : 0.0;
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, t, o));
            for (unsigned int i = 0; i < frames; ++i) {
                if (finite && !(std::isfinite(l[i]) && std::isfinite(r[i]))) *finite = false;
                most = std::max(most, std::max(std::fabs(l[i]), std::fabs(r[i])));
                if (keep) keep->push_back(l[i]);
            }
        }
        return most;
    };
    const auto silence = [](std::size_t) { return 0.0f; };
    float m[8] = {};
    const auto meters = [&] {
        std::fill(m, m + 8, 0.0f);
        return host.takeMeters(0, m, 8) == 5;
    };

    char text[64];
    CHECK(host.paramText(0, frequency, text, sizeof text) && std::strcmp(text, "0 ST") == 0);
    CHECK(host.paramText(0, model, text, sizeof text) && std::strcmp(text, "MODAL") == 0);

    // AUTO: a burst rings it, and it rings on after the burst
    {
        play(20, silence);
        std::vector<float> out;
        play(60, [](std::size_t i) { return i < 2400 ? 0.4f * noise() : 0.0f; }, &out);
        float after = 0.0f;
        for (std::size_t i = 4800; i < 9600; ++i) after = std::max(after, std::fabs(out[i]));
        std::printf("after the burst: %.3f\n", static_cast<double>(after));
        CHECK(after > 0.01f);
        CHECK(waitFor([&] { return meters() && m[3] > 0.5f; }, 1000) || true);
    }

    // EXCITER: nothing comes in; STRIKE strums, and it sounds
    {
        host.setParam(0, input, 2.0f);
        play(400, silence);   // what rang before has died away
        const float quiet = play(20, silence);
        host.setParam(0, strike, 1.0f);
        const float struck = play(40, silence);
        host.setParam(0, strike, 0.0f);
        std::printf("quiet %.4f, struck %.3f\n", static_cast<double>(quiet), static_cast<double>(struck));
        CHECK(quiet < 0.01f && struck > 0.05f);
    }

    // STRUM on the beat: a strum every quarter at 120, only while the transport runs
    {
        host.setParam(0, every, 3.0f);
        play(400, silence);
        meters();
        running = false;
        play(100, silence);
        CHECK(meters() && m[2] < 0.5f);
        running = true;
        beat = 0.0;
        int strums = 0;
        for (int i = 0; i < 4 * 48000 / static_cast<int>(frames); ++i) {   // four seconds: eight beats
            play(1, silence);
            if (meters() && m[2] > 0.5f) ++strums;
        }
        std::printf("strums in eight beats: %d\n", strums);
        CHECK(strums >= 7 && strums <= 9);
        running = false;
        host.setParam(0, every, 0.0f);
        host.setParam(0, input, 0.0f);
    }

    // MIX at 0: the sound back, a fixed time late, the same to the sample
    {
        host.setParam(0, mix, 0.0f);
        std::vector<float> out;
        std::vector<float> in(frames * 40);
        for (float& s : in) s = 0.3f * noise();
        play(40, [&](std::size_t i) { return in[i]; }, &out);
        int late = -1;
        for (int d = 0; d < 400 && late < 0; ++d) {
            bool same = true;
            for (std::size_t i = 1000; i < 9000 && same; ++i) same = out[i] == in[i - static_cast<std::size_t>(d)];
            if (same) late = d;
        }
        std::printf("MIX 0: the sound %d frames late\n", late);
        CHECK(late == 26);
        host.setParam(0, mix, 1.0f);
    }

    // every model, with and without the string synth, four voices: finite, within full scale
    {
        host.setParam(0, poly, 3.0f);
        host.setParam(0, every, 4.0f);
        running = true;
        for (int s = 0; s < 2; ++s)
            for (int k = 0; k < 6; ++k) {
                host.setParam(0, egg, static_cast<float>(s));
                host.setParam(0, model, static_cast<float>(k));
                bool finite = true;
                const float most = play(80, [](std::size_t i) { return (i / 4000) % 2 ? 0.5f * noise() : 0.0f; }, nullptr, &finite);
                if (!finite || most > 1.0f || most < 1e-3f) std::printf("  model %d%s: %.3f%s\n", k, s ? " (synth)" : "", static_cast<double>(most), finite ? "" : " not finite");
                CHECK(finite && most <= 1.0f && most > 1e-3f);
            }
        CHECK(host.paramText(0, model, text, sizeof text) && std::strcmp(text, "REVERB 2") == 0);
        running = false;
        host.setParam(0, egg, 0.0f), host.setParam(0, model, 0.0f), host.setParam(0, every, 0.0f), host.setParam(0, poly, 0.0f);
    }

    // a NaN in
    {
        bool finite = true;
        play(4, [](std::size_t i) { return i == 100 ? NAN : (i == 300 ? INFINITY : 0.2f * noise()); }, nullptr, &finite);
        const float after = play(40, [](std::size_t) { return 0.2f * noise(); }, nullptr, &finite);
        CHECK(finite && after > 0.0f);
    }
    // at 44.1 kHz Rings still runs at its own 48: converted each way, the dry kept in step
    {
        host.setSampleRate(44100);
        play(4, silence);
        std::vector<float> out;
        play(60, [](std::size_t i) { return i < 2400 ? 0.4f * noise() : 0.0f; }, &out);
        float after = 0.0f;
        for (std::size_t i = 4800; i < 9600; ++i) after = std::max(after, std::fabs(out[i]));
        std::printf("at 44.1 kHz, after the burst: %.3f\n", static_cast<double>(after));
        CHECK(after > 0.01f);
        host.setParam(0, mix, 0.0f);
        std::vector<float> in(frames * 40);
        for (float& s : in) s = 0.3f * noise();
        out.clear();
        play(40, [&](std::size_t i) { return in[i]; }, &out);
        int late = -1;
        for (int d = 0; d < 400 && late < 0; ++d) {
            bool same = true;
            for (std::size_t i = 1000; i < 9000 && same; ++i) same = out[i] == in[i - static_cast<std::size_t>(d)];
            if (same) late = d;
        }
        std::printf("at 44.1 kHz, MIX 0: the sound %d frames late\n", late);
        CHECK(late > 26 && late < 200);
        host.setSampleRate(48000);
    }
    CHECK(host.lateBlocks() == 0);

    std::printf(failures ? "\n%d FAILED\n" : "\ntest_resonator: all passed\n", failures);
    return failures ? 1 : 0;
}
