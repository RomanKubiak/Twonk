// The 3630 and BBE 362 inserts: lemus's circuits (src/MIXER/COMP3630/upstream, src/MIXER/BBE362/upstream) run
// alone against their cells, the same to the bit; then what the cells add - the sidechain, STEREO LINK,
// MIX, POWER passing the dry sound, resting on silence - the texts, the presets, a NaN.
#include "CELLS/CellHost.hpp"
#include "a3630/core/unit.h"
#include "bbe362/core/unit.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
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
constexpr double rate = 48000.0;
using Sound = std::vector<float>;

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

struct Rig {
    CellHost host;
    explicit Rig(const char* name) : host(name, std::string("./") + name + "_test", 0)
    {
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
    }
    void set(const char* id, float v)
    {
        const int i = host.paramIndex(id);
        if (i < 0) std::printf("  no value %s\n", id);
        CHECK(i >= 0);
        host.setParam(0, i, v);
    }
    std::string text(const char* id)
    {
        char t[64] = "";
        host.paramText(0, host.paramIndex(id), t, sizeof t);
        return t;
    }
    void run(Sound& l, Sound& r, const Sound* key = nullptr)
    {
        for (std::size_t i = 0; i + frames <= l.size(); i += frames) {
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 2000000000;
            o.sidechain = key ? key->data() + i : nullptr;
            CHECK(host.process(0, &l[i], &r[i], frames, {}, o));
        }
    }
};

Sound sine(double hz, double db, double seconds)
{
    Sound s(static_cast<std::size_t>(seconds * rate) / frames * frames);
    const double a = std::pow(10.0, db / 20.0);
    for (std::size_t i = 0; i < s.size(); ++i) s[i] = static_cast<float>(a * std::sin(2.0 * M_PI * hz * static_cast<double>(i) / rate));
    return s;
}
unsigned int dice = 11;
Sound drums(double seconds)
{
    Sound s(static_cast<std::size_t>(seconds * rate) / frames * frames);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const double t = std::fmod(static_cast<double>(i) / rate, 0.25);
        dice = dice * 1664525u + 1013904223u;
        s[i] = static_cast<float>(std::exp(-t * 14.0) * (0.6 * std::sin(2.0 * M_PI * 70.0 * t) + 0.2 * (static_cast<double>(dice >> 8) / 8388608.0 - 1.0)));
    }
    return s;
}
/// @brief The last half's level, in dBFS (a full scale sine: -3).
double level(const Sound& s)
{
    double sum = 0.0;
    for (std::size_t i = s.size() / 2; i < s.size(); ++i) sum += static_cast<double>(s[i]) * static_cast<double>(s[i]);
    return 10.0 * std::log10(sum / static_cast<double>(s.size() - s.size() / 2) + 1e-20);
}
bool same(const Sound& a, const Sound& b) { return a == b; }
bool finite(const Sound& s) { return std::all_of(s.begin(), s.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 8.0f; }); }

/// @brief Every preset by the values it sets: known, in range, and heard at a sane level.
void presets(Rig& rig, const char* file, std::size_t count, const std::vector<std::pair<std::string, float>>& fresh)
{
    std::ifstream in(file);
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, float>>>> all;
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("preset ", 0) == 0) {
            all.push_back({line.substr(7), {}});
            continue;
        }
        std::istringstream f(line);
        std::string id;
        float v = 0.0f;
        if (!all.empty() && f >> id >> v) all.back().second.emplace_back(id, v);
    }
    CHECK(all.size() == count);
    for (const auto& [name, values] : all) {
        for (const auto& [id, v] : fresh) rig.set(id.c_str(), v);
        for (const auto& [id, v] : values) {
            rig.set(id.c_str(), v);
            CHECK(std::any_of(fresh.begin(), fresh.end(), [&, i = id](const auto& f) { return f.first == i; }));
        }
        rig.host.restartPipe(0);
        Sound l = drums(0.75), r = l;
        const double before = level(l);
        rig.run(l, r);
        std::printf("  %-18s %+.1f dB\n", name.c_str(), level(l) - before);
        CHECK(finite(l) && finite(r) && std::fabs(level(l) - before) < 12.0);
    }
    for (const auto& [id, v] : fresh) rig.set(id.c_str(), v);
}

