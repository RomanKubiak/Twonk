// The GRAINS insert: the granulator on the bench (src/MIXER/GRAINS/Granulator.hpp) - where grains play
// from, their pitch and direction, FREEZE, the clock and the grid, the limiter - then the cell
// against it, sample for sample.
#include "CELLS/CellHost.hpp"
#include "MIXER/GRAINS/Granulator.hpp"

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
constexpr double pace = 120.0 / 60.0 / 48000.0;
using namespace grains;
using Values = std::array<float, paramCount>;
using Signal = std::vector<float>;

/// @brief Grains alone, all from one place.
Values plain()
{
    Values v = defaults;
    v[pPan] = 0.0f;
    v[pDrift] = 0.0f;
    v[pPosition] = 0.0f;
    v[pMix] = 1.0f;
    return v;
}

/// @brief Run @p in through, mono into both sides; what comes out on the left.
Signal run(Granulator& g, const Signal& in, const Values& v, std::size_t from = 0)
{
    Signal l = in, r = in;
    for (std::size_t i = 0; i + frames <= l.size(); i += frames) g.process(&l[i], &r[i], frames, v.data(), static_cast<double>(from + i) * pace, pace);
    return l;
}

Signal sine(double hz, float seconds)
{
    Signal x(static_cast<std::size_t>(seconds * rate / frames) * frames);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(0.3 * std::sin(2 * M_PI * hz * static_cast<double>(i) / rate));
    return x;
}

float peak(const Signal& x, std::size_t from, std::size_t to)
{
    float m = 0.0f;
    for (std::size_t i = from; i < std::min(to, x.size()); ++i) m = std::max(m, std::fabs(x[i]));
    return m;
}

/// @brief The share of the signal's power within a semitone of @p hz.
double share(const Signal& x, double hz, std::size_t from)
{
    const std::size_t n = std::min<std::size_t>(x.size() - from, 24000);
    double near = 0, all = 1e-12;
    for (double f = 100; f < 2400; f += 2) {
        double re = 0, im = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const double w = 0.5 - 0.5 * std::cos(2 * M_PI * static_cast<double>(i) / static_cast<double>(n));
            re += w * x[from + i] * std::cos(2 * M_PI * f * static_cast<double>(i) / rate);
            im += w * x[from + i] * std::sin(2 * M_PI * f * static_cast<double>(i) / rate);
        }
        const double p = re * re + im * im;
        all += p;
        if (std::fabs(12 * std::log2(f / hz)) < 1.0) near += p;
    }
    return near / all;
}

bool waitFor(const std::function<bool()>& f, int ms)
{
    for (int i = 0; i < ms; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return f();
}

}  // namespace

