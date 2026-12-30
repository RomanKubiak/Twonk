// The FCOMP insert through CellHost: every model's level at rest and under a loud tone against its own curve as the panel
// is shown it, the attack and release that are set, the sidechain and LISTEN, DELTA, the limiter's ceiling, what the
// lookahead delays, no click from a change of model or quality, the words, silence, a NaN; and models.lua and
// presets.txt are what tables.cpp writes.
#include "CellRig.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <tuple>

using namespace rig;

namespace {

constexpr double tau = 6.283185307179586;
void sine(Sound& s, double hz, double from, double upto, double loud)
{
    for (auto i = static_cast<std::size_t>(from * 48000.0); i < static_cast<std::size_t>(upto * 48000.0) && i < s.l.size(); ++i)
        s.l[i] += static_cast<float>(loud * std::sin(tau * hz * static_cast<double>(i) / 48000.0)), s.r[i] = s.l[i];
}
std::string file(const std::string& name)
{
    std::ifstream f(name);
    return {std::istreambuf_iterator<char>(f), {}};
}
struct Preset { std::string name; std::vector<std::pair<std::string, double>> values; };
std::vector<Preset> presets()
{
    std::vector<Preset> out;
    std::ifstream f("../src/MIXER/FCOMP/presets.txt");
    for (std::string line; std::getline(f, line);) {
        if (line.empty() || line[0] == '#') continue;
        const auto space = line.find(' ');
        if (line.compare(0, space, "preset") == 0) out.push_back({line.substr(space + 1), {}});
        else out.back().values.emplace_back(line.substr(0, space), std::atof(line.c_str() + space));
    }
    return out;
}

}  // namespace