void comp3630()
{
    Rig rig("comp3630");
    const auto controls = [] {   // the cell's defaults
        a3630::Controls c;
        for (a3630::ChannelControls& k : c.ch) {
            k.threshold = static_cast<double>(0.6f), k.ratio = 0.5, k.attack = k.release = static_cast<double>(0.4f), k.output = 0.5;
            k.gateThreshold = 0.0, k.gateRate = 0.5;
        }
        c.link = true;
        return c;
    };
    // as the circuit alone: linked, then two channels apart with every switch the other way
    {
        a3630::Controls c = controls();
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 1) {
                rig.set("link", 0), c.link = false;
                rig.set("a.thresh", 0.25f), c.ch[0].threshold = 0.25;
                rig.set("a.detector", 1), c.ch[0].peak = true;
                rig.set("a.knee", 1), c.ch[0].softKnee = false;
                rig.set("b.ratio", 1), c.ch[1].ratio = 1.0;
                rig.set("b.gate", 0.5f), c.ch[1].gateThreshold = 0.5;
                rig.set("level", 1), c.ch[0].minus10 = c.ch[1].minus10 = true;
            }
            rig.host.restartPipe(0);
            Sound l = drums(1.0), r = l;
            for (float& x : r) x *= 0.5f;
            Sound wl = l, wr = r;
            a3630::Unit alone;
            alone.setControls(controls());   // the cell settles at what it was prepared with
            alone.prepare(rate, 2);
            alone.setControls(c);
            for (std::size_t i = 0; i < l.size(); i += frames) alone.process(&wl[i], &wr[i], &wl[i], &wr[i], frames);
            rig.run(l, r);
            CHECK(same(l, wl) && same(r, wr));
            CHECK(finite(l) && level(l) > -60.0);
        }
        rig.set("link", 1), rig.set("a.thresh", 0.6f), rig.set("a.detector", 0), rig.set("a.knee", 0), rig.set("b.ratio", 0.5f), rig.set("b.gate", 0),
            rig.set("level", 0);
    }
    // the static curve: 24 dB more in gives as much less gain as the circuit's own law says
    {
        rig.host.restartPipe(0);
        double gain[2];
        for (int k = 0; k < 2; ++k) {
            Sound l = sine(1000.0, k == 0 ? -40.0 : -4.0, 1.5), r = l;
            const double in = level(l);
            rig.run(l, r);
            gain[k] = level(l) - in;
            const double law = a3630::staticGainDb(controls().ch[0], (k == 0 ? -40.0 : -4.0) + a3630::kFullScaleDbu);
            std::printf("3630: %3.0f dBFS in: %+.2f dB, the law says %+.2f\n", k == 0 ? -40.0 : -4.0, gain[k], law);
            CHECK(std::fabs(gain[k] - law) < 0.6);
        }
        float m[16] = {};
        CHECK(rig.host.takeMeters(0, m, 16) == 11);
        CHECK(m[2] > 3.0f && m[3] > 3.0f && m[4] > 6.0f && m[6] > 0.5f && m[10] > 0.99f);   // the ladders, the gate open, the rails
    }
    // the sidechain: a quiet sound ducks under a loud track, and not with none named
    {
        rig.set("sidechain", 1);
        rig.set("a.thresh", 0.3f);
        Sound key = sine(60.0, -3.0, 1.0);
        Sound l = sine(1000.0, -10.0, 1.0), r = l;
        const double in = level(l);
        rig.run(l, r, &key);
        const double ducked = level(l) - in;
        l = r = sine(1000.0, -10.0, 1.5);
        rig.run(l, r);
        std::printf("3630: sidechain %+.1f dB, none %+.1f dB\n", ducked, level(l) - in);
        CHECK(ducked < -12.0 && std::fabs(level(l) - in) < 1.5);
        rig.set("sidechain", 0), rig.set("a.thresh", 0.6f);
    }
    // MIX at 0: the sound at its level; POWER off: the same, once the rails have fallen
    {
        rig.set("mix", 0);
        Sound l = sine(3000.0, -6.0, 0.5), r = l;
        const double in = level(l);
        rig.run(l, r);
        CHECK(std::fabs(level(l) - in) < 0.01);
        rig.set("mix", 1), rig.set("power", 0);
        l = r = sine(3000.0, -6.0, 6.0);
        rig.run(l, r);
        l = r = sine(3000.0, -6.0, 0.5);
        rig.run(l, r);
        CHECK(std::fabs(level(l) - in) < 0.01);
        rig.set("power", 1);
        l = r = sine(3000.0, -40.0, 4.0);
        rig.run(l, r);
        CHECK(std::fabs(level(l) - (in - 34.0) - 0.8) < 0.3);   // the unit again, with its 0.8 dB
    }
    // silence: true silence once it rests, and it wakes with the next sound
    {
        Sound l(static_cast<std::size_t>(12 * rate) / frames * frames, 0.0f), r = l;
        rig.run(l, r);
        CHECK(std::all_of(l.end() - 4800, l.end(), [](float x) { return x == 0.0f; }));
        l = r = sine(1000.0, -40.0, 0.5);
        const double in = level(l);
        rig.run(l, r);
        CHECK(std::fabs(level(l) - in - 0.8) < 0.3);
    }
    {
        Sound l = sine(440.0, -12.0, 0.2), r = l;
        l[3] = NAN, r[700] = INFINITY;
        rig.run(l, r);
        CHECK(finite(l) && finite(r) && level(l) > -40.0);
    }
    CHECK(rig.text("a.thresh") == "-3.5 dBu" && rig.text("a.ratio") == "3.5:1" && rig.text("a.attack") == "3.8 ms" && rig.text("a.release") == "89 ms");
    CHECK(rig.text("a.gate") == "OFF" && rig.text("a.output") == "+0.0 dB" && rig.text("link") == "LINKED");
    std::vector<std::pair<std::string, float>> fresh;
    for (const char* side : {"a.", "b."})
        for (const auto& [id, v] : std::vector<std::pair<const char*, float>>{{"thresh", 0.6f}, {"ratio", 0.5f}, {"attack", 0.4f}, {"release", 0.4f}, {"output", 0.5f}, {"gate", 0}, {"rate", 0.5f}, {"detector", 0}, {"knee", 0}, {"meter", 0}, {"bypass", 0}})
            fresh.emplace_back(std::string(side) + id, v);
    for (const auto& [id, v] : std::vector<std::pair<const char*, float>>{{"link", 1}, {"sidechain", 0}, {"level", 0}, {"power", 1}, {"input", 0}, {"mix", 1}}) fresh.emplace_back(id, v);
    presets(rig, "../src/MIXER/COMP3630/presets.txt", 12, fresh);
    CHECK(rig.host.lateBlocks() == 0);
}

