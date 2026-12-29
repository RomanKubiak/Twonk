// The FILTER cell (src/MIXER/FILTER): its POLIVOKS against what ngspice made of the circuit (the figures
// below come from brain/tools/polivoks/fit.cpp's runs of core.cir), then the real cell through
// CellHost: every model passes low tones and stops high ones (the SVF's HP the other way), the
// POLIVOKS screams with its pot at the foot, the TB-303 is the 303s' own filter, nothing blows up driven hard with the loop fed back,
// and a mono block gives two equal channels.
#include "MIXER/FILTER/Acid.hpp"
#include "CELLS/CellHost.hpp"
#include "MIXER/FILTER/Polivoks.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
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
constexpr double cellRate = 48000.0;

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

/// @brief Harmonic @p k of @p hz in the last half of @p v at @p rate.
double harmonic(const std::vector<double>& v, double hz, int k, double rate)
{
    const std::size_t period = static_cast<std::size_t>(std::lround(rate / hz));
    const std::size_t n = (v.size() / 2 / period) * period, from = v.size() - n;
    double re = 0, im = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double a = 2 * M_PI * hz * k * static_cast<double>(from + i) / rate;
        re += v[from + i] * std::cos(a), im += v[from + i] * std::sin(a);
    }
    return 2.0 * std::hypot(re, im) / static_cast<double>(n);
}

