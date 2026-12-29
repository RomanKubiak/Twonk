// The COMB insert: NULL JSFX's engine (src/MIXER/COMB/upstream) run alone against its cell, for each of
// the eleven factory presets (presets.txt) - the same to the bit - then MIX, NOTE, the texts, and a NaN.
#include "CELLS/CellHost.hpp"
#include "CombFilterDSP.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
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

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

struct Preset {
    std::string name;
    std::map<std::string, float> values;   ///< as the host passes them
};

/// @brief What the plugin makes of a value the host passes as a float (CombFilterSliders.hpp, sliderValue):
///        exactly the slider's min, max or default, else the nearest point of its step grid.
double sliderValue(int i, float v)
{
    struct Range { double min, max, def, step; };
    static const Range ranges[] = {{20.0, 20000.0, 500.0, 1.0}, {0.0, 0.99, 0.5, 0.01}, {0.0, 1.0, 0.0, 1.0}, {-12.0, 12.0, 0.0, 0.1}};
    const Range& r = ranges[i];
    if (v == float(r.min)) return r.min;
    if (v == float(r.max)) return r.max;
    if (v == float(r.def)) return r.def;
    return std::fmax(r.min, std::fmin(r.max, r.min + std::round((double(v) - r.min) / r.step) * r.step));
}

std::vector<Preset> readPresets(const char* path)
{
    std::vector<Preset> out;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("preset ", 0) == 0) {
            out.push_back({line.substr(7), {}});
            continue;
        }
        std::istringstream f(line);
        std::string id;
        float v = 0;
        if (!out.empty() && f >> id >> v) out.back().values[id] = v;
    }
    return out;
}

unsigned int dice = 11;
float noise() { return static_cast<float>((dice = dice * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f; }

}  // namespace

int main()
{
    std::string json;
    char buf[512];
    FILE* p = popen("./comb_test --describe", "r");
    while (p && std::fgets(buf, sizeof buf, p)) json += buf;
    if (p) pclose(p);
    CHECK(json.find("\"name\":\"comb\"") != std::string::npos && json.find("\"category\":\"filter\"") != std::string::npos);

    CellHost host("comb", "./comb_test", 0);
    CHECK(waitFor([&] { return host.live(); }, 5000));
    host.setSynchronous(true);
    const int freq = host.paramIndex("freq"), feedback = host.paramIndex("feedback"), mode = host.paramIndex("mode"), gain = host.paramIndex("gain"),
              mix = host.paramIndex("mix"), note = host.paramIndex("note");
    CHECK(freq >= 0 && feedback >= 0 && mode >= 0 && gain >= 0 && mix >= 0 && note >= 0);
    const auto run = [&](std::vector<float>& l, std::vector<float>& r) {
        bool ok = true;
        for (std::size_t i = 0; i + frames <= l.size(); i += frames) {
            cell::Transport t{};
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            ok = host.process(0, &l[i], &r[i], frames, t, o) && ok;
        }
        return ok;
    };

    // each preset as the plugin plays it: the engine alone, then the cell, fresh each time
    const std::vector<Preset> presets = readPresets("../src/MIXER/COMB/presets.txt");
    CHECK(presets.size() == 11 && presets[5].name == "Karplus Pluck A2");
    for (const Preset& preset : presets) {
        const float f = preset.values.at("freq"), fb = preset.values.at("feedback"), g = preset.values.at("gain");
        const int m = static_cast<int>(preset.values.at("mode"));
        std::vector<float> l(48000 / frames * frames), r(l.size());
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = i < 64 ? 0.5f : 0.2f * noise() * (i < 9000), r[i] = 0.7f * l[i];
        std::vector<float> wl(l.size()), wr(l.size());
        nullcomb::CombProcessor alone;
        alone.setSampleRate(48000.0);
        alone.setParams(sliderValue(0, f), sliderValue(1, fb), m, sliderValue(3, g));   // as the plugin hands them on
        alone.process(l.data(), r.data(), wl.data(), wr.data(), static_cast<std::uint32_t>(l.size()));
        host.setParam(0, freq, f);
        host.setParam(0, feedback, fb);
        host.setParam(0, mode, static_cast<float>(m));
        host.setParam(0, gain, g);
        host.restartPipe(0);
        bool same = run(l, r);
        for (std::size_t i = 0; i < l.size(); ++i) same = same && l[i] == wl[i] && r[i] == wr[i];
        if (!same) {
            std::size_t k = 0;
            while (k < l.size() && l[k] == wl[k] && r[k] == wr[k]) ++k;
            std::printf("  %s differs from %zu: %a %a  %a %a\n", preset.name.c_str(), k, static_cast<double>(l[k]), static_cast<double>(wl[k]), static_cast<double>(r[k]), static_cast<double>(wr[k]));
        }
        CHECK(same);
    }
    char text[64];
    CHECK(host.paramText(0, freq, text, sizeof text) && std::strcmp(text, "150 Hz") == 0);
    CHECK(host.paramText(0, gain, text, sizeof text) && std::strcmp(text, "+0.0 dB") == 0);

    // NOTE: 450 Hz plays as A4
    host.setParam(0, freq, 450.0f);
    host.setParam(0, note, 1.0f);
    CHECK(waitFor([&] { return host.paramText(0, freq, text, sizeof text) && std::strcmp(text, "440 Hz") == 0; }, 1000));
    host.setParam(0, note, 0.0f);

    // MIX at 0: the sound untouched
    {
        host.setParam(0, mix, 0.0f);
        std::vector<float> l(4096), r(4096);
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = noise() * 0.3f, r[i] = noise() * 0.3f;
        const std::vector<float> dl = l, dr = r;
        CHECK(run(l, r) && l == dl && r == dr);
        host.setParam(0, mix, 1.0f);
    }

    // a NaN costs a block, not the effect
    {
        host.setParam(0, mode, 1.0f);
        host.setParam(0, feedback, 0.9f);
        std::vector<float> l(frames * 8, 0.1f), r(frames * 8, 0.1f);
        l[3] = NAN;
        run(l, r);
        bool fine = true;
        for (std::size_t i = frames * 2; i < l.size(); ++i) fine = fine && std::isfinite(l[i]) && std::isfinite(r[i]) && std::fabs(l[i]) > 0.0f;
        CHECK(fine);
    }
    float m[8] = {};
    CHECK(waitFor([&] { return host.takeMeters(0, m, 8) == 2 && m[0] > 0.0f && m[1] > 0.0f; }, 1000));
    CHECK(host.lateBlocks() == 0);

    std::printf(failures ? "\n%d FAILED\n" : "\ntest_comb: all passed\n", failures);
    return failures ? 1 : 0;
}
