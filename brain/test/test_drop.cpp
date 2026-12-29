// The DROP insert: the shifter on the bench (src/MIXER/DROP/DropShifter.hpp) - the pitch it makes, the
// splices' smoothness, DROP off and GLIDE, the crush - then the cell against it, sample for sample.
#include "CELLS/CellHost.hpp"
#include "MIXER/DROP/DropShifter.hpp"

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
using Values = std::array<float, drop::paramCount>;

/// @brief No crush, TONE open, wet only: the pitch alone.
Values clean(float shift)
{
    Values v = drop::defaults;
    v[drop::pShift] = shift;
    v[drop::pRate] = drop::maxRate;
    v[drop::pBits] = drop::maxBits;
    v[drop::pTone] = 1.0f;
    return v;
}

float tone(std::size_t i, double hz) { return static_cast<float>(0.4 * std::sin(2 * M_PI * hz * static_cast<double>(i) / rate)); }

std::vector<float> run(drop::Shifter& s, const std::vector<float>& in, const Values& v, std::vector<float>* right = nullptr)
{
    std::vector<float> l = in, r = in;
    for (std::size_t i = 0; i + frames <= l.size(); i += frames) s.process(&l[i], &r[i], frames, v.data());
    if (right) *right = r;
    return l;
}

/// @brief The amplitude of @p hz in the signal from @p from on (a windowed DFT at one frequency).
double level(const std::vector<float>& x, double hz, std::size_t from)
{
    double re = 0, im = 0, sum = 0;
    const std::size_t n = x.size() - from;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2 * M_PI * static_cast<double>(i) / static_cast<double>(n));
        const double p = 2 * M_PI * hz * static_cast<double>(i) / rate;
        re += w * x[from + i] * std::cos(p);
        im += w * x[from + i] * std::sin(p);
        sum += w;
    }
    return 2 * std::sqrt(re * re + im * im) / sum;
}

float rms(const std::vector<float>& x)
{
    double s = 0;
    for (float y : x) s += static_cast<double>(y) * y;
    return static_cast<float>(std::sqrt(s / static_cast<double>(x.size())));
}

