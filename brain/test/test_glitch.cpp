// The GLITCH insert: the sequencer on the bench (src/MIXER/GLITCH/Glitcher.hpp) - the patterns' packing,
// the steps' timing on the beat, each effect, RANDOM and AMOUNT, the pads, blocks of any length -
// then the cell against it, sample for sample.
#include "CELLS/CellHost.hpp"
#include "MIXER/GLITCH/Glitcher.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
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
constexpr double pace = 2.0 / 48000.0;     // 120 BPM: a step of 1/16 is 6000 frames
constexpr std::size_t stepLength = 6000;
using namespace glitch;
using Values = std::array<float, paramCount>;
using Signal = std::vector<float>;

/// @brief The defaults with pattern A written as @p text (the steps it leaves out empty), the hardest edges.
Values with(const std::string& text)
{
    Values v = defaults;
    const std::string all = text + std::string(static_cast<std::size_t>(steps) - text.size(), '.');
    for (int i = 0; i < valuesPerPattern; ++i) v[static_cast<std::size_t>(pSteps + i)] = packed(all.c_str() + i * stepsPerValue);
    v[pSmooth] = 0.0f;
    return v;
}

/// @brief What comes out for @p in on both sides, the transport from 0, in blocks of what @p size gives.
Signal render(const Signal& in, const Values& v, const std::function<unsigned int()>& size = [] { return frames; }, Glitcher* unit = nullptr)
{
    Glitcher own;
    if (!unit) unit = &own;
    unit->prepare(rate);
    Signal l = in, r = in;
    for (std::size_t i = 0; i < in.size();) {
        const unsigned int n = static_cast<unsigned int>(std::min<std::size_t>(size(), in.size() - i));
        unit->process(&l[i], &r[i], n, v.data(), static_cast<double>(i) * pace, pace);
        i += n;
    }
    bool stereo = false;   // BBD and SPRING (and what RANDOM may draw) give two sides of one
    for (int i = 0; i < valuesPerPattern; ++i) {
        int four[stepsPerValue];
        unpack(v[static_cast<std::size_t>(pSteps + i)], four);
        for (int code : four) stereo = stereo || code % cut == bucket || code % cut == splash || code % cut == glitch::random;
    }
    CHECK(stereo || l == r);
    return l;
}

Signal noise(float seconds, float level = 0.5f)
{
    Signal x(static_cast<std::size_t>(seconds * rate));
    unsigned int seed = 7;
    for (float& s : x) s = level * (static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f);
    return x;
}

Signal sine(double hz, float seconds, double level)
{
    Signal x(static_cast<std::size_t>(seconds * rate));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(level * std::sin(2 * M_PI * hz * static_cast<double>(i) / 48000.0));
    return x;
}

/// @brief The first frame from @p from on where the two differ, and the last.
std::size_t firstChange(const Signal& a, const Signal& b, std::size_t from = 0)
{
    while (from < a.size() && a[from] == b[from]) ++from;
    return from;
}
std::size_t lastChange(const Signal& a, const Signal& b)
{
    std::size_t i = a.size();
    while (i > 0 && a[i - 1] == b[i - 1]) --i;
    return i;
}

double rms(const Signal& x, std::size_t from, std::size_t to)
{
    double sum = 0;
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return std::sqrt(sum / static_cast<double>(to - from));
}

/// @brief The strength of @p hz in x[from, to).
double at(const Signal& x, double hz, std::size_t from, std::size_t to)
{
    double a = 0, b = 0;
    for (std::size_t i = from; i < to; ++i) {
        const double p = 2 * M_PI * hz * static_cast<double>(i) / 48000.0;
        a += static_cast<double>(x[i]) * std::cos(p), b += static_cast<double>(x[i]) * std::sin(p);
    }
    return 2.0 * std::hypot(a, b) / static_cast<double>(to - from);
}

/// @brief The largest difference between out[o + i] and scale * in[n + i * way], i in [0, count).
float off(const Signal& out, std::size_t o, const Signal& in, std::size_t n, std::size_t count, int way = 1, float scale = 1.0f)
{
    float worst = 0.0f;
    for (std::size_t i = 0; i < count; ++i) worst = std::max(worst, std::fabs(out[o + i] - scale * in[way > 0 ? n + i : n - i]));
    return worst;
}

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

}  // namespace

