// The spring and bbd cells: each one's scan (--describe), the cell sample for sample the unit
// it wraps (Spring.hpp, BucketBrigade.hpp) run here at its defaults, SHAKE knocking the tank from
// silence, and the BBD's TIME gliding when it is moved (no step, as a turned clock does).
#include "MIXER/BBD/BucketBrigade.hpp"
#include "CELLS/CellHost.hpp"
#include "MIXER/SPRING/Spring.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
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

std::string describe(const char* program)
{
    FILE* p = popen((std::string("./") + program + " --describe").c_str(), "r");
    std::string json;
    char buf[512];
    while (p && std::fgets(buf, sizeof buf, p)) json += buf;
    if (p) pclose(p);
    return json;
}

bool block(CellHost& host, float* l, float* r)
{
    CellHost::BlockOptions o;
    o.deadlineNs = CellHost::nowNs() + 1000000000;
    return host.process(0, l, r, frames, {}, o);
}

/// @brief Half a second of a tone burst through @p host and through @p unit (in place, the
///        same blocks): the worst difference.
template <typename F>
float compare(CellHost& host, F unit)
{
    std::vector<float> l(frames), r(frames), wl(frames), wr(frames);
    float worst = 0.0f;
    for (unsigned int b = 0; b < 95; ++b) {
        for (unsigned int i = 0; i < frames; ++i) {
            const double t = (b * frames + i) / static_cast<double>(rate);
            const float env = b < 10 ? 1.0f : 0.0f;   // a burst, then its tail
            l[i] = wl[i] = static_cast<float>(env * 0.4 * std::sin(2 * M_PI * 330.0 * t));
            r[i] = wr[i] = static_cast<float>(env * 0.3 * std::sin(2 * M_PI * 495.0 * t));
        }
        unit(wl.data(), wr.data());
        CHECK(block(host, l.data(), r.data()));
        for (unsigned int i = 0; i < frames; ++i) worst = std::max(worst, std::max(std::fabs(l[i] - wl[i]), std::fabs(r[i] - wr[i])));
    }
    return worst;
}

}  // namespace