unsigned int dice = 5;
float noise() { return static_cast<float>((dice = dice * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f; }

}  // namespace

int main()
{
    // --- the POLIVOKS model against the circuit (ngspice, FRQ 9 V: a cutoff of 1565.8 Hz), at 96 kHz
    {
        constexpr double rate = 96000.0, cutoff = 1565.8;
        struct Run { double volts, h1, h3; };   // a 220 Hz sine into AUDIO: LP's 1st and 3rd harmonics, dB re 1 V
        for (const Run& want : {Run{5.0, 14.1, -59.2}, Run{10.0, 20.1, -38.3}}) {
            polivoks::Filter f;
            f.set(cutoff, 0.0, rate);
            std::vector<double> lp;
            for (int i = 0; i < static_cast<int>(rate / 4); ++i) {
                double l, b;
                f.tick(want.volts * std::sin(2 * M_PI * 220.0 * i / rate), l, b);
                lp.push_back(l);
            }
            const double h1 = db(harmonic(lp, 220.0, 1, rate)), h3 = db(harmonic(lp, 220.0, 3, rate));
            std::printf("polivoks %4.1f V: H1 %.1f dB (circuit %.1f), H3 %.1f dB (circuit %.1f)\n", want.volts, h1, want.h1, h3, want.h3);
            CHECK(std::fabs(h1 - want.h1) < 0.3);
            CHECK(std::fabs(h3 - want.h3) < 3.5);   // some 60 dB and more under the fundamental
        }
        // the pot at its foot: it climbs to the rails and slews, at about half the cutoff (circuit: 801 Hz, 10.96 V)
        polivoks::Filter f;
        f.set(cutoff, 1.0, rate);
        std::vector<double> lp;
        for (int i = 0; i < static_cast<int>(rate * 0.4); ++i) {
            double l, b;
            const double t = i / rate;
            f.tick(t < 1e-3 ? 0.2 : 0.0, l, b);
            lp.push_back(l);
        }
        double peak = 0.0, first = -1, lastUp = -1;
        int ups = 0;
        for (std::size_t i = lp.size() / 2 + 1; i < lp.size(); ++i) {
            peak = std::max(peak, std::fabs(lp[i]));
            if (lp[i - 1] < 0 && lp[i] >= 0) {
                const double at = static_cast<double>(i - 1) + lp[i - 1] / (lp[i - 1] - lp[i]);
                if (first < 0) first = at;
                lastUp = at, ++ups;
            }
        }
        const double hz = ups > 2 ? rate * (ups - 1) / (lastUp - first) : 0.0;
        std::printf("polivoks oscillating: %.0f Hz %.2f V (circuit 801 Hz 10.96 V)\n", hz, peak);
        CHECK(std::fabs(hz / 801.2 - 1.0) < 0.08);
        CHECK(std::fabs(peak - 10.96) < 0.3);
    }

    // --- the cell
    std::string json;
    char buf[512];
    FILE* p = popen("./filter_test --describe", "r");
    while (p && std::fgets(buf, sizeof buf, p)) json += buf;
    if (p) pclose(p);
    CHECK(json.find("\"name\":\"filter\"") != std::string::npos);

    CellHost host("filter", "./filter_test", 0);
    CHECK(waitFor([&] { return host.live(); }, 5000));
    host.setSynchronous(true);
    const auto id = [&](const char* n) { return host.paramIndex(n); };
    // the LADDER's values first, in its order (sessions and MOD routes), the new ones after
    CHECK(id("mode") == 0 && id("cutoff") == 1 && id("reso") == 2 && id("drive") == 3 && id("feedback") == 4 && id("mix") == 5);
    CHECK(id("model") == 6 && id("svfmode") == 7 && id("polimode") == 8 && id("blend") == 9);
    const auto set = [&](const char* n, float v) { host.setParam(0, id(n), v); };
    const auto run = [&](const std::function<float(long)>& make, int blocks, std::vector<float>& outL, std::vector<float>& outR) {
        outL.clear(), outR.clear();
        std::vector<float> l(frames), r(frames);
        for (int b = 0; b < blocks; ++b) {
            for (unsigned int i = 0; i < frames; ++i) l[i] = r[i] = make(static_cast<long>(b) * frames + i);
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            outL.insert(outL.end(), l.begin(), l.end());
            outR.insert(outR.end(), r.begin(), r.end());
        }
    };
    const auto levelOf = [&](double hz) {
        std::vector<float> l, r;
        run([hz](long n) { return static_cast<float>(0.1 * std::sin(2 * M_PI * hz * n / cellRate)); }, 80, l, r);
        std::vector<double> d(l.begin(), l.end());
        return db(harmonic(d, hz, 1, cellRate) / 0.1);
    };
    const float cutoff1k = static_cast<float>(std::log(1000.0 / 20.0) / std::log(1000.0));   // CUTOFF at 1 kHz
    set("cutoff", cutoff1k), set("reso", 0.0f), set("drive", 0.0f), set("feedback", 0.0f), set("mix", 1.0f);
    const char* names[] = {"LADDER", "POLIVOKS", "SALLEN-KEY", "SVF", "TB-303"};
    for (int model = 0; model < 5; ++model) {
        set("model", static_cast<float>(model));
        if (model == 0) set("mode", 1.0f);
        const double low = levelOf(100.0), high = levelOf(8000.0);
        std::printf("%-10s LP: 100 Hz %+.1f dB, 8 kHz %+.1f dB\n", names[model], low, high);
        // passes, at its level; the TB-303's knee is a soft one, the 303s' own filter is 2.8 dB down here
        CHECK(std::fabs(low) < (model == 4 ? 3.5 : 1.0));
        CHECK(high < low - 20.0);      // two poles, three octaves up
    }
    // the SVF's HP: the other way round
    set("model", 3.0f), set("svfmode", 1.0f);
    {
        const double low = levelOf(100.0), high = levelOf(8000.0);
        std::printf("SVF        HP: 100 Hz %+.1f dB, 8 kHz %+.1f dB\n", low, high);
        CHECK(low < high - 20.0 && std::fabs(high) < 1.0);
    }
    set("svfmode", 0.0f);

    // the POLIVOKS with its pot at the foot oscillates on its own
    {
        set("model", 1.0f), set("reso", 1.0f);
        std::vector<float> l, r;
        run([](long n) { return n < 48 ? 0.05f : 0.0f; }, 80, l, r);
        float peak = 0.0f;
        for (std::size_t i = l.size() / 2; i < l.size(); ++i) peak = std::max(peak, std::fabs(l[i]));
        std::printf("POLIVOKS oscillating in the cell: peak %.2f\n", static_cast<double>(peak));
        CHECK(peak > 1.0f && peak < 3.0f);
        set("reso", 0.0f);
    }

    // the TB-303 against the 303s' filter run as Open303 runs it, at four times the rate (at +6 dB):
    // the same response through the cell, its resonance and slope included
    set("model", 4.0f);
    for (float reso : {0.0f, 0.5f, 1.0f}) {
        set("reso", reso);
        for (double hz : {100.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0}) {
            rosic::TeeBeeFilter f;
            f.setSampleRate(4 * cellRate);
            f.setFeedbackHighpassCutoff(150.0);
            f.setResonance(100.0 * static_cast<double>(reso));
            f.setCutoff(20.0 * std::pow(1000.0, static_cast<double>(cutoff1k)));
            std::vector<double> v;
            for (int i = 0; i < static_cast<int>(4 * cellRate * 0.4); ++i) v.push_back(f.getSample(0.05 * std::sin(2 * M_PI * hz * i / (4 * cellRate))));
            const double want = db(harmonic(v, hz, 1, 4 * cellRate) / 0.1), got = levelOf(hz);
            std::printf("TB-303     reso %.1f, %4.0f Hz: %+.1f dB (the 303's %+.1f)\n", static_cast<double>(reso), hz, got, want);
            CHECK(std::fabs(got - want) < 0.5);
        }
    }
    set("reso", 0.0f);

    // every model, every mode, driven hard with the loop fed back: finite and bounded; mono stays mono
    for (int model = 0; model < 5; ++model) {
        set("model", static_cast<float>(model));
        for (float reso : {0.0f, 0.7f, 1.0f})
            for (float drive : {0.0f, 1.0f}) {
                set("reso", reso), set("drive", drive), set("feedback", 1.0f);
                std::vector<float> l, r;
                run([](long) { return 0.5f * noise(); }, 60, l, r);
                bool ok = true, same = true;
                float peak = 0.0f;
                for (std::size_t i = 0; i < l.size(); ++i) {
                    ok = ok && std::isfinite(l[i]) && std::isfinite(r[i]);
                    same = same && l[i] == r[i];
                    peak = std::max(peak, std::fabs(l[i]));
                }
                if (!ok || peak > 16.0f) std::printf("  %s reso %.1f drive %.0f: peak %.1f\n", names[model], static_cast<double>(reso), static_cast<double>(drive), static_cast<double>(peak));
                CHECK(ok && peak <= 16.0f && same);
            }
    }

    if (failures == 0) std::printf("test_filter: all passed\n");
    return failures == 0 ? 0 : 1;
}
