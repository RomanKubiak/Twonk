#pragma once
// An insert's cell through CellHost, for its test: values set by name, blocks run in time with a tempo, and what
// there is to measure in what comes out.
#include "CELLS/CellHost.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace rig {

inline int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++rig::failures;                                                  \
        }                                                                     \
    } while (0)

constexpr unsigned int frames = 256;

struct Sound {
    std::vector<float> l, r;
    explicit Sound(double seconds) : l((static_cast<std::size_t>(seconds * 48000.0) + frames - 1) / frames * frames), r(l.size()) {}
};

struct Rig {
    CellHost host;
    std::unique_ptr<cell::Descriptor> d = std::make_unique<cell::Descriptor>();
    double beat = 0.0, tempo = 120.0;
    bool running = true;

    explicit Rig(const std::string& name) : host(name, "./" + name + "_test", 0)
    {
        for (int i = 0; i < 1000 && !host.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHECK(host.live());
        host.setSynchronous(true);
        CHECK(host.descriptor(*d));
    }
    void set(const std::string& id, double v)
    {
        const int i = host.paramIndex(id);
        if (i < 0) std::printf("no value %s\n", id.c_str()), ++failures;
        else host.setParam(0, i, static_cast<float>(v));
    }
    void fresh()
    {
        for (unsigned i = 0; i < d->paramCount; ++i) host.setParam(0, static_cast<int>(i), d->params[i].def);
        beat = 0.0;
        host.restartPipe(0);
    }
    void run(Sound& s, const Sound* side = nullptr)
    {
        bool ok = true;
        for (std::size_t i = 0; i + frames <= s.l.size(); i += frames) {
            cell::Transport t{};
            t.beat = beat, t.tempo = tempo, t.beatsPerFrame = tempo / 60.0 / 48000.0, t.flags = running ? cell::transportRunning : 0u;
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 2000000000;
            if (side) sidechain(o, &side->l[i], &side->r[i]);
            ok = host.process(0, &s.l[i], &s.r[i], frames, t, o) && ok;
            beat += t.beatsPerFrame * frames;
        }
        CHECK(ok);
    }

private:
    static void sidechain(CellHost::BlockOptions& o, const float* l, const float*) { o.sidechain = l; }
};

inline double level(const std::vector<float>& x, double from, double upto)   ///< rms, between two times
{
    double sum = 0.0;
    const auto a = static_cast<std::size_t>(from * 48000.0), b = std::min(x.size(), static_cast<std::size_t>(upto * 48000.0));
    for (std::size_t i = a; i < b; ++i) sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return std::sqrt(sum / static_cast<double>(std::max<std::size_t>(b - a, 1)));
}
inline double peak(const std::vector<float>& x, double from, double upto)
{
    double p = 0.0;
    for (auto i = static_cast<std::size_t>(from * 48000.0); i < x.size() && i < static_cast<std::size_t>(upto * 48000.0); ++i)
        p = std::isfinite(x[i]) ? std::max(p, std::fabs(static_cast<double>(x[i]))) : 1e9;
    return p;
}
inline double tone(const std::vector<float>& x, double from, double upto, double hz)   ///< a sine's amplitude at @p hz
{
    double a = 0.0, b = 0.0, w = 0.0;
    const auto first = static_cast<std::size_t>(from * 48000.0), n = static_cast<std::size_t>((upto - from) * 48000.0);
    for (std::size_t i = 0; i < n; ++i) {
        const double p = 6.283185307179586 * hz * static_cast<double>(i) / 48000.0, g = 0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i) / static_cast<double>(n));
        a += g * static_cast<double>(x[first + i]) * std::cos(p), b += g * static_cast<double>(x[first + i]) * std::sin(p), w += g;
    }
    return 2.0 * std::sqrt(a * a + b * b) / w;
}
inline double dB(double x) { return 20.0 * std::log10(x + 1e-12); }

}  // namespace rig
