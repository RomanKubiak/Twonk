// PARTIALS, the additive synth: pitch, the spectrum's controls, no aliasing, the envelope,
// the outside levels (FEEDBACK) - and what eight voices of 128 partials cost.
#include "DRONE/Additive.hpp"

#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

constexpr unsigned rate = 48000, blockN = 256;

static std::vector<float> run(Additive& a, float seconds, float keep)
{
    std::vector<float> out, l(blockN), r(blockN);
    const int blocks = static_cast<int>(seconds * rate / blockN);
    const int from = blocks - static_cast<int>(keep * rate / blockN);
    for (int b = 0; b < blocks; ++b) {
        a.render(l.data(), r.data(), blockN);
        if (b >= from) out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

/// @brief The level of @p hz in @p x (a single-bin DFT, Hann windowed).
static float bin(const std::vector<float>& x, float hz)
{
    std::complex<double> acc = 0;
    const std::size_t n = x.size();
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2 * M_PI * static_cast<double>(i) / static_cast<double>(n - 1));
        acc += std::polar(static_cast<double>(x[i]) * w, -2 * M_PI * hz * static_cast<double>(i) / rate);
    }
    return static_cast<float>(std::abs(acc) / static_cast<double>(n) * 4.0);
}

static float rms(const std::vector<float>& x)
{
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return x.empty() ? 0.0f : static_cast<float>(std::sqrt(s / static_cast<double>(x.size())));
}

static Additive* fresh()
{
    static Additive a;
    a.prepare(rate);
    for (int k = 0; k < Additive::knobCount; ++k) a.set(k, Additive::spec(k).def);
    a.set(Additive::shimmer, 0.0f);
    a.set(Additive::damp, 0.0f);
    a.set(Additive::bright, 0.0f);
    a.set(Additive::attack, 0.0f);
    a.set(Additive::sustain, 1.0f);
    a.on = true;
    for (int n = 0; n < Additive::maxPartials; ++n) a.setExternal(n, 1.0f);
    return &a;
}

int main()
{
    {
        Additive& a = *fresh();
        a.noteOn(45, 100);   // A2, 110 Hz
        const std::vector<float> x = run(a, 0.5f, 0.25f);
        const float h1 = bin(x, 110), h2 = bin(x, 220), h3 = bin(x, 330), off = bin(x, 165);
        ck("A2: its partials at 110, 220, 330 Hz", h1 > 0.01f && h2 > 0.005f && h3 > 0.003f);
        ck("nothing between them", off < 0.05f * h1);
        ck("TILT 1: the 2nd partial about half the 1st", h2 / h1 > 0.35f && h2 / h1 < 0.65f);
        a.set(Additive::oddEven, 0.0f);   // only odd
        const std::vector<float> o = run(a, 0.3f, 0.25f);
        ck("ODD/EVEN at odd: the 2nd partial gone, the 3rd there", bin(o, 220) < 0.05f * bin(o, 330));
        a.set(Additive::oddEven, 0.5f);
        a.set(Additive::tilt, 0.0f);
        const std::vector<float> flat = run(a, 0.3f, 0.25f);
        a.set(Additive::tilt, 1.0f);
        const std::vector<float> steep = run(a, 0.3f, 0.25f);
        ck("TILT down brightens (the 8th partial against the 1st)", bin(flat, 880) / bin(flat, 110) > 4.0f * bin(steep, 880) / bin(steep, 110));
        a.set(Additive::tilt, 0.5f);
        a.set(Additive::stretch, 1.0f);
        const std::vector<float> st = run(a, 0.5f, 0.25f);
        // the 16th partial of 128 moves (16/128)^2 of 1200 cents' worth: 1760 Hz up by a few Hz
        ck("STRETCH: the 16th partial pushed off 1760 Hz", bin(st, 1760) < 0.5f * bin(x, 1760));
        a.set(Additive::stretch, 0.5f);
        a.noteOff(45);
        run(a, 1.5f, 0.1f);
        ck("released: silent", rms(run(a, 0.2f, 0.1f)) < 1e-4f);
    }
    {
        Additive& a = *fresh();
        a.set(Additive::partials, 1.0f);
        a.set(Additive::tilt, 0.0f);   // flat: the top partials as loud as the bottom
        a.noteOn(100, 127);            // E7, 2637 Hz: from the 10th partial on, past Nyquist
        const std::vector<float> x = run(a, 0.4f, 0.25f);
        float alias = 0.0f;
        for (float hz = 200.0f; hz < 2400.0f; hz += 37.0f) alias = std::max(alias, bin(x, hz));
        ck("a high note with flat partials: no aliases below it", alias < 0.01f * bin(x, 2637.0f));
        a.noteOff(100);
    }
    {
        Additive& a = *fresh();
        a.set(Additive::feedback, 1.0f);
        a.setExternal(1, 0.0f);   // the 2nd partial taken away from outside
        a.noteOn(45, 100);
        const std::vector<float> x = run(a, 0.4f, 0.25f);
        ck("FEEDBACK full: an outside 0 silences its partial", bin(x, 220) < 0.05f * bin(x, 330));
        ck("the screen sees the spectrum", a.partialShown(0) > 0.5f && a.partialShown(1) < 0.05f && std::fabs(a.fundamentalShown() - 110.0f) < 0.5f);
        a.allNotesOff();
    }
    {
        Additive& a = *fresh();
        a.set(Additive::damp, 1.0f);
        a.noteOn(45, 100);
        const std::vector<float> early = run(a, 0.1f, 0.08f);
        const std::vector<float> late = run(a, 1.0f, 0.08f);
        ck("DAMP: the high partials die first", bin(late, 880) / bin(late, 110) < 0.3f * bin(early, 880) / bin(early, 110));
        a.allNotesOff();
    }
    {
        // the cost: eight voices of 128 partials, low notes (all of them below Nyquist)
        Additive& a = *fresh();
        a.set(Additive::partials, 1.0f);
        a.set(Additive::shimmer, 0.5f);
        for (int v = 0; v < 8; ++v) a.noteOn(28 + v * 3, 100);
        run(a, 0.1f, 0.0f);
        const auto t0 = std::chrono::steady_clock::now();
        run(a, 2.0f, 0.0f);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("8 voices x 128 partials: %.1f %% of one core (%.3f s for 2 s)\n", took / 2.0 * 100.0, took);
        ck("rendered", took > 0.0);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall ok\n", fails);
    return fails ? 1 : 0;
}