int main()
{
    // the envelopes: nothing at the ends, one at the peak, and every shape between is whole too
    for (float s = 0.0f; s <= 2.0f; s += 0.1f) {
        float most = 0.0f, jump = 0.0f, last = 0.0f;
        for (int i = 0; i <= 1000; ++i) {
            const float e = envelope(s, static_cast<float>(i) / 1000.0f);
            most = std::max(most, e);
            jump = std::max(jump, std::fabs(e - last));
            last = e;
        }
        CHECK(most > 0.98f && most <= 1.0f && jump < 0.02f && last == 0.0f);
    }
    CHECK(std::fabs(beatsPerGrain(4, 0) - 1.0) < 1e-12 && std::fabs(beatsPerGrain(3, 1) - 0.75) < 1e-12 && std::fabs(beatsPerGrain(4, 2) - 2.0 / 3.0) < 1e-12);

    // the pitch, either way round
    for (float st : {-12.0f, 0.0f, 7.0f, 24.0f})
        for (float reverse : {0.0f, 1.0f}) {
            Granulator g;
            g.prepare(rate);
            Values v = plain();
            v[pPitch] = st;
            v[pReverse] = reverse;
            v[pJitter] = 1.0f;
            const double hz = 300.0 * std::exp2(st / 12.0), s = share(run(g, sine(300.0, 1.5f), v), hz, 40000);
            std::printf("grains: %+3.0f st%s: %.2f of the power there\n", static_cast<double>(st), reverse > 0 ? " reversed" : "", s);
            CHECK(s > 0.8);
        }

    // POSITION: a click a second ago is heard now, and not before
    {
        Granulator g;
        g.prepare(rate);
        Values v = plain();
        v[pPosition] = 0.1f;   // a second
        v[pDensity] = 1.0f;
        Signal in(96000 / frames * frames, 0.0f);
        for (std::size_t i = 9600; i < 9700; ++i) in[i] = 0.5f;
        const Signal out = run(g, in, v);
        CHECK(peak(out, 0, 57000) == 0.0f);
        CHECK(peak(out, 57600, 57900) > 0.05f);
        CHECK(peak(out, 58200, out.size()) == 0.0f);
    }

    // FREEZE: the tone goes on over silence for as long as it is held, and goes when it is let go
    {
        Granulator g;
        g.prepare(rate);
        Values v = plain();
        run(g, sine(300.0, 1.0f), v);
        v[pFreeze] = 1.0f;
        const Signal silence(48000 * 30 / frames * frames, 0.0f);   // longer than the history
        const Signal held = run(g, silence, v);
        CHECK(peak(held, held.size() - 24000, held.size()) > 0.1f);
        v[pFreeze] = 0.0f;
        const Signal gone = run(g, silence, v);
        CHECK(peak(gone, 48000, gone.size()) == 0.0f);
    }

    // when grains start: DENSITY's rate, CHANCE's share of it, MUTE none, SYNC the grid's
    {
        const Signal in = sine(300.0, 10.0f);
        const auto count = [&](const Values& v) {
            Granulator g;
            g.prepare(rate);
            run(g, in, v);
            return static_cast<double>(g.started());
        };
        Values v = plain();
        const double all = count(v), want = 10.0 * static_cast<double>(grainsPerSecond(v[pDensity], lengthMs(v[pLength])));
        std::printf("grains: %.0f in ten seconds (%.0f asked)\n", all, want);
        CHECK(std::fabs(all - want) < 2.0);
        v[pChance] = 0.5f;
        CHECK(std::fabs(count(v) / all - 0.5) < 0.12);
        v[pMute] = 1.0f;
        CHECK(count(v) == 0.0);
        v = plain();
        v[pSync] = 1.0f;
        v[pNote] = 2.0f;   // sixteenths at 120: eight a second
        CHECK(std::fabs(count(v) - 80.0) <= 1.0);
        v[pRhythm] = 2.0f;
        CHECK(std::fabs(count(v) - 120.0) <= 1.0);
    }

    // anything in, at any setting moved every block, with blocks of any length: bounded; and grains
    // at their thickest with the most feedback never run away
    {
        Granulator g;
        g.prepare(rate);
        unsigned int seed = 1;
        const auto next = [&] { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f; };
        float worst = 0.0f;
        bool finite = true;
        int most = 0;
        for (int b = 0; b < 4000; ++b) {
            Values v;
            for (std::size_t i = 0; i < v.size(); ++i) v[i] = next();
            v[pNote] *= 6.0f, v[pRhythm] *= 2.0f, v[pShape] *= 2.0f, v[pPitch] = v[pPitch] * 48.0f - 24.0f;
            Signal l(1 + static_cast<std::size_t>(next() * 2047.0f)), r(l.size());
            for (std::size_t i = 0; i < l.size(); ++i) l[i] = 2 * next() - 1, r[i] = 2 * next() - 1;
            g.process(l.data(), r.data(), static_cast<unsigned int>(l.size()), v.data(), b * 0.1, pace);
            for (std::size_t i = 0; i < l.size(); ++i) finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]), worst = std::max(worst, std::fabs(l[i]));
            most = std::max(most, g.active());
        }
        CHECK(finite && worst <= 1.0f && most <= voices);
        Values v = plain();
        v[pDensity] = v[pFeedback] = 1.0f;
        v[pLength] = 1.0f;
        v[pGain] = v[pLevel] = 1.5f;
        v[pPitch] = -24.0f;
        g.reset();
        const Signal loud = run(g, sine(300.0, 20.0f), v);
        std::printf("grains: at their thickest %.2f, %d grains\n", static_cast<double>(peak(loud, 0, loud.size())), g.active());
        CHECK(peak(loud, 0, loud.size()) <= 1.5f && g.active() > voices / 2);
    }

    // the cell: its scan, its texts, and the granulator's output sample for sample
    {
        std::string json;
        char buf[512];
        FILE* p = popen("./grains_test --describe", "r");
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"grains\"") != std::string::npos && json.find("\"category\":\"granular\"") != std::string::npos);
        CellHost host("grains", "./grains_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("length"), text, sizeof text) && std::strcmp(text, "200 ms") == 0);
        CHECK(host.paramText(0, host.paramIndex("note"), text, sizeof text) && std::strcmp(text, "1/8") == 0);
        // the values and their names stand in the same order
        CHECK(host.paramIndex("freeze") == pFreeze && host.paramIndex("pan") == pPan && host.paramIndex("mix") == pMix && host.paramIndex("mute") == pMute);
        Granulator g;
        g.prepare(rate);
        const Signal in = sine(330.0, 2.0f);
        float worst = 0.0f;
        for (std::size_t i = 0; i + frames <= in.size(); i += frames) {
            Signal l(in.begin() + static_cast<std::ptrdiff_t>(i), in.begin() + static_cast<std::ptrdiff_t>(i + frames)), r = l, wl = l, wr = l;
            g.process(wl.data(), wr.data(), frames, defaults.data(), 0.0, pace);
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            for (unsigned int k = 0; k < frames; ++k) worst = std::max(worst, std::max(std::fabs(l[k] - wl[k]), std::fabs(r[k] - wr[k])));
        }
        std::printf("grains cell: worst %.2g against the granulator, late %llu\n", static_cast<double>(worst), static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f && host.lateBlocks() == 0);
    }

    if (failures == 0) std::printf("test_grains: all passed\n");
    return failures == 0 ? 0 : 1;
}
