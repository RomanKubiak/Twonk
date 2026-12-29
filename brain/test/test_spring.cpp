// The spring tank on the bench: its tail against DECAY, the first return against LENGTH,
// stability at the extremes, and what it costs at each rate divider.
#include "MIXER/SPRING/Spring.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

constexpr float rate = 48000.0f;
int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::vector<float> defaults()
{
    std::vector<float> v(spring::paramCount, 0.0f);
    v[spring::length] = 0.5f;
    v[spring::decay] = 0.6f;
    v[spring::damp] = 0.69f;
    v[spring::shape] = 0.9f;
    v[spring::scatter] = 0.5f;
    v[spring::chaos] = 0.2f;
    v[spring::tone] = 0.5f;
    v[spring::width] = 0.7f;
    v[spring::drive] = 0.2f;
    v[spring::predelay] = 0.0f;
    v[spring::mix] = 1.0f;
    v[spring::shake] = 0.0f;
    return v;
}

/// @brief Run @p seconds through @p tank, @p input (mono, may be shorter: silence after) into both sides.
void run(spring::Tank& tank, const std::vector<float>& v, const std::vector<float>& input, float seconds,
         std::vector<float>& l, std::vector<float>& r)
{
    const std::size_t total = static_cast<std::size_t>(seconds * rate);
    l.assign(total, 0.0f);
    r.assign(total, 0.0f);
    for (std::size_t i = 0; i < total && i < input.size(); ++i) l[i] = r[i] = input[i];
    for (std::size_t at = 0; at < total; at += 256) {
        const unsigned int n = static_cast<unsigned int>(std::min<std::size_t>(256, total - at));
        tank.process(l.data() + at, r.data() + at, n, v.data());
    }
}

/// @brief Energy, dB, of both sides over [from, to) seconds.
double energyDb(const std::vector<float>& l, const std::vector<float>& r, float from, float to)
{
    double e = 0.0;
    const std::size_t a = static_cast<std::size_t>(from * rate), b = std::min(l.size(), static_cast<std::size_t>(to * rate));
    for (std::size_t i = a; i < b; ++i) e += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
    return 10.0 * std::log10(e / static_cast<double>(b - a) + 1e-30);
}

bool finite(const std::vector<float>& x, float bound)
{
    for (float s : x)
        if (!std::isfinite(s) || std::fabs(s) > bound) return false;
    return true;
}

}  // namespace