float steepest(const std::vector<float>& x, std::size_t from)
{
    float m = 0.0f;
    for (std::size_t i = from; i + 1 < x.size(); ++i) m = std::max(m, std::fabs(x[i + 1] - x[i]));
    return m;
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
    std::vector<float> in(frames * 375);   // two seconds
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = tone(i, 440.0);

    // the pitch: the tone comes out shifted, at its level, without clicks, both channels alike
    for (float shift : {-24.0f, -12.0f, -7.0f, -2.0f, -1.0f, 5.0f, 12.0f}) {
        drop::Shifter s;
        s.prepare(rate);
        std::vector<float> right;
        const std::vector<float> out = run(s, in, clean(shift), &right);
        const double hz = 440.0 * std::exp2(shift / 12.0);
        const double at = level(out, hz, 24000), was = level(out, 440.0, 24000);
        const float most = static_cast<float>(0.4 * 2 * M_PI * hz / rate);
        std::printf("drop: %+3.0f st: %.3f at %.1f Hz, %.3f left at 440, %u splices, steepest step %.2f of the tone's\n",
                    static_cast<double>(shift), at, hz, was, s.splices(), static_cast<double>(steepest(out, 24000) / most));
        CHECK(at > 0.36 && at < 0.42);
        CHECK(was < 0.03);
        CHECK(s.splices() > 1);
        CHECK(steepest(out, 24000) < 1.3f * most);
        CHECK(out == right);
    }

    // RAW jumps whole windows, whatever is there: audibly rougher than SMART
    {
        Values v = clean(-5.0f);
        drop::Shifter smart, raw;
        smart.prepare(rate), raw.prepare(rate);
        const double hz = 440.0 * std::exp2(-5.0 / 12.0);
        const double a = level(run(smart, in, v), hz, 24000);
        v[drop::pSplice] = 1.0f;
        const std::vector<float> rough = run(raw, in, v);
        const double b = level(rough, hz, 24000);
        std::printf("drop: -5 st SMART %.3f, RAW %.3f\n", a, b);
        CHECK(b < 0.5 * a);   // the seams spread the tone into sidebands
        CHECK(rms(rough) > 0.5f * 0.283f);
    }

    // SEMI rounds the pitch, FREE does not; FINE adds cents
    {
        drop::Shifter s;
        s.prepare(rate);
        Values v = clean(-2.4f);
        run(s, in, v);
        CHECK(std::fabs(s.semitones() + 2.0f) < 1e-5f);
        v[drop::pStep] = 1.0f;
        v[drop::pFine] = -10.0f;
        run(s, in, v);
        CHECK(std::fabs(s.semitones() + 2.5f) < 1e-5f);
    }

    // DROP off: the input itself, bit for bit, once settled. On and off again: no click.
    // GLIDE: an octave takes its time.
    {
        drop::Shifter s;
        s.prepare(rate);
        Values v = clean(-12.0f);
        v[drop::pOn] = 0.0f;
        CHECK(run(s, in, v) == in);
        std::vector<float> l(frames), r(frames), all;
        std::size_t n = 0;
        const auto blocks = [&](int count) {
            for (int b = 0; b < count; ++b) {
                for (unsigned int i = 0; i < frames; ++i, ++n) l[i] = r[i] = tone(n, 440.0);
                s.process(l.data(), r.data(), frames, v.data());
                all.insert(all.end(), l.begin(), l.end());
            }
        };
        blocks(50);
        v[drop::pOn] = 1.0f;
        blocks(1);
        CHECK(s.semitones() == -12.0f);   // no glide: there with the block
        blocks(49);
        v[drop::pOn] = 0.0f;
        blocks(50);
        const float most = static_cast<float>(0.4 * 2 * M_PI * 440.0 / rate);
        std::printf("drop: on and off, steepest step %.2f of the tone's\n", static_cast<double>(steepest(all, 0) / most));
        CHECK(steepest(all, 0) < 2.0f * most);
        CHECK(l[frames - 1] == tone(n - 1, 440.0));
        v[drop::pOn] = 1.0f;
        v[drop::pGlide] = 0.5f;   // half a second the octave
        blocks(47);               // a quarter of a second
        CHECK(std::fabs(s.semitones() + 6.0f) < 0.2f);
        blocks(60);
        CHECK(s.semitones() == -12.0f);
    }

    // the crush: RATE folds the highs back, BITS makes steps
    {
        Values v = clean(0.0f);
        v[drop::pFine] = -1.0f;   // a hair, so that the line is heard
        v[drop::pRate] = 6.0f;
        drop::Shifter s;
        s.prepare(rate);
        std::vector<float> high(in.size());
        for (std::size_t i = 0; i < high.size(); ++i) high[i] = tone(i, 5000.0);
        const double folded = level(run(s, high, v), 1000.0 * std::exp2(-1.0 / 1200.0), 24000);
        std::printf("drop: 5 kHz through a 6 kHz clock: %.3f at 1 kHz\n", folded);
        CHECK(folded > 0.1);
    }

    // anything in, at any setting moved every block: finite and bounded
    {
        drop::Shifter s;
        s.prepare(rate);
        unsigned int seed = 1;
        const auto next = [&] { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f; };
        float worst = 0.0f;
        bool finite = true;
        for (int b = 0; b < 4000; ++b) {
            Values v;
            const float lo[] = {-24, -50, 0, 0, 0, 10, 0, 2, 4, 0, 0}, hi[] = {12, 50, 1, 1, 1, 100, 1, 48, 16, 1, 1};
            for (std::size_t i = 0; i < v.size(); ++i) v[i] = lo[i] + (hi[i] - lo[i]) * next();
            float l[2048], r[2048];
            const unsigned int n = 1 + static_cast<unsigned int>(next() * 2047.0f);
            for (unsigned int i = 0; i < n; ++i) l[i] = 2 * next() - 1, r[i] = 2 * next() - 1;
            s.process(l, r, n, v.data());
            for (unsigned int i = 0; i < n; ++i) finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]), worst = std::max(worst, std::fabs(l[i]));
        }
        CHECK(finite && worst < 2.0f);
    }

    // the cell: its scan, its texts, and the shifter's output sample for sample
    {
        std::string json;
        char buf[512];
        FILE* p = popen("./drop_test --describe", "r");
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"drop\"") != std::string::npos && json.find("\"category\":\"pitch\"") != std::string::npos);
        CellHost host("drop", "./drop_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("shift"), text, sizeof text) && std::strcmp(text, "-12 st") == 0);
        CHECK(host.paramIndex("mix") == drop::pMix);
        drop::Shifter s;
        s.prepare(rate);
        float worst = 0.0f;
        std::vector<float> l(frames), r(frames), wl(frames), wr(frames);
        for (std::size_t b = 0; b < 200; ++b) {
            for (unsigned int i = 0; i < frames; ++i) l[i] = wl[i] = tone(b * frames + i, 330.0), r[i] = wr[i] = tone(b * frames + i, 495.0);
            s.process(wl.data(), wr.data(), frames, drop::defaults.data());
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            for (unsigned int i = 0; i < frames; ++i) worst = std::max(worst, std::max(std::fabs(l[i] - wl[i]), std::fabs(r[i] - wr[i])));
        }
        std::printf("drop cell: worst %.2g against the shifter, late %llu\n", static_cast<double>(worst), static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f && host.lateBlocks() == 0);
    }

    if (failures == 0) std::printf("test_drop: all passed\n");
    return failures == 0 ? 0 : 1;
}