void bbe()
{
    Rig rig("bbe362");
    for (int pass = 0; pass < 2; ++pass) {   // as the circuit alone, at the defaults and turned up
        if (pass == 1) rig.set("lo", 1), rig.set("process", 0.75f);
        rig.host.restartPipe(0);
        Sound l = drums(1.0), r = l;
        for (float& x : r) x *= 0.5f;
        Sound wl = l, wr = r;
        bbe362::Unit alone;
        if (pass == 1) alone.setControls({1.0, 0.75, true});
        alone.prepare(rate, 2);
        // the hiss goes on from where the cell's stands after a reset, so it is compared to the hiss
        for (std::size_t i = 0; i < l.size(); i += frames) {
            float* io[2] = {&wl[i], &wr[i]};
            alone.process(io, 2, frames);
        }
        rig.run(l, r);
        float worst = 0.0f;
        for (std::size_t i = 0; i < l.size(); ++i) worst = std::max({worst, std::fabs(l[i] - wl[i]), std::fabs(r[i] - wr[i])});
        std::printf("bbe362: %.1f dBFS at most from the circuit alone\n", 20.0 * std::log10(static_cast<double>(worst) + 1e-20));
        CHECK(worst < (pass == 0 ? 1e-7f : 3e-4f));
    }
    // what the unit is for: LO CONTOUR lifts the bottom, PROCESS the top, FUNCTION out neither
    double heard[3][2];
    for (int k = 0; k < 3; ++k) {
        rig.set("lo", k == 0 ? 0 : 1), rig.set("process", k == 0 ? 0 : 1), rig.set("function", k == 2 ? 0 : 1);
        for (int hz = 0; hz < 2; ++hz) {
            Sound l = sine(hz == 0 ? 50.0 : 5000.0, -24.0, 1.5), r = l;
            const double in = level(l);
            rig.run(l, r);
            heard[k][hz] = level(l) - in;
        }
        std::printf("bbe362: %s 50 Hz %+.1f dB, 5 kHz %+.1f dB\n", k == 0 ? "MIN" : k == 1 ? "MAX" : "OUT", heard[k][0], heard[k][1]);
    }
    CHECK(heard[1][0] > heard[0][0] + 6.0 && heard[1][1] > heard[0][1] + 6.0);
    CHECK(std::fabs(heard[2][0]) < 1.5 && std::fabs(heard[2][1]) < 1.5);
    rig.set("lo", 0.5f), rig.set("process", 0.5f), rig.set("function", 1);
    // hit hard, its CLIP lamps light; OUTPUT turns it down
    {
        rig.set("input", 24), rig.set("output", -24);
        Sound l = sine(200.0, -3.0, 0.5), r = l;
        rig.run(l, r);
        float m[16] = {};
        CHECK(rig.host.takeMeters(0, m, 16) == 7 && m[2] > 0.5f && m[3] > 0.5f && m[4] > 0.5f && m[6] > 0.99f);
        CHECK(level(l) < -12.0);
        rig.set("input", 0), rig.set("output", 0);
    }
    // POWER off passes the sound; on again, the unit
    {
        rig.set("power", 0);
        Sound l = sine(5000.0, -20.0, 1.0), r = l;
        const double in = level(l);
        rig.run(l, r);
        CHECK(std::fabs(level(l) - in) < 0.01);
        rig.set("power", 1);
        l = r = sine(5000.0, -20.0, 2.0);
        rig.run(l, r);
        CHECK(level(l) - in > 1.0);
    }
    {
        Sound l(static_cast<std::size_t>(8 * rate) / frames * frames, 0.0f), r = l;
        rig.run(l, r);
        CHECK(std::all_of(l.end() - 4800, l.end(), [](float x) { return x == 0.0f; }));
        l = r = sine(440.0, -12.0, 0.2);
        l[3] = NAN;
        rig.run(l, r);
        CHECK(finite(l) && finite(r) && level(l) > -30.0);
    }
    CHECK(rig.text("lo") == "5.0" && rig.text("input") == "+0.0 dB" && rig.text("function") == "IN");
    presets(rig, "../src/MIXER/BBE362/presets.txt", 9, {{"lo", 0.5f}, {"process", 0.5f}, {"function", 1}, {"power", 1}, {"input", 0}, {"output", 0}});
    CHECK(rig.host.lateBlocks() == 0);
}

}  // namespace

int main(int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only != "bbe362") comp3630();
    if (only != "comp3630") bbe();
    std::printf(failures ? "\n%d FAILED\n" : "\ntest_lemus: all passed\n", failures);
    return failures ? 1 : 0;
}
