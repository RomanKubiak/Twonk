// SPDX-License-Identifier: GPL-3.0-or-later
/// @file test_openrig.cpp
/// @brief The OPENRIG's pedals (src/MIXER/OPENRIG): against openrig-fx's own reference renders, under
///        settings thrown at random, and the cell against the pedals.
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "CELLS/CellHost.hpp"
#include "MIXER/OPENRIG/Pedals.hpp"

static int failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), ++failures; \
    } while (0)

namespace {

constexpr double rate = 48000.0;
constexpr unsigned int frames = 128;
using Signal = std::vector<float>;

struct Golden {
    const char* name;
    std::array<float, 200> at;
};
const Golden goldens[] = {
#include "openrig_golden.inc"
};

/// @brief Upstream's test signal, its random numbers too: two plucked strings, cut after 1.5 s.
Signal guitar()
{
    const std::size_t n = 96000;
    const auto pluck = [&](float freq, float level, float decay) {
        std::uint32_t seed = 0x5eed;
        Signal ring(static_cast<std::size_t>(std::round(48000.0f / freq))), out(n);
        for (float& v : ring) {
            seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
            v = 2.0f * (static_cast<float>(seed >> 8) / 16777216.0f) - 1.0f;
        }
        const float loss = std::pow(10.0f, -3.0f * static_cast<float>(ring.size()) / (decay * 48000.0f));
        float prev = 0.0f, peak = 0.0f;
        for (std::size_t i = 0; i < n; ++i) {
            float& cell = ring[i % ring.size()];
            const float x = cell;
            cell = loss * 0.5f * (x + prev);
            prev = out[i] = x;
            peak = std::max(peak, std::fabs(x));
        }
        for (float& v : out) v *= level / peak;
        return out;
    };
    const Signal a = pluck(110.0f, 0.6f, 1.5f), b = pluck(164.8f, 0.4f, 1.2f);
    Signal s(n, 0.0f);
    for (std::size_t i = 0; i < 72000; ++i) s[i] = 0.3f * (a[i] + b[i]);
    return s;
}

template <class Pedal>
Signal render(const Signal& in, const typename Pedal::Settings& s)
{
    Pedal p;
    p.prepare(rate);
    p.reset();
    Signal out(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (i % frames == 0) p.set(s);
        out[i] = p.process(in[i]);
    }
    return out;
}

template <class Pedal>
void golden(std::size_t which, const Signal& in, const typename Pedal::Settings& s)
{
    const Signal out = render<Pedal>(in, s);
    float worst = 0.0f;
    for (std::size_t i = 0; i < 200; ++i) worst = std::max(worst, std::fabs(out[479 + 480 * i] - goldens[which].at[i]));
    std::printf("%-32s worst %.2g\n", goldens[which].name, static_cast<double>(worst));
    CHECK(worst < 2e-5f);   // upstream's own tolerance
}

struct Random {
    unsigned int seed = 1;
    float next() { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f; }
    float in(float a, float b) { return a + (b - a) * next(); }
    int below(int n) { return std::min(n - 1, static_cast<int>(next() * static_cast<float>(n))); }
};

/// @brief Noise up to +12 dB through settings that jump every few blocks: finite, and it settles.
template <class Pedal, class Draw>
void anything(const char* name, double sampleRate, float limit, Draw draw)
{
    Random r;
    Pedal p;
    p.prepare(sampleRate);
    p.reset();
    float worst = 0.0f;
    bool finite = true;
    for (int b = 0; b < 600; ++b) {
        const typename Pedal::Settings s = draw(r);
        if (b % 4 == 0) p.set(s);
        for (unsigned int i = 0; i < frames; ++i) {
            const float y = p.process(r.in(-4.0f, 4.0f));
            finite = finite && std::isfinite(y);
            worst = std::max(worst, std::fabs(y));
        }
    }
    float rest = 0.0f;
    for (int i = 0; i < 96000; ++i) {
        const float y = p.process(0.0f);
        if (i > 90000) rest = std::max(rest, std::fabs(y));
    }
    std::printf("%s at %.0f Hz, anything: worst %.2f, at rest %.2g\n", name, sampleRate, static_cast<double>(worst), static_cast<double>(rest));
    CHECK(finite && worst < limit && rest < 1e-5f);
}

template <class F>
bool waitFor(F done, int ms)
{
    for (int i = 0; i < ms; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return done();
}

}  // namespace

int main()
{
    const Signal in = guitar();
    CHECK(std::size(goldens) == 17);

    // every preset of upstream's against its render
    {
        using G = orx::GreenDrive;
        const G::Settings green[] = {{0, 50, 5, 6, 0}, {0, 55, 250, 9, 0}, {50, 50, 5, 0, 0}, {80, 60, 5, 0, 0}, {40, 40, 5, 0, 1}, {70, 55, 5, -2, 2}};
        using D = orx::Drive;
        const D::Settings drive[] = {{0, 60, 55, 0, 0}, {1, 25, 55, 0, 2}, {1, 70, 60, -3, 0}, {2, 45, 60, -2, 0}, {2, 85, 45, 0, 0}, {3, 80, 50, 0, 0}};
        using B = orx::BlackDist;
        const B::Settings black[] = {{30, 60, 0, 0}, {60, 50, 0, 0}, {90, 40, -2, 0}, {70, 55, 0, 1}, {80, 35, 0, 2}};
        std::size_t i = 0;
        for (const G::Settings& s : green) golden<G>(i++, in, s);
        for (const D::Settings& s : drive) golden<D>(i++, in, s);
        for (const B::Settings& s : black) golden<B>(i++, in, s);
    }

    for (double sampleRate : {44100.0, 48000.0, 96000.0}) {
        anything<orx::GreenDrive>("green", sampleRate, 40.0f, [](Random& r) {
            return orx::GreenDrive::Settings{r.in(0, 100), r.in(0, 100), r.in(5, 700), r.in(-24, 12), r.below(3)};
        });
        anything<orx::Drive>("drive", sampleRate, 400.0f, [](Random& r) {
            return orx::Drive::Settings{r.below(4), r.in(0, 100), r.in(0, 100), r.in(-12, 12), r.in(-24, 12)};
        });
        anything<orx::BlackDist>("black", sampleRate, 10.0f, [](Random& r) {
            return orx::BlackDist::Settings{r.in(0, 100), r.in(0, 100), r.in(-24, 12), r.below(3)};
        });
    }

    // the cell: its texts, a pedal alone, all three in a row, the board empty, the two channels
    {
        CellHost host("openrig", "./openrig_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        const auto says = [&](const char* id, float v, const char* want) {
            host.setParam(0, host.paramIndex(id), v);
            // the cell writes its texts when it next looks at the values
            const bool ok = waitFor([&] { return host.paramText(0, host.paramIndex(id), text, sizeof text) && std::strcmp(text, want) == 0; }, 1000);
            if (!ok) std::printf("%s: \"%s\", not \"%s\"\n", id, text, want);
            return ok;
        };
        CHECK(says("green.tight", 100.0f, "700 Hz") && says("green.tight", 0.0f, "5.0 Hz"));
        CHECK(says("drive.level", -6.0f, "-6.0 dB") && says("drive.level", 0.0f, "0 dB"));
        CHECK(says("drive.mode", 3.0f, "FUZZ") && says("drive.mode", 1.0f, "OVERDRIVE"));
        CHECK(says("black.dist", 50.0f, "50%"));

        const auto run = [&](const Signal& left, const Signal& right, Signal& outL, Signal& outR) {
            outL = left, outR = right;
            for (std::size_t i = 0; i + frames <= left.size(); i += frames) {
                CellHost::BlockOptions o;
                o.deadlineNs = CellHost::nowNs() + 1000000000;
                CHECK(host.process(0, outL.data() + i, outR.data() + i, frames, {}, o));
            }
        };
        const auto set = [&](const char* id, float v) { host.setParam(0, host.paramIndex(id), v); };
        // past the footswitch's 10 ms; as far as whole blocks go
        const auto apart = [&](const Signal& a, const Signal& b, std::size_t from = 4800) {
            float worst = 0.0f;
            for (std::size_t i = from; i < a.size() / frames * frames; ++i) worst = std::max(worst, std::fabs(a[i] - b[i]));
            return worst;
        };
        Signal l, r;
        // as it comes: BLACK alone, in the middle
        run(in, in, l, r);
        float worst = std::max(apart(l, render<orx::BlackDist>(in, {})), apart(r, l, 0));
        std::printf("the cell, BLACK: worst %.2g\n", static_cast<double>(worst));
        CHECK(worst < 1e-5f);

        set("black.on", 0.0f);
        run(in, in, l, r);
        CHECK(apart(l, in) < 1e-6f && apart(r, in) < 1e-6f);

        set("green.on", 1.0f), set("drive.on", 1.0f), set("black.on", 1.0f);
        run(in, in, l, r);
        worst = apart(l, render<orx::BlackDist>(render<orx::Drive>(render<orx::GreenDrive>(in, {}), {}), {}), 24000);
        std::printf("the cell, all three: worst %.2g\n", static_cast<double>(worst));
        CHECK(worst < 1e-3f);   // the footswitches' fade at the start stays a little in the filters

        // INPUT drives it harder, not louder; MIX at 0 is the input
        set("green.on", 0.0f), set("drive.on", 0.0f), set("black.on", 0.0f), set("input", 18.0f);
        run(in, in, l, r);
        CHECK(apart(l, in) < 1e-5f);
        set("input", 0.0f), set("black.on", 1.0f), set("mix", 0.0f);
        run(in, in, l, r);
        CHECK(apart(l, in) < 1e-6f);
        set("mix", 100.0f);

        // two channels apart: each its own, the silent one silent
        Signal half(in.size(), 0.0f);
        run(in, half, l, r);
        float other = 0.0f;
        for (std::size_t i = 48000; i < r.size(); ++i) other = std::max(other, std::fabs(r[i]));
        std::printf("the cell, left only: the right one %.2g\n", static_cast<double>(other));
        CHECK(other < 1e-4f && apart(l, render<orx::BlackDist>(in, {}), 24000) < 1e-4f);
        CHECK(host.lateBlocks() == 0);
    }

    if (failures == 0) std::printf("test_openrig: all passed\n");
    return failures == 0 ? 0 : 1;
}
