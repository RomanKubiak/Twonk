// The T-RESONATOR insert: the network on the bench (src/MIXER/TRESONATOR/Resonator.hpp) - the filters'
// slope and whistle, the positive feedback's bass, the matrix, the delays and reverbs, the
// modulation, the bypass, the limiter - then the cell against it, sample for sample.
#include "CELLS/CellHost.hpp"
#include "MIXER/TRESONATOR/Resonator.hpp"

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
constexpr std::size_t late = cell::Limiter::lookahead;
using namespace tres;
using Values = std::array<float, paramCount>;
using Signal = std::vector<float>;

/// @brief The network as it is, without the compressor.
Values plain()
{
    Values v = defaults;
    v[pComp] = 0.0f;
    return v;
}

float cutoff(float hz) { return std::log(hz / 20.0f) / std::log(900.0f); }

/// @brief Run @p l and @p r through in place.
void run(Resonator& t, Signal& l, Signal& r, const Values& v)
{
    for (std::size_t i = 0; i + frames <= l.size(); i += frames) t.process(&l[i], &r[i], frames, v.data());
}

/// @brief What comes out on the left (or right) for @p in on both sides.
Signal render(const Signal& in, const Values& v, bool right = false)
{
    Resonator t;
    t.prepare(rate);
    Signal l = in, r = in;
    run(t, l, r, v);
    return right ? r : l;
}

Signal silence(float seconds) { return Signal(static_cast<std::size_t>(seconds * rate / frames) * frames, 0.0f); }

Signal sine(double hz, float seconds, double level)
{
    Signal x = silence(seconds);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(level * std::sin(2 * M_PI * hz * static_cast<double>(i) / rate));
    return x;
}

Signal click(float seconds)
{
    Signal x = silence(seconds);
    for (std::size_t i = 0; i < 24; ++i) x[i] = 0.5f;
    return x;
}

double rms(const Signal& x, std::size_t from, std::size_t to)
{
    to = std::min(to, x.size());
    double sum = 0;
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

double dB(double x) { return 20.0 * std::log10(x + 1e-12); }

/// @brief The amplitude at @p hz over half a second from @p from.
double at(const Signal& x, double hz, std::size_t from)
{
    const std::size_t n = std::min<std::size_t>(24000, x.size() - from);
    double re = 0, im = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 1.0 - std::cos(2 * M_PI * static_cast<double>(i) / static_cast<double>(n));
        re += w * x[from + i] * std::cos(2 * M_PI * hz * static_cast<double>(i) / rate);
        im += w * x[from + i] * std::sin(2 * M_PI * hz * static_cast<double>(i) / rate);
    }
    return 2.0 * std::hypot(re, im) / static_cast<double>(n);
}

/// @brief The loudest frequency between @p low and @p high.
double loudest(const Signal& x, double low, double high, std::size_t from)
{
    double best = low, most = 0;
    for (double f = low; f < high; f += std::max(1.0, f * 0.002)) {
        const double a = at(x, f, from);
        if (a > most) most = a, best = f;
    }
    return best;
}