int main()
{
    spring::Tank tank;
    tank.prepare(rate);
    std::vector<float> l, r;
    std::vector<float> impulse(1, 1.0f);

    std::printf("tail and first return (impulse, defaults)\n");
    {
        std::vector<float> v = defaults();
        for (float decay : {0.3f, 0.6f, 0.85f}) {
            v[spring::decay] = decay;
            tank.reset();
            run(tank, v, impulse, 6.0f, l, r);
            const double t60 = spring::decaySeconds(decay);
            // the slope between two windows well inside the tail
            const float a = 0.25f, b = std::min(0.25f + 0.5f * static_cast<float>(t60), 5.0f);
            const double slope = (energyDb(l, r, b, b + 0.1f) - energyDb(l, r, a, a + 0.1f)) / (b - a);
            const double measured = -60.0 / slope;
            std::printf("    DECAY %.2fs: tail falls %.1f dB/s, RT60 %.2fs (divider %d)\n", t60, slope, measured, tank.divider());
            char what[96];
            std::snprintf(what, sizeof what, "RT60 within 0.5x .. 1.3x of %.2fs", t60);
            check(measured > 0.5 * t60 && measured < 1.3 * t60, what);
        }
        // the first return: the springs' length, give or take their spread and the chirp
        v = defaults();
        tank.reset();
        run(tank, v, impulse, 1.0f, l, r);
        std::size_t first = 0;
        float peak = 0.0f;
        for (float s : l) peak = std::max(peak, std::fabs(s));
        for (std::size_t i = 0; i < l.size(); ++i)
            if (std::fabs(l[i]) > 0.25f * peak) { first = i; break; }
        const float len = spring::lengthSeconds(v[spring::length]);
        std::printf("    LENGTH %.0f ms: first return at %.1f ms\n", len * 1000.0, first * 1000.0 / rate);
        check(first > 0.6f * len * rate && first < 1.5f * len * rate, "first return near LENGTH");
    }

    std::printf("level (noise burst, defaults)\n");
    {
        std::vector<float> noise(static_cast<std::size_t>(rate * 0.5f));
        std::uint32_t s = 1;
        for (float& x : noise) { s = s * 1664525u + 1013904223u; x = 0.25f * (static_cast<float>(s >> 8) / 8388608.0f - 1.0f); }
        std::vector<float> v = defaults();
        tank.reset();
        run(tank, v, noise, 2.0f, l, r);
        const double dry = energyDb(std::vector<float>(noise), std::vector<float>(noise), 0.0f, 0.5f);
        const double wet = energyDb(l, r, 0.1f, 0.5f);
        std::printf("    dry %.1f dB, wet %.1f dB\n", dry, wet);
        check(std::fabs(wet - dry) < 9.0, "wet within 9 dB of dry");
    }

    std::printf("stability\n");
    {
        std::vector<float> noise(static_cast<std::size_t>(rate * 2.0f));
        std::uint32_t s = 7;
        for (float& x : noise) { s = s * 1664525u + 1013904223u; x = 0.9f * (static_cast<float>(s >> 8) / 8388608.0f - 1.0f); }
        std::vector<float> v = defaults();
        v[spring::decay] = 1.0f;
        v[spring::drive] = 1.0f;
        v[spring::chaos] = 1.0f;
        v[spring::scatter] = 1.0f;
        for (float damp : {0.0f, 0.5f, 1.0f}) {
            for (float shape : {0.0f, 1.0f}) {
                v[spring::damp] = damp;
                v[spring::shape] = shape;
                tank.reset();
                run(tank, v, noise, 8.0f, l, r);
                char what[96];
                std::snprintf(what, sizeof what, "loud, DECAY 10s, DRIVE full, DAMP %.1f SHAPE %.0f: finite, bounded", damp, shape);
                check(finite(l, 8.0f) && finite(r, 8.0f), what);
            }
        }
        // DAMP swept through every divider while it rings, LENGTH and SHAKE moving
        v = defaults();
        tank.reset();
        bool ok = true;
        std::vector<float> bl(256), br(256);
        for (int block = 0; block < 2000; ++block) {
            const float t = static_cast<float>(block) / 2000.0f;
            v[spring::damp] = 0.5f + 0.5f * std::sin(t * 40.0f);
            v[spring::length] = 0.5f + 0.5f * std::sin(t * 13.0f);
            v[spring::shake] = (block / 100) % 2 ? 1.0f : 0.0f;
            for (unsigned int i = 0; i < 256; ++i) bl[i] = br[i] = block < 20 ? noise[block * 256 + i] : 0.0f;
            tank.process(bl.data(), br.data(), 256, v.data());
            ok = ok && finite(bl, 8.0f) && finite(br, 8.0f);
        }
        check(ok, "DAMP and LENGTH swept, SHAKE knocking: finite, bounded");
        // silence after a reset
        tank.reset();
        std::vector<float> none;
        run(tank, defaults(), none, 0.5f, l, r);
        check(energyDb(l, r, 0.0f, 0.5f) < -200.0, "silent after reset");
    }

    std::printf("cost (one unit, ringing)\n");
    {
        std::vector<float> v = defaults();
        for (float damp : {0.0f, 0.69f, 0.85f, 1.0f}) {
            v[spring::damp] = damp;
            tank.reset();
            std::vector<float> bl(256, 0.1f), br(256, -0.1f);
            tank.process(bl.data(), br.data(), 256, v.data());
            const auto t0 = std::chrono::steady_clock::now();
            const int blocks = static_cast<int>(rate) * 5 / 256;
            for (int i = 0; i < blocks; ++i) tank.process(bl.data(), br.data(), 256, v.data());
            const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("    DAMP %5.0f Hz (divider %d): %.2f ms per second of audio\n", spring::dampHz(damp), tank.divider(), s / 5.0 * 1000.0);
        }
    }

    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