int main()
{
    // --- spring
    {
        const std::string json = describe("spring_test");
        CHECK(json.find("\"name\":\"spring\"") != std::string::npos);
        CHECK(json.find("\"category\":\"reverb\"") != std::string::npos);
        CHECK(json.find("\"shake\"") != std::string::npos);
        CellHost host("spring", "./spring_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("length"), text, sizeof text) && std::strstr(text, "ms") != nullptr);
        spring::Tank tank;
        tank.prepare(rate);
        std::vector<float> v = {0.5f, 0.6f, 0.69f, 0.9f, 0.5f, 0.2f, 0.5f, 0.7f, 0.2f, 0.0f, 0.3f, 0.0f};
        const float worst = compare(host, [&](float* l, float* r) { tank.process(l, r, frames, v.data()); });
        std::printf("spring cell: worst %.2g against the tank, late %llu\n", static_cast<double>(worst),
                    static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f);
        CHECK(host.lateBlocks() == 0);
        // SHAKE: held, it knocks the tank, heard in silence
        std::vector<float> l(frames, 0.0f), r(frames, 0.0f);
        for (int b = 0; b < 400; ++b) {   // let the burst's tail die
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            block(host, l.data(), r.data());
        }
        float before = 0.0f, after = 0.0f;
        for (int b = 0; b < 20; ++b) {
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            block(host, l.data(), r.data());
            for (float s : l) before = std::max(before, std::fabs(s));
        }
        host.setParam(0, host.paramIndex("shake"), 1.0f);
        for (int b = 0; b < 40; ++b) {
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            block(host, l.data(), r.data());
            for (float s : l) after = std::max(after, std::fabs(s));
        }
        host.setParam(0, host.paramIndex("shake"), 0.0f);
        std::printf("spring cell: silence %.2g, knocked %.2g\n", static_cast<double>(before), static_cast<double>(after));
        CHECK(after > 1e-3f && after > 100.0f * before);
    }

    // --- bbd
    {
        const std::string json = describe("bbd_test");
        CHECK(json.find("\"name\":\"bbd\"") != std::string::npos);
        CHECK(json.find("\"category\":\"delay\"") != std::string::npos);
        CHECK(json.find("\"stages\"") != std::string::npos);
        CellHost host("bbd", "./bbd_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("stages"), text, sizeof text) && std::strcmp(text, "1024") == 0);
        bbd::Unit chip;
        chip.prepare(rate);
        std::vector<float> v = {0.35f, 2.0f, 0.4f, 0.3f, 0.5f, 0.5f, 1.0f, 0.6f, 0.2f, 0.4f};
        const float worst = compare(host, [&](float* l, float* r) { chip.process(l, r, frames, v.data(), nullptr); });
        std::printf("bbd cell: worst %.2g against the chip, late %llu\n", static_cast<double>(worst), static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f);
        CHECK(host.lateBlocks() == 0);
        // TIME moved a long way between two blocks: a steady tone through it bends, it does not
        // click - no sample jumps further than the tone itself moves
        host.setParam(0, host.paramIndex("depth"), 0.0f);
        host.setParam(0, host.paramIndex("feedback"), 0.5f);
        host.setParam(0, host.paramIndex("time"), 0.2f);
        std::vector<float> l(frames), r(frames), out;
        unsigned int n = 0;
        const auto tone = [&](int blocks) {
            for (int b = 0; b < blocks; ++b, ++n) {
                for (unsigned int i = 0; i < frames; ++i)
                    l[i] = r[i] = static_cast<float>(0.3 * std::sin(2 * M_PI * 220.0 * (n * frames + i) / rate));
                block(host, l.data(), r.data());
                out.insert(out.end(), l.begin(), l.end());
            }
        };
        tone(60);
        host.setParam(0, host.paramIndex("time"), 0.45f);
        tone(60);
        float jump = 0.0f;
        for (std::size_t i = 60 * frames - 4 * frames; i + 1 < out.size(); ++i) jump = std::max(jump, std::fabs(out[i + 1] - out[i]));
        const float most = static_cast<float>(0.3 * 2 * M_PI * 220.0 / rate);   // the tone's own steepest step, wet only
        std::printf("bbd cell: TIME moved, the steepest step %.3g (the tone's own %.3g)\n", static_cast<double>(jump), static_cast<double>(most));
        CHECK(jump < 4.0f * most);
    }

    // the presets: each value in its knob's range, each one stable on a burst of noise; the
    // Juno-106 choruses sweep the delay its chip does (1.66 .. 5.35 ms)
    {
        const auto read = [](const char* path, const std::vector<std::string>& ids) {
            std::vector<std::pair<std::string, std::vector<float>>> out;
            std::FILE* f = std::fopen(path, "r");
            char line[256];
            while (f && std::fgets(line, sizeof line, f)) {
                std::string s(line);
                while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
                if (s.rfind("preset ", 0) == 0) {
                    out.push_back({s.substr(7), {}});
                    continue;
                }
                if (s.empty() || s[0] == '#' || out.empty()) continue;
                const std::size_t sp = s.find(' ');
                const std::string id = s.substr(0, sp);
                const auto at = std::find(ids.begin(), ids.end(), id);
                CHECK(at != ids.end());
                if (at == ids.end()) continue;
                auto& v = out.back().second;
                v.resize(ids.size(), -1.0f);
                v[static_cast<std::size_t>(at - ids.begin())] = std::stof(s.substr(sp + 1));
            }
            if (f) std::fclose(f);
            return out;
        };
        const auto stable = [](auto& unit, const std::vector<float>& values, const char* name) {
            std::vector<float> l(frames), r(frames);
            std::uint32_t seed = 1;
            float peak = 0.0f;
            bool finite = true;
            for (int b = 0; b < 750; ++b) {   // 4 s: 0.2 s of noise, then the tail
                for (unsigned i = 0; i < frames; ++i) {
                    seed = seed * 1664525u + 1013904223u;
                    l[i] = r[i] = b < 40 ? 0.5f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f) : 0.0f;
                }
                unit.process(l.data(), r.data(), frames, values.data());
                for (unsigned i = 0; i < frames; ++i) {
                    finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
                    peak = std::max({peak, std::fabs(l[i]), std::fabs(r[i])});
                }
            }
            if (!finite || peak > 4.0f) std::printf("  %s: peak %g\n", name, static_cast<double>(peak));
            CHECK(finite && peak < 4.0f);
        };
        const std::vector<std::string> springIds = {"length", "decay", "damp", "shape", "scatter", "chaos", "tone", "width", "drive", "predelay", "mix", "shake"};
        const auto springs = read("../src/MIXER/SPRING/presets.txt", springIds);
        CHECK(springs.size() == 10);
        for (const auto& [name, v] : springs) {
            std::vector<float> values(v);
            for (std::size_t k = 0; k < values.size(); ++k) {
                if (values[k] < 0.0f) values[k] = 0.0f;   // not named: SHAKE at rest
                CHECK(values[k] >= 0.0f && values[k] <= 1.0f);
            }
            spring::Tank tank;
            tank.prepare(rate);
            stable(tank, values, name.c_str());
        }
        const std::vector<std::string> bbdIds = {"time", "stages", "rate", "depth", "feedback", "mix", "spread", "tone", "age", "drive"};
        const auto bbds = read("../src/MIXER/BBD/presets.txt", bbdIds);
        CHECK(bbds.size() == 13);
        for (const auto& [name, values] : bbds) {
            CHECK(std::none_of(values.begin(), values.end(), [](float x) { return x < 0.0f; }));   // every value named
            for (std::size_t k = 0; k < values.size(); ++k) CHECK(k == bbd::pStages ? values[k] <= 4.0f : values[k] <= 1.0f);
            auto unit = std::make_unique<bbd::Unit>();
            unit->prepare(rate);
            struct Run {
                bbd::Unit& u;
                void process(float* l, float* r, unsigned n, const float* v) { u.process(l, r, n, v, nullptr); }
            } run{*unit};
            stable(run, values, name.c_str());
            if (name.rfind("Juno-106 Chorus I", 0) == 0 && name.size() <= 18 + 1) {   // I and II
                const float base = bbd::timeSeconds(values[bbd::pTime]), swing = 0.9f * values[bbd::pDepth];
                std::printf("bbd %s: %.2f .. %.2f ms at %.3f Hz\n", name.c_str(), static_cast<double>(base * (1.0f - swing) * 1000.0f),
                            static_cast<double>(base * (1.0f + swing) * 1000.0f), static_cast<double>(bbd::rateHz(values[bbd::pRate])));
                CHECK(std::fabs(base * (1.0f - swing) - 1.66e-3f) < 0.02e-3f && std::fabs(base * (1.0f + swing) - 5.35e-3f) < 0.02e-3f);
                CHECK(values[bbd::pStages] == 0.0f && values[bbd::pSpread] == 1.0f);
            }
        }
    }

    if (failures == 0) std::printf("test_spring_cell: all passed\n");
    return failures == 0 ? 0 : 1;
}