int main()
{
    // the patterns: what is packed comes back, also through a session's six digits
    {
        bool same = true;
        for (int value = 0; value <= static_cast<int>(valueTop); value += 37) {
            char number[32], text[8];
            std::snprintf(number, sizeof number, "%g", static_cast<double>(value));
            int four[4];
            unpack(static_cast<float>(std::atof(number)), four);
            same = same && four[0] + codes * (four[1] + codes * (four[2] + codes * four[3])) == value;
            written(static_cast<float>(value), text);
            int again[4];
            unpack(packed(text), again);
            for (int i = 0; i < 4; ++i) same = same && (again[i] == four[i] || (four[i] == cut && again[i] == 0));
        }
        CHECK(same);
        char text[8];
        written(packed("3cRr"), text);
        CHECK(std::strcmp(text, "3cRr") == 0);
        written(packed("JMjm"), text);
        CHECK(std::strcmp(text, "JMjm") == 0);
        CHECK(valueTop < 1e6f);
    }

    const Signal hiss = noise(2.0f);

    // a pattern of nothing, AMOUNT at 0, SEQ off, MIX at 0: a wire, to the bit
    {
        CHECK(render(hiss, with("")) == hiss);
        Values v = with("123456789JKLMRRRR");
        CHECK(render(hiss, v) != hiss);
        v[pAmount] = 0.0f;
        CHECK(render(hiss, v) == hiss);
        v[pAmount] = 1.0f, v[pRun] = 0.0f;
        CHECK(render(hiss, v) == hiss);
        v[pRun] = 1.0f, v[pMix] = 0.0f;
        CHECK(render(hiss, v) == hiss);
        v[pMix] = 1.0f, v[pPattern] = 3.0f;
        CHECK(render(hiss, v) == hiss);
    }

    // the steps fall on the beat, to the frame, whatever the blocks; STEP and LENGTH move them
    {
        Values v = with("..7");
        v[pWidth] = 0.5f;
        unsigned int seed = 3;
        for (const std::function<unsigned int()>& size : {std::function<unsigned int()>([] { return 256u; }), std::function<unsigned int()>([] { return 2048u; }),
                                                          std::function<unsigned int()>([&] { return 1u + (seed = seed * 1103515245u + 12345u) / 65536u % 700u; })}) {
            const Signal x = render(hiss, v, size);
            const std::size_t first = firstChange(x, hiss), last = lastChange(x, hiss);
            CHECK(first >= 2 * stepLength && first <= 2 * stepLength + stepLength / 4 + 24 && last <= 3 * stepLength + 24 && last > 3 * stepLength - 1600);
        }
        v[pStep] = 3.0f;   // 1/8
        CHECK(firstChange(render(hiss, v), hiss) / (2 * stepLength) == 2);
        v[pStep] = 1.0f, v[pLength] = 5.0f;
        const Signal x = render(hiss, v);
        CHECK(firstChange(x, hiss, 3 * stepLength + 24) / stepLength == 7);   // round again after five
    }

    // TAPE STOP: slower and slower, then silent
    {
        Values v = with("1111");
        v[pStop] = 0.444445f;   // 0.1 + 0.9 * 0.4444 = half the block
        const Signal in = sine(1000.0, 1.0f, 0.5), x = render(in, v);
        CHECK(at(x, 1000.0, 0, 600) > 0.3);
        CHECK(at(x, 500.0, 5700, 6300) > 2.0 * at(x, 1000.0, 5700, 6300));   // halfway down, half the pitch
        CHECK(rms(x, 12100, 23900) < 1e-6);
        v[pSpin] = 0.25f;
        const Signal y = render(in, v);
        CHECK(rms(y, 12100, 17900) < 1e-6 && rms(y, 21000, 24000) > 0.2);
    }

    // RING: a steady level comes out as the carrier; SWEEP moves it three octaves
    {
        Values v = with("2222");
        const Signal dc(24000, 0.5f);
        const double hz = static_cast<double>(ringHz(v[pFreq]));
        CHECK(std::fabs(at(render(dc, v), hz, 2400, 24000) - 0.5) < 0.02);
        v[pSweep] = -1.0f;
        const Signal x = render(dc, v);
        CHECK(at(x, hz, 0, 1200) > 0.2 && at(x, hz / 8.0, 22000, 24000) > 0.2);
    }

    // RETRIG: the slice again and again, each time quieter; with PITCH faster
    {
        Values v = with("3333");
        v[pRepeat] = 2.0f;   // a step
        v[pDecay] = 0.5f;
        const Signal x = render(hiss, v);
        CHECK(off(x, 0, hiss, 0, stepLength) == 0.0f);
        CHECK(off(x, stepLength + 24, hiss, 24, stepLength - 24, 1, 0.5f) < 1e-6f);
        CHECK(off(x, 3 * stepLength + 24, hiss, 24, stepLength - 24, 1, 0.125f) < 1e-6f);
        CHECK(off(x, 4 * stepLength + 24, hiss, 4 * stepLength + 24, 10000) == 0.0f);
        v[pDecay] = 0.0f, v[pPitch] = 12.0f;
        const Signal y = render(sine(400.0, 1.0f, 0.5), v);
        CHECK(at(y, 800.0, stepLength + 100, 2 * stepLength - 100) > 0.4);
        CHECK(at(y, 1600.0, 2 * stepLength + 100, 3 * stepLength - 100) > 0.35);
    }

    // a block cut in two starts its effect again
    {
        Values v = with("..33..");
        v[pRepeat] = 2.0f, v[pDecay] = 0.0f;
        const Signal whole = render(hiss, v), split = render(hiss, [&] { Values t = with("..3c.."); t[pRepeat] = 2.0f, t[pDecay] = 0.0f; return t; }());
        CHECK(off(whole, 3 * stepLength + 24, hiss, 2 * stepLength + 24, stepLength - 24) < 1e-6f);
        CHECK(off(split, 3 * stepLength + 24, hiss, 3 * stepLength + 24, stepLength - 24) < 1e-6f);
    }

    // SHUFFLE: slices of the past, as far back as REACH
    {
        Values v = with("......444444");
        v[pSlice] = 2.0f, v[pReach] = 4.0f;
        const Signal x = render(hiss, v);
        std::set<int> backs;
        for (std::size_t s = 6; s < 12; ++s)
            for (int back = 1; back <= 6; ++back)
                if (off(x, s * stepLength + 24, hiss, (s - static_cast<std::size_t>(back)) * stepLength + 24, stepLength - 24) < 1e-6f) backs.insert(back);
                else if (back == 6) break;
        CHECK(backs.size() >= 2 && *backs.begin() >= 1 && *backs.rbegin() <= 4);
    }

    // REVERSE: backwards from where the slice begins
    {
        Values v = with("....5555");
        v[pBack] = 1.0f;   // two steps
        const Signal x = render(hiss, v);
        CHECK(off(x, 4 * stepLength + 24, hiss, 4 * stepLength - 23, 2 * stepLength - 24, -1) < 1e-6f || off(x, 4 * stepLength + 24, hiss, 4 * stepLength - 24, 2 * stepLength - 24, -1) < 1e-6f);
        CHECK(off(x, 6 * stepLength + 24, hiss, 6 * stepLength - 24, 2 * stepLength - 24, -1) < 1e-6f);
    }

    // CRUSH: few levels, each held
    {
        Values v = with("6666");
        v[pBits] = 3.0f, v[pRate] = std::log(10.0f) / std::log(480.0f);   // 1 kHz
        const Signal x = render(sine(50.0, 0.5f, 0.6), v);
        int changes = 0;
        for (std::size_t i = 12001; i < 24000; ++i) changes += std::fabs(x[i] - x[i - 1]) > 0.05f;
        CHECK(changes > 20 && changes < 260);
    }

    // GATE: open for WIDTH of each slice
    {
        Values v = with("7777");
        v[pGate] = 2.0f, v[pWidth] = 0.25f;
        const Signal x = render(hiss, v);
        for (std::size_t s = 0; s < 4; ++s) {
            CHECK(off(x, s * stepLength + 24, hiss, s * stepLength + 24, stepLength / 4 - 24) < 1e-6f);
            CHECK(rms(x, s * stepLength + stepLength / 4 + 25, (s + 1) * stepLength) == 0.0);
        }
    }

    // ECHO: a click again after each TIME, weaker by FEEDBACK, and the echoes end with the block
    {
        Values v = with("88888888");
        v[pTime] = 2.0f, v[pFeedback] = 0.5f;
        Signal in(72000, 0.0f);
        in[1000] = 0.8f;
        const Signal x = render(in, v);
        CHECK(x[1000] > 0.4f);
        for (std::size_t k = 1; k < 7; ++k) CHECK(std::fabs(x[1000 + k * stepLength] / x[1000] - 0.8f * std::pow(0.475f, static_cast<float>(k) - 1.0f)) < 1e-3f);
        CHECK(rms(x, 8 * stepLength + 24, 72000) == 0.0);
    }

    // STRETCH: twice as long at the same pitch: what happened at t is heard at 2t
    {
        Values v = with("99999999");
        v[pStretch] = 2.0f;
        Signal in = sine(1600.0 / 3.0, 1.0f, 0.5);   // eight waves in half a grain's hop: the grains meet in phase
        for (std::size_t i = 12000; i < in.size(); ++i) in[i] = 0.0f;
        const Signal x = render(in, v);
        CHECK(rms(x, 14000, 22000) > 0.15 && rms(x, 27000, 47000) < 1e-6);
        CHECK(at(x, 1600.0 / 3.0, 14000, 22000) > 0.4);
        v[pStretch] = 1.0f;
        CHECK(off(render(hiss, v), 0, hiss, 0, 40000) < 1e-5f);   // not stretched: as it was
    }

    // DRIVE: every pedal adds harmonics, about as loud as what goes in
    {
        const Signal in = sine(200.0, 1.0f, 0.4);
        const double loud = rms(in, 6000, 24000);
        for (int model = 0; model < 7; ++model) {
            Values v = with("JJJJ");
            v[pModel] = static_cast<float>(model);
            const Signal x = render(in, v);
            const double gain = rms(x, 6000, 24000) / loud, third = at(x, 600.0, 6000, 24000) + at(x, 400.0, 6000, 24000);
            std::printf("drive %d: %.2f times as loud, harmonics %.3f\n", model, gain, third);
            CHECK(gain > 0.5 && gain < 2.0 && third > 0.02);
        }
    }

    // BBD: a click comes back after TIME, then weaker by REGEN, and stops with the block
    {
        Values v = with("KKKKKKKK");
        v[pClock] = std::log(0.05f / 0.0005f) / std::log(2000.0f), v[pDepth] = 0.0f, v[pRegen] = 0.6f;   // 50 ms
        Signal in(72000, 0.0f);
        for (std::size_t i = 0; i < 48; ++i) in[1000 + i] = 0.6f;
        const Signal x = render(in, v);
        const double first = rms(x, 3300, 3700), second = rms(x, 5700, 6100);
        std::printf("bbd: back at %.4f, again at %.4f, between %.4f\n", first, second, rms(x, 4500, 5000));
        CHECK(first > 0.01 && second > 0.1 * first && second < first && rms(x, 4500, 5000) < 0.5 * first);
        CHECK(rms(x, 8 * stepLength + 24, 72000) == 0.0);
    }

    // SPRING: the block passes as it is with the tank added; it rings on after the block, then is a wire again
    {
        Values v = with("LL..............................");
        v[pTail] = 0.0f;   // 0.3 s
        Signal in = noise(4.0f);
        for (std::size_t i = 12000; i < 150000; ++i) in[i] = 0.0f;
        const Signal x = render(in, v);
        const double inside = rms(x, 14000, 18000), later = rms(x, 60000, 70000);
        std::printf("spring: after the block %.4f, a second later %.6f\n", inside, later);
        CHECK(inside > 0.005 && later < 0.1 * inside);
        CHECK(off(x, 150000, in, 150000, 30000) == 0.0f);
        v[pSplash] = 0.0f;
        CHECK(render(in, v) == in);
    }

    // DROP: down by DROP; with GLIDE it falls there over the block; up works from its start
    {
        Values v = with("MMMMMMMM");
        v[pGlide] = 0.0f;
        const Signal in = sine(800.0, 1.0f, 0.5);
        Signal x = render(in, v);
        CHECK(at(x, 400.0, 6000, 46000) > 0.25 && at(x, 800.0, 6000, 46000) < 0.05);
        Values up = with("....MMMM");
        up[pGlide] = 0.0f, up[pDrop] = 12.0f;
        x = render(in, up);
        CHECK(rms(x, 24600, 26000) > 0.15 && at(x, 1600.0, 25000, 47000) > 0.2);
        v[pGlide] = 1.0f;
        x = render(in, v);
        CHECK(at(x, 800.0, 0, 1500) > 0.2 && at(x, 400.0, 45000, 47900) > 0.15);
    }

    // RANDOM: the same each time with the same SEED, another with another; AMOUNT lets some blocks by
    {
        Values v = with("rrrrrrrrrrrrrrrr");
        const Signal a = render(hiss, v), b = render(hiss, v);
        CHECK(a == b);
        v[pSeed] = 2.0f;
        CHECK(render(hiss, v) != a);
        int untouched = 0, all = 0;
        v[pAmount] = 0.5f;
        v[pStep] = 0.0f;
        for (int s = 0; s < 8; ++s) {
            v[pSeed] = static_cast<float>(s);
            for (int i = 0; i < valuesPerPattern; ++i) v[static_cast<std::size_t>(pSteps + i)] = packed("gggg");
            const Signal x = render(hiss, v);
            for (std::size_t k = 0; k + 3000 <= x.size(); k += 3000, ++all) untouched += off(x, k + 30, hiss, k + 30, 2900) == 0.0f;
        }
        std::printf("amount at half: %d of %d blocks passed\n", untouched, all);
        CHECK(untouched > all / 3 && untouched < 2 * all / 3);
        // each of the thirteen is drawn
        std::set<int> drawn;
        Glitcher unit;
        unit.prepare(rate);
        v = with("rrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrr");
        Signal l(stepLength), r(stepLength);
        for (int s = 0; s < 200; ++s) {
            unit.process(l.data(), r.data(), stepLength, v.data(), s * 0.25, pace);
            drawn.insert(unit.effect());
            CHECK(unit.step() == s % 32);
        }
        CHECK(drawn.size() == 13 && *drawn.begin() == 1 && *drawn.rbegin() == 13);
    }

    // a pad plays at once, whatever the pattern and SEQ say, and lets go at once
    {
        Glitcher unit;
        unit.prepare(rate);
        Values v = with("");
        v[pRun] = 0.0f, v[pGate] = 2.0f, v[pWidth] = 0.05f;
        Signal l = hiss, r = hiss;
        for (std::size_t i = 0; i + frames <= l.size(); i += frames) {
            v[pHold] = i >= 100 * frames && i < 110 * frames ? 7.0f : 0.0f;
            unit.process(&l[i], &r[i], frames, v.data(), static_cast<double>(i) * pace, pace);
        }
        const std::size_t first = firstChange(l, hiss);
        CHECK(first >= 100 * frames && first <= 100 * frames + 330);
        CHECK(rms(l, 100 * frames + 400, 110 * frames) == 0.0);
        CHECK(off(l, 110 * frames + 24, hiss, 110 * frames + 24, 10000) == 0.0f);
    }

    // blocks of any length give the same sound
    {
        Values v = with("1122334455667788RRRR99JJKKLLMM");
        v[pSmooth] = 0.3f, v[pPitch] = 3.0f, v[pShape] = -0.5f, v[pSpin] = 0.2f;
        unsigned int seed = 5;
        const Signal whole = render(noise(4.2f), v), other = render(noise(4.2f), v, [&] { return 1u + (seed = seed * 1103515245u + 12345u) / 65536u % 900u; });
        const float worst = off(whole, 0, other, 0, whole.size());
        std::printf("blocks of any length: %.2g apart\n", static_cast<double>(worst));
        CHECK(worst < 4e-3f);   // noise: what the filters make of a glide in other pieces
    }

    // SMOOTH: a soft sine through every effect makes no hard jump where blocks meet
    for (int effect = tapeStop; effect <= dive; ++effect) {
        if (effect == crush || effect == ring || effect == overdrive) continue;   // what they do is jump; the carrier is fast
        std::string text;
        for (int i = 0; i < 8; ++i) text += std::string(2, static_cast<char>(effect < 10 ? '0' + effect : 'A' + effect - 1)) + "..";
        Values v = with(text);
        v[pSmooth] = 0.6f;
        const Signal x = render(sine(110.0, 4.0f, 0.5), v);
        float jump = 0.0f;
        for (std::size_t i = 1; i < x.size(); ++i) jump = std::max(jump, std::fabs(x[i] - x[i - 1]));
        std::printf("effect %d: steepest %.4f a frame (the sine %.4f)\n", effect, static_cast<double>(jump), 0.5 * 2 * M_PI * 110 / 48000);
        CHECK(jump < 0.03f);
    }

    // anything in, any setting moved every block, the transport jumping and standing: whole numbers, not far over
    {
        Glitcher unit;
        unit.prepare(rate);
        unsigned int seed = 1;
        const auto next = [&] { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f; };
        const float top[pSteps] = {1, 3, 32, 3, 1, 99, 1, 1, 1, 0, 13, 1, 1, 1, 1, 7, 12, 1, 7, 16, 7, 2, 1, 12, 7, 7, 1, 7, 1, 8, 200,
                                   6, 1, 1, 1, 1, 1, 1, 1, 1, 12, 1};
        float worst = 0.0f;
        bool finite = true;
        double beat = -20.0;
        for (int b = 0; b < 4000; ++b) {
            Values v;
            for (std::size_t i = 0; i < v.size(); ++i) v[i] = next() * (i < pSteps ? top[i] : valueTop);
            for (int i : {pShape, pSweep, pPitch, pDrop}) v[static_cast<std::size_t>(i)] *= next() > 0.5f ? 1.0f : -1.0f;
            if (next() > 0.1f) v[pHold] = 0.0f;
            Signal l(1 + static_cast<std::size_t>(next() * 2047.0f)), r(l.size());
            for (std::size_t i = 0; i < l.size(); ++i) l[i] = 2 * next() - 1, r[i] = 2 * next() - 1;
            const double step = next() < 0.02f ? 0.0 : pace * (0.2 + 3.0 * static_cast<double>(next()));
            if (next() < 0.02f) beat = static_cast<double>(next()) * 1000.0 - 100.0;
            unit.process(l.data(), r.data(), static_cast<unsigned int>(l.size()), v.data(), beat, step);
            beat += step * static_cast<double>(l.size());
            for (std::size_t i = 0; i < l.size(); ++i) {
                finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
                worst = std::max(worst, std::max(std::fabs(l[i]), std::fabs(r[i])));
            }
        }
        std::printf("anything: worst %.2f\n", static_cast<double>(worst));
        CHECK(finite && worst < 4.0f);
    }

    // the cell: its scan, its texts, and the sequencer's output sample for sample on the same beat
    {
        std::string json;
        char buf[512];
        FILE* p = popen("./glitch_test --describe", "r");
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"glitch\"") != std::string::npos && json.find("\"category\":\"glitch\"") != std::string::npos);
        CellHost host("glitch", "./glitch_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("a.2"), text, sizeof text) && std::strcmp(text, "..33") == 0);
        CHECK(host.paramText(0, host.paramIndex("shape"), text, sizeof text) && std::strcmp(text, "FLAT") == 0);
        // the values and their names stand in the same order
        const char* ids[pSteps] = {"run", "pattern", "length", "step", "amount", "seed", "smooth", "shape", "mix", "level", "hold", "stop", "spin", "freq", "sweep", "repeat",
                                   "pitch", "decay", "slice", "reach", "back", "speed", "rate", "bits", "mode", "gate", "width", "time", "feedback", "stretch", "grain",
                                   "model", "drive", "tone", "clock", "depth", "regen", "coil", "tail", "splash", "drop", "glide"};
        for (int i = 0; i < pSteps; ++i) CHECK(host.paramIndex(ids[i]) == i);
        CHECK(host.paramIndex("d.8") == paramCount - 1);
        Glitcher unit;
        unit.prepare(rate);
        const Signal in = noise(8.0f);
        Values v = defaults;
        float worst = 0.0f, changed = 0.0f;
        for (std::size_t i = 0; i + frames <= in.size(); i += frames) {
            if (i >= in.size() / 2 && v[pPattern] < 0.5f) {   // pattern A, then B; a step past the 64th value set to what it is
                v[pPattern] = 1.0f;
                host.setParam(0, pPattern, 1.0f);
                v[paramCount - 1] = packed("L..M"), v[pSteps + 8] = packed("KKMM");
                host.setParam(0, paramCount - 1, v[paramCount - 1]);
                host.setParam(0, pSteps + 8, v[pSteps + 8]);
            }
            Signal l(in.begin() + static_cast<std::ptrdiff_t>(i), in.begin() + static_cast<std::ptrdiff_t>(i + frames)), r = l, wl = l, wr = l;
            cell::Transport t{};
            t.beat = static_cast<double>(i) * pace, t.beatsPerFrame = pace, t.tempo = 120.0, t.flags = cell::transportRunning;
            unit.process(wl.data(), wr.data(), frames, v.data(), t.beat, pace);
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, t, o));
            for (unsigned int k = 0; k < frames; ++k) {
                worst = std::max(worst, std::max(std::fabs(l[k] - wl[k]), std::fabs(r[k] - wr[k])));
                changed = std::max(changed, std::fabs(l[k] - in[i + k]));
            }
        }
        std::printf("glitch cell: worst %.2g against the sequencer, late %llu\n", static_cast<double>(worst), static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f && changed > 0.1f && host.lateBlocks() == 0);
        CHECK(host.paramText(0, host.paramIndex("d.8"), text, sizeof text) && std::strcmp(text, "L..M") == 0);   // beyond the first 64
    }

    if (failures == 0) std::printf("test_glitch: all passed\n");
    return failures == 0 ? 0 : 1;
}