int main()
{
    CHECK(std::system("rm -rf fcomp_tables.out && mkdir fcomp_tables.out && cd fcomp_tables.out && ../fcomp_tables") == 0);
    for (const char* name : {"models.lua", "presets.txt"}) CHECK(file(std::string("fcomp_tables.out/") + name) == file(std::string("../src/MIXER/FCOMP/") + name) && !file(std::string("fcomp_tables.out/") + name).empty());

    Rig r("fcomp");
    CHECK(r.d->paramCount == 28 && std::string(r.d->category) == "compressor");
    const std::vector<Preset> all = presets();
    const auto load = [&](const Preset& p) { r.fresh(); for (const auto& [id, v] : p.values) r.set(id, v); r.host.restartPipe(0); };
    const auto start = [&](int model) { for (const Preset& p : all) if (p.values[0].second == model) { load(p); return; } };   // a model's first preset: as it starts
    const auto text = [&](const char* id) { char out[cell::textSize] = ""; std::this_thread::sleep_for(std::chrono::milliseconds(150)); r.host.paramText(0, r.host.paramIndex(id), out, sizeof out); return std::string(out); };

    // each model: a quiet tone passes at the level its curve has for it, a loud one comes out as the curve says
    for (int m = 0; m < 14; ++m) {
        start(m);
        const auto settles = [&](double in) { Sound s(4.0); sine(s, 1000, 0, 4.0, std::pow(10.0, in / 20.0)); r.run(s); return dB(tone(s.l, 3.4, 3.9, 1000)); };
        const double quiet = settles(-50), loud = settles(-3);
        std::vector<float> curve(cell::tracePoints);
        int n = -1;
        for (int i = 0; i < 100 && n < 122; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5)), n = r.host.trace(0, 0, curve.data(), cell::tracePoints);
        const auto due = [&](double x) { return n < 122 ? 1000.0 : static_cast<double>(curve[static_cast<std::size_t>(std::lround((x + 54.0) * 2.0))]); };
        const std::string name = text("mode");
        std::printf("%-13s -50 dB in: %6.1f (curve %6.1f), -3 in: %6.1f (curve %6.1f)\n", name.c_str(), quiet, due(-50), loud, due(-3));
        CHECK(std::fabs(quiet - due(-50)) < 1.0 && std::fabs(loud - due(-3)) < 2.5 && loud - quiet < 46.5);
    }

    // the attack and release that are set, at the CLEAN model: 63 % of the way
    {
        start(0);
        r.set("knee", 0), r.set("atk", 0.690859);   // 10 ms; the release is 200
        CHECK(text("atk") == "10 MS" && text("rel") == "200 MS" && text("ratio") == "4.0:1" && text("mode") == "CLEAN");
        Sound s(3.0);
        sine(s, 2000, 0, 3, 0.01), sine(s, 2000, 1.0, 2.0, 0.7);
        r.run(s);
        const auto gain = [&](double t) { const bool high = t >= 1.0 && t < 2.0; return dB(level(s.l, t, t + 0.002) / ((high ? 0.71 : 0.01) / std::sqrt(2.0))); };
        const double full = gain(1.9), attack = gain(1.010) / full, release = gain(2.2) / full;
        std::printf("reduction %.1f dB; after 10 ms %.0f %% of it, 200 ms after the end %.0f %% left\n", full, attack * 100, release * 100);
        CHECK(full < -8 && attack > 0.45 && attack < 0.85 && release > 0.2 && release < 0.55);
    }
    // the sidechain ducks, LISTEN lets it be heard, DELTA is what was taken away
    {
        start(0), r.set("thr", 0.238);
        Sound s(1.0), kick(1.0);
        sine(s, 500, 0, 1, 0.02), sine(kick, 60, 0.5, 1.0, 0.9);
        Sound own = s, keyed = s, heard = s, taken = s;
        r.run(own, &kick);
        r.set("sidechain", 1), r.host.restartPipe(0), r.run(keyed, &kick);
        CHECK(std::fabs(dB(level(own.l, 0.7, 0.9) / level(own.l, 0.2, 0.4))) < 0.2);
        CHECK(dB(level(keyed.l, 0.7, 0.9) / level(keyed.l, 0.2, 0.4)) < -6.0);
        r.set("delta", 1), r.host.restartPipe(0), r.run(taken, &kick);
        CHECK(level(taken.l, 0.2, 0.4) < 1e-3 && level(taken.l, 0.7, 0.9) > 0.005);
        r.set("delta", 0), r.set("listen", 1), r.host.restartPipe(0), r.run(heard, &kick);
        CHECK(tone(heard.l, 0.7, 0.95, 60) > 0.3);
    }
    // BRICKWALL: nothing over its ceiling, -0.3 dB; its lookahead delays, and only its
    {
        start(7), r.set("thr", 0.3);
        Sound s(1.0);
        for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = s.r[i] = static_cast<float>(i % 4800 < 400 ? 0.95 * std::sin(tau * 700 * static_cast<double>(i) / 48000.0) : 0.05 * std::sin(tau * 300 * static_cast<double>(i) / 48000.0));
        r.run(s);
        std::printf("BRICKWALL: peak %.3f\n", peak(s.l, 0.1, 1.0));
        CHECK(peak(s.l, 0.1, 1.0) < 0.972 && peak(s.l, 0.1, 1.0) > 0.5);
        const auto delay = [&](int model, int quality) { start(model), r.set("quality", quality), r.set("mix", 0.5); Sound c(0.2); c.l[2000] = c.r[2000] = 0.1f; r.run(c); return std::max_element(c.l.begin(), c.l.end()) - c.l.begin() - 2000; };
        const long eco = delay(0, 0), std_ = delay(0, 1), hq = delay(0, 2), wall = delay(7, 0);
        std::printf("delays: %ld, %ld, %ld, the limiter's %ld samples\n", eco, std_, hq, wall);
        CHECK(eco == 0 && std_ >= 4 && std_ <= 5 && hq == 61 && wall == 240);
    }
    // another model, quality or lookahead while a tone sounds: no click
    {
        const auto flung = [&](int from, const char* id, double to) {
            start(from);
            Sound a(1.0), b(0.5);
            sine(a, 200, 0, 2, 0.1);
            for (std::size_t i = 0; i < b.l.size(); ++i) b.l[i] = b.r[i] = static_cast<float>(0.1 * std::sin(tau * 200.0 * static_cast<double>(i + a.l.size()) / 48000.0));
            r.run(a), r.set(id, to), r.run(b);
            const auto steepest = [](const std::vector<float>& x, std::size_t f) { double m = 0; for (std::size_t i = f + 1; i < x.size(); ++i) m = std::max(m, std::fabs(static_cast<double>(x[i] - x[i - 1]))); return m; };
            const double was = std::max(steepest(a.l, a.l.size() / 2), steepest(b.l, b.l.size() / 2));
            const double now = std::max(steepest(b.l, 0), std::fabs(static_cast<double>(b.l[0] - a.l.back())));
            if (now > 1.6 * was) {
                std::size_t w = 1;
                for (std::size_t i = 1; i < b.l.size(); ++i) if (std::fabs(b.l[i] - b.l[i - 1]) > std::fabs(b.l[w] - b.l[w - 1])) w = i;
                std::printf("%s from model %d: a step of %.4f at sample %zu, %.4f without\n", id, from, now, w, was);
            }
            return now <= 1.6 * was;
        };
        for (const auto& [from, id, to] : {std::tuple{0, "mode", 2.0}, {2, "mode", 4.0}, {3, "mode", 7.0}, {7, "mode", 0.0}, {0, "quality", 2.0}, {0, "quality", 0.0}, {0, "look", 0.5}, {0, "voice", 1.0 / 7}}) CHECK(flung(from, id, to));
    }
    // silence stays silent, but for what a model hisses; what is no number does not stay
    for (const int m : {0, 3, 4, 13}) {
        start(m);
        Sound s(0.5);
        r.run(s);
        CHECK(peak(s.l, 0, 0.5) < 1e-4);
        Sound bad(0.5), after(1.5);
        sine(bad, 440, 0, 0.5, 0.3), bad.l[1000] = NAN, bad.r[2000] = INFINITY, r.run(bad);
        CHECK(peak(bad.l, 0, 0.5) < 20.0);
        sine(after, 440, 0, 1.5, 0.05), r.run(after);
        CHECK(level(after.l, 1.0, 1.4) > 0.01 && peak(after.r, 1.0, 1.4) < 1.0);
    }

    std::printf(failures ? "%d FAILED\n" : "test_fcomp: all passed\n", failures);
    return failures ? 1 : 0;
}