/// @brief When the loudest sample from @p from on comes, ms from the start, the limiter's delay off.
double peakAt(const Signal& x, std::size_t from)
{
    std::size_t best = from;
    for (std::size_t i = from; i < x.size(); ++i)
        if (std::fabs(x[i]) > std::fabs(x[best])) best = i;
    return (static_cast<double>(best) - static_cast<double>(late)) / rate * 1000.0;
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
    // the filters: a quiet tone below the cutoff as it was, 24 dB less for each octave far above it
    {
        Values v = plain();
        v[pCutoff1] = v[pCutoff2] = cutoff(500.0f);
        const auto gain = [&](double hz) { return dB(at(render(sine(hz, 1.0f, 0.01), v), hz, 24000) / 0.01); };
        const double low = gain(100), two = gain(2000), four = gain(4000);
        std::printf("ladder at 500 Hz: %.1f dB at 100, %.1f at 2000, %.1f at 4000\n", low, two, four);
        CHECK(std::fabs(low) < 2.0 && two < -42.0 && std::fabs(two - four - 24.0) < 3.0);
    }

    // FEEDBACK to the right: quiet below the edge, then a whistle near the cutoff, nearly a sine, its
    // second harmonic over its third (the pairs do not match)
    {
        Values v = plain();
        v[pCutoff1] = cutoff(1000.0f);
        v[pCutoff2] = 0.0f;
        v[pFeedback1] = 0.45f;
        CHECK(dB(rms(render(silence(2.0f), v), 48000, 96000)) < -80.0);
        v[pFeedback1] = 0.8f;
        const Signal x = render(silence(2.0f), v);
        const double f = loudest(x, 300, 3000, 48000), one = at(x, f, 48000);
        const double second = dB(at(x, 2 * f, 48000) / one), third = dB(at(x, 3 * f, 48000) / one);
        std::printf("whistle: %.0f Hz at %.1f dB, harmonics %.0f and %.0f dB\n", f, dB(one), second, third);
        CHECK(f > 800 && f < 1100 && dB(one) > -20.0 && second < -25.0 && third < second);
    }

    // to the left it swings far below the cutoff, and loudly
    {
        Values v = plain();
        v[pCutoff1] = cutoff(1000.0f);
        v[pFeedback1] = -0.8f;
        const Signal x = render(silence(3.0f), v);
        const double f = loudest(x, 10, 1000, 96000);
        std::printf("positive feedback: %.0f Hz at %.1f dB\n", f, dB(rms(x, 96000, x.size())));
        CHECK(f >= 10 && f < 200 && dB(rms(x, 96000, x.size())) > -12.0);
    }

    // the matrix: neither filter sounds alone, each through the other does; FM bends a whistle
    {
        Values v = plain();
        v[pCutoff1] = v[pCutoff2] = cutoff(400.0f);
        v[pMix21] = 0.8f;
        CHECK(dB(rms(render(silence(2.0f), v), 48000, 96000)) < -80.0);
        v[pMix12] = -0.8f;
        CHECK(dB(rms(render(silence(2.0f), v), 48000, 96000)) > -20.0);
        v = plain();
        v[pCutoff1] = cutoff(2000.0f), v[pCutoff2] = cutoff(150.0f);
        v[pFeedback1] = v[pFeedback2] = 0.8f;
        const double f = loudest(render(silence(2.0f), v), 1000, 3000, 48000);
        const double still = at(render(silence(2.0f), v), f, 48000);
        v[pFm21] = 0.7f;
        CHECK(at(render(silence(2.0f), v), f, 48000) < still * 0.5);
    }

    // the delays: DELAY I's and II's times, each side its own
    for (int program : {delay1, delay2})
        for (int side = 0; side < 2; ++side) {
            Values v = plain();
            v[pProgram] = static_cast<float>(program);
            v[pCutoff1] = v[pCutoff2] = 1.0f;
            v[pDelayIn1] = v[pDelayIn2] = 1.0f;
            v[pPara1] = 0.8f, v[pPara2] = 0.9f;
            tres::Unit unit;
            const double want = static_cast<double>(paraValue(program, side, side ? v[pPara2] : v[pPara1], unit));
            const double got = peakAt(render(click(1.0f), v, side == 1), 1000);
            std::printf("delay program %d %s: %.1f ms (%.1f asked)\n", program + 1, side ? "R" : "L", got, want);
            CHECK(std::fabs(got - want) < 1.0);
        }

    // DELAY FEEDBACK goes round through the filter: an echo of the echo
    {
        Values v = plain();
        v[pProgram] = static_cast<float>(delay1);
        v[pDelayIn1] = 0.7f;
        v[pPara1] = 0.7f;
        tres::Unit unit;
        const std::size_t t = static_cast<std::size_t>(paraValue(delay1, 0, 0.7f, unit) * 48.0f) + late;
        const std::size_t second = 2 * (t - late) + late;
        const double once = rms(render(click(1.0f), v), second - 100, second + 400);
        v[pDelayFb1] = 0.8f;
        CHECK(rms(render(click(1.0f), v), second - 100, second + 400) > 10.0 * once);
    }

    // a waveguide rings at its pipe's pitch: 5 ms, 200 Hz
    {
        Values v = plain();
        v[pProgram] = static_cast<float>(waveguide1);
        v[pDelayIn1] = 1.0f;
        v[pPara1] = std::log(5.0f / 0.6f) / std::log(50.0f);
        const Signal x = render(click(1.0f), v);
        CHECK(std::fabs(loudest(x, 150, 260, 4800) - 200.0) < 6.0);
    }

    // the reverbs: REVERB TIME is the time to fall by 60 dB (the damping takes a little off it)
    for (int program : {reverb1, reverb2}) {
        Values v = plain();
        v[pProgram] = static_cast<float>(program);
        v[pCutoff1] = 1.0f;
        v[pDelayIn1] = 1.0f;
        v[pPara2] = 0.6f;
        tres::Unit unit;
        const double want = static_cast<double>(paraValue(program, 1, 0.6f, unit));
        Signal in = silence(4.0f);
        unsigned int seed = 1;
        for (std::size_t i = 0; i < 9600; ++i) in[i] = static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f - 0.5f;
        const Signal x = render(in, v);
        const double slope = (dB(rms(x, 14400, 24000)) - dB(rms(x, 38400, 48000))) / 0.5;
        std::printf("reverb program %d: %.1f s (%.1f asked)\n", program + 1, 60.0 / slope, want);
        CHECK(60.0 / slope > 0.4 * want && 60.0 / slope < 1.2 * want);
    }

    // INTENSITY: left of the middle nothing without a signal and one way with it; right the LFO, both ways
    {
        Resonator t;
        t.prepare(rate);
        Values v = plain();
        const auto shown = [&](Signal in) {
            Signal r = in;
            Resonator::Shown most;
            for (std::size_t i = 0; i + frames <= in.size(); i += frames) {
                t.process(&in[i], &r[i], frames, v.data());
                most.up = std::max(most.up, t.shown().up), most.down = std::max(most.down, t.shown().down);
            }
            return most;
        };
        v[pIntensity] = -1.0f;
        v[pLfoRate] = 0.0f;
        shown(silence(0.2f));
        Resonator::Shown s = shown(silence(1.0f));
        CHECK(s.up < 1e-6f && s.down == 0.0f);
        s = shown(sine(200.0, 0.5f, 0.7));
        CHECK(s.up > 0.4f && s.down == 0.0f);
        v[pIntensity] = 0.8f;
        v[pLfoRate] = 0.6f;
        shown(silence(0.2f));
        s = shown(silence(1.0f));
        CHECK(std::fabs(s.up - 0.8f) < 0.02f && std::fabs(s.down - 0.8f) < 0.02f);
        v[pIntensity] = 0.0f;
        shown(silence(0.2f));
        s = shown(sine(200.0, 0.5f, 0.7));
        CHECK(s.up < 1e-6f && s.down < 1e-6f);
    }

    // ENV AMT: the envelope opens a shut filter, or shuts an open one
    {
        Values v = plain();
        v[pIntensity] = -1.0f;
        v[pLfoRate] = 0.0f;
        v[pCutoff1] = cutoff(200.0f);
        const Signal in = sine(1500.0, 0.5f, 0.6);
        const double shut = rms(render(in, v), 2400, 9600);
        v[pEnv1] = 0.8f;
        CHECK(rms(render(in, v), 2400, 9600) > 5.0 * shut);
        v[pCutoff1] = cutoff(3000.0f);
        v[pEnv1] = 0.0f;
        const double open = rms(render(in, v), 2400, 9600);
        v[pEnv1] = -0.8f;
        CHECK(rms(render(in, v), 2400, 9600) < 0.3 * open);
    }

    // BYPASS is a wire, and switching it makes no jump
    {
        Values v = plain();
        v[pOn] = 0.0f;
        const Signal in = sine(300.0, 0.5f, 0.4);
        Signal l = in, r = in;
        Resonator t;
        t.prepare(rate);
        run(t, l, r, v);
        CHECK(l == in && r == in);
        for (float on : {1.0f, 0.0f}) {
            v[pOn] = on;
            l = r = in;
            run(t, l, r, v);
            float jump = 0.0f;
            for (std::size_t i = 1; i < l.size(); ++i) jump = std::max(jump, std::fabs(l[i] - l[i - 1]));
            CHECK(jump < 0.05f);
        }
    }

    // anything in, any setting moved every block, blocks of any length: whole numbers, under full scale
    {
        Resonator t;
        t.prepare(rate);
        unsigned int seed = 1;
        const auto next = [&] { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f; };
        float worst = 0.0f;
        bool finite = true;
        for (int b = 0; b < 1500; ++b) {
            Values v;
            for (std::size_t i = 0; i < v.size(); ++i) v[i] = next();
            for (int i : {pIntensity, pEnv1, pEnv2, pFeedback1, pFeedback2, pMix21, pMix12, pDelayIn1, pDelayIn2}) v[static_cast<std::size_t>(i)] = v[static_cast<std::size_t>(i)] * 2.0f - 1.0f;
            v[pProgram] *= 7.0f;
            v[pLevel] = v[pLevel] * 36.0f - 24.0f;
            v[pOn] = next() > 0.05f ? 1.0f : 0.0f;
            Signal l(1 + static_cast<std::size_t>(next() * 1023.0f)), r(l.size());
            for (std::size_t i = 0; i < l.size(); ++i) l[i] = 2 * next() - 1, r[i] = 2 * next() - 1;
            t.process(l.data(), r.data(), static_cast<unsigned int>(l.size()), v.data());
            for (std::size_t i = 0; i < l.size(); ++i) {
                finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
                worst = std::max(worst, std::max(std::fabs(l[i]), std::fabs(r[i])));
            }
        }
        std::printf("anything: worst %.3f\n", static_cast<double>(worst));
        CHECK(finite && worst <= 1.0f);
        // every loop wide open, each program: held under the ceiling, and it dies when shut
        for (int program = 0; program < programCount; ++program) {
            Values v = defaults;
            for (int i : {pGain, pFeedback1, pMix21, pMix12, pFm21, pDelayIn1, pDelayIn2, pDelayFb1, pDelayFb2, pComp}) v[static_cast<std::size_t>(i)] = 1.0f;
            v[pFeedback2] = -1.0f;
            v[pLevel] = 12.0f;
            v[pProgram] = static_cast<float>(program);
            t.reset();
            Signal l = sine(110.0, 2.0f, 1.0), r = l;
            run(t, l, r, v);
            float most = 0.0f;
            for (float x : l) most = std::max(most, std::fabs(x));
            CHECK(most <= 1.0f && std::max(rms(l, 48000, l.size()), rms(r, 48000, r.size())) > 0.05);
            v = plain();
            l = r = silence(4.0f);
            run(t, l, r, v);
            CHECK(dB(rms(l, l.size() - 9600, l.size())) < -80.0);
        }
    }

    // COMP: loud and quiet come closer
    {
        const auto range = [](float comp) {
            Values v = plain();
            v[pComp] = comp;
            return dB(rms(render(sine(300.0, 1.0f, 0.5), v), 24000, 48000)) - dB(rms(render(sine(300.0, 1.0f, 0.05), v), 24000, 48000));
        };
        const double without = range(0.0f), with = range(1.0f);
        std::printf("comp: 20 dB in, %.1f dB out without, %.1f with\n", without, with);
        CHECK(without > 18.0 && with < without - 6.0);
    }

    // the cell: its scan, its texts, and the network's output sample for sample
    {
        std::string json;
        char buf[512];
        FILE* p = popen("./tresonator_test --describe", "r");
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"tresonator\"") != std::string::npos && json.find("\"category\":\"filter\"") != std::string::npos);
        CellHost host("tresonator", "./tresonator_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("gain"), text, sizeof text) && std::strcmp(text, "+0 dB") == 0);
        CHECK(host.paramText(0, host.paramIndex("intensity"), text, sizeof text) && std::strcmp(text, "OFF") == 0);
        // the values and their names stand in the same order
        const char* ids[paramCount] = {"gain",   "intensity", "lfo.rate", "env.1",   "env.2",  "cutoff.1",   "cutoff.2",   "feedback.1", "feedback.2", "mix.21", "mix.12", "fm.21",
                                       "fm.12",  "program",   "para.1",   "para.2",  "delay.in.1", "delay.in.2", "delay.fb.1", "delay.fb.2", "on",         "comp",   "level",  "mix"};
        for (int i = 0; i < paramCount; ++i) CHECK(host.paramIndex(ids[i]) == i);
        Resonator t;
        t.prepare(rate);
        const Signal in = sine(330.0, 2.0f, 0.5);
        float worst = 0.0f;
        for (std::size_t i = 0; i + frames <= in.size(); i += frames) {
            Signal l(in.begin() + static_cast<std::ptrdiff_t>(i), in.begin() + static_cast<std::ptrdiff_t>(i + frames)), r = l, wl = l, wr = l;
            t.process(wl.data(), wr.data(), frames, defaults.data());
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            for (unsigned int k = 0; k < frames; ++k) worst = std::max(worst, std::max(std::fabs(l[k] - wl[k]), std::fabs(r[k] - wr[k])));
        }
        std::printf("tresonator cell: worst %.2g against the network, late %llu\n", static_cast<double>(worst), static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f && host.lateBlocks() == 0);
    }

    if (failures == 0) std::printf("test_tresonator: all passed\n");
    return failures == 0 ? 0 : 1;
}
