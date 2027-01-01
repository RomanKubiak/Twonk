// The VCS3: that nothing is joined without a pin and every hole joins what it says, its oscillators' pitch and waves, 0.32 V
// an octave, the ladder's corner and whistle, the shaper's times, the ring, the springs, the stick, the keys and the
// sequencer, boards full of random pins, and every preset's level.
#include "ACID/VCS3/Vcs3.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const std::string& what, bool ok)
{
    std::printf("%-86s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
constexpr unsigned block = 128;
constexpr float rate = 48000.0f;
using V = std::vector<float>;
struct Sound { V l, r; bool any = false; };

static double beatNow = 0.0;
static Sound run(Vcs3& s, float seconds, bool playing = false)
{
    Sound out;
    const double per = 2.0 / static_cast<double>(rate);   // 120
    for (unsigned n = 0; n < static_cast<unsigned>(seconds * rate); n += block) {
        float l[block] = {}, r[block] = {};
        s.setTransport(beatNow, per, playing);
        if (playing) beatNow += per * block;
        out.any = s.render(l, r, block) || out.any;
        out.l.insert(out.l.end(), l, l + block);
        out.r.insert(out.r.end(), r, r + block);
    }
    return out;
}
static float rms(const V& x, std::size_t from = 0, std::size_t to = ~std::size_t{0})
{
    to = std::min(to, x.size());
    double s = 0;
    for (std::size_t i = from; i < to; ++i) s += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return static_cast<float>(std::sqrt(s / static_cast<double>(std::max<std::size_t>(1, to - from))));
}
static float peak(const V& x) { float p = 0; for (float v : x) p = std::max(p, std::fabs(v)); return p; }
static bool sane(const V& x) { for (float v : x) if (!std::isfinite(v) || std::fabs(v) > 1.0f) return false; return true; }
/// How loud @p hz is in the last half second.
static double partial(const V& x, double hz)
{
    const std::size_t n = std::min<std::size_t>(24000, x.size()), from = x.size() - n;
    double re = 0, im = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(6.283185307 * static_cast<double>(i) / static_cast<double>(n)), p = 6.283185307 * hz * static_cast<double>(i) / static_cast<double>(rate);
        re += w * static_cast<double>(x[from + i]) * std::cos(p), im += w * static_cast<double>(x[from + i]) * std::sin(p);
    }
    return std::sqrt(re * re + im * im) / static_cast<double>(n) * 4.0;
}
/// The strongest frequency near @p about, within half an octave.
static double strongest(const V& x, double about)
{
    double best = 0, at = 0;
    for (double f = about * 0.71; f < about * 1.41; f *= 1.002)
        if (const double p = partial(x, f); p > best) best = p, at = f;
    return at;
}
static bool near(double a, double b, double by) { return std::fabs(a / b - 1.0) < by; }

static void pin(Vcs3& s, int row, int column, int kind = Vcs3::white)
{
    const int c = Vcs3::pinControl(row, column);
    s.set(c, Vcs3::withPin(s.get(c), column, kind));
}
/// Its board empty, its levels up, nothing that drifts.
static std::unique_ptr<Vcs3> bare()
{
    auto s = std::make_unique<Vcs3>();
    for (int c = Vcs3::pins; c < Vcs3::volume; ++c) s->set(c, 0);
    s->on.store(true);
    for (int c : {Vcs3::sine1, Vcs3::ramp1, Vcs3::square2, Vcs3::tri2, Vcs3::square3, Vcs3::tri3, Vcs3::noise, Vcs3::ring, Vcs3::filter, Vcs3::signal, Vcs3::reverb}) s->set(c, 0.8f);
    s->set(Vcs3::drift, 0);
    s->set(Vcs3::pan1, 0);
    s->set(Vcs3::pan2, 1);
    s->prepare(48000);
    return s;
}

int main()
{
    {
        auto s = bare();
        s->noteOn(60, 100);
        ck("no pins: not a sound, whatever is turned up", peak(run(*s, 0.5f).l) < 1e-5f);
        bool marks = true;
        float v = 0;
        for (int c = 0; c < 8; ++c) v = Vcs3::withPin(v, c, 1 + c % 3);
        for (int c = 0; c < 8; ++c) marks = marks && Vcs3::pinOf(v, c) == 1 + c % 3;
        v = Vcs3::withPin(v, 3, 0);
        ck("eight holes in one value, each its own", marks && Vcs3::pinOf(v, 3) == 0 && Vcs3::pinOf(v, 7) == 2 && v < 65536.0f);
    }
    {   // every row, seen by the meter and heard from both outputs
        std::string dead, cross;
        for (int r = 0; r < Vcs3::rows; ++r) {
            auto s = bare();
            s->set(Vcs3::freq3, Vcs3::dial3(200));
            s->set(Vcs3::rangeX, 1), s->set(Vcs3::rangeY, 1), s->set(Vcs3::stickX, 1), s->set(Vcs3::stickY, 1);
            s->set(Vcs3::trapezoid, 1), s->set(Vcs3::off, 0.05f), s->set(Vcs3::attack, 0), s->set(Vcs3::decay, 0.1f), s->set(Vcs3::meterTo, 1);
            pin(*s, Vcs3::rOsc1Sine, Vcs3::cFilter), pin(*s, Vcs3::rOsc1Sine, Vcs3::cRingA), pin(*s, Vcs3::rOsc2Tri, Vcs3::cRingB), pin(*s, Vcs3::rOsc1Sine, Vcs3::cEnvelope), pin(*s, Vcs3::rOsc1Sine, Vcs3::cReverb);
            pin(*s, r, Vcs3::cMeter), pin(*s, r, Vcs3::cOut1);
            s->noteOn(72, 127);
            const Sound x = run(*s, 0.5f);
            if (s->light(Vcs3::lMeter) < 0.05f) dead += std::string(" ") + Vcs3::rowName(r);
            const bool steady = r == Vcs3::rKeys || r == Vcs3::rTouch || r == Vcs3::rStickX || r == Vcs3::rStickY || r == Vcs3::rTrapezoid;   // held open by the key
            if (!steady && rms(x.l, 12000) < 0.005f) dead += std::string(" (out) ") + Vcs3::rowName(r);
            if (peak(x.r) > 1e-5f) cross += std::string(" ") + Vcs3::rowName(r);
        }
        ck("each row reaches the meter and an output:" + dead, dead.empty());
        ck("and only the output it is pinned to:" + cross, cross.empty());
    }
    {   // and every control column does something
        std::string dead;
        for (int c = Vcs3::cFreq1; c <= Vcs3::cLevel2; ++c) {
            V x[2];
            for (int with = 0; with < 2; ++with) {
                auto s = bare();
                pin(*s, Vcs3::rOsc1Ramp, Vcs3::cFilter), pin(*s, Vcs3::rOsc2Square, Vcs3::cFilter), pin(*s, Vcs3::rOsc3Tri, Vcs3::cFilter), pin(*s, Vcs3::rFilter, Vcs3::cEnvelope);
                pin(*s, Vcs3::rSignal, Vcs3::cReverb), pin(*s, Vcs3::rReverb, Vcs3::cOut1), pin(*s, Vcs3::rReverb, Vcs3::cOut2);
                s->set(Vcs3::freq3, Vcs3::dial3(100)), s->set(Vcs3::off, 0.2f), s->set(Vcs3::decay, 0.3f), s->set(Vcs3::stickX, 0.8f);
                if (with) pin(*s, Vcs3::rStickX, c);
                const Sound y = run(*s, 0.6f);
                x[with] = c == Vcs3::cLevel2 ? y.r : y.l;
            }
            V d = x[0];
            for (std::size_t i = 0; i < d.size(); ++i) d[i] -= x[1][i];
            if (rms(d) < 0.02f * rms(x[0])) dead += std::string(" ") + Vcs3::columnName(c);
        }
        ck("each control column is heard:" + dead, dead.empty());
    }
    {   // pitch: the keys by 0.32 V an octave, on all three and on the filter as an oscillator
        std::string off;
        for (int which = 0; which < 4; ++which)
            for (int n : {36, 48, 60, 67, 84}) {
                auto s = bare();
                static constexpr int row[4] = {Vcs3::rOsc1Sine, Vcs3::rOsc2Tri, Vcs3::rOsc3Tri, Vcs3::rFilter}, to[4] = {Vcs3::cFreq1, Vcs3::cFreq2, Vcs3::cFreq3, Vcs3::cCutoff};
                s->set(Vcs3::freq1, Vcs3::dial(261.6256f)), s->set(Vcs3::freq2, Vcs3::dial(261.6256f)), s->set(Vcs3::freq3, Vcs3::dial3(261.6256f));
                s->set(Vcs3::cutoff, std::log2(261.6256f / 5.0f) / 11.5f), s->set(Vcs3::response, 0.85f);
                pin(*s, row[which], Vcs3::cOut1), pin(*s, Vcs3::rKeys, to[which]);
                s->noteOn(n, 100);
                const V x = run(*s, which == 3 ? 3.0f : 1.2f).l;
                const double want = 440.0 * std::exp2((n - 69) / 12.0), is = strongest(x, want);
                char t[60];
                std::snprintf(t, sizeof t, " %d:%d %+.0fc", which, n, 1200.0 * std::log2(is / want));
                if (!near(is, want, which == 3 ? 0.03 : 0.004)) off += t;
            }
        ck("the keys play in tune:" + off, off.empty());
        auto s = bare();
        s->set(Vcs3::freq1, Vcs3::dial(200)), s->set(Vcs3::rangeX, 0.32f / 2.0f * 3.0f), s->set(Vcs3::stickX, 1);   // 0.96 V
        pin(*s, Vcs3::rOsc1Sine, Vcs3::cOut1), pin(*s, Vcs3::rStickX, Vcs3::cFreq1);
        ck("0.96 V from the stick is three octaves", near(strongest(run(*s, 0.8f).l, 1600), 1600, 0.006));
        auto y = bare();
        y->set(Vcs3::freq1, Vcs3::dial(200)), y->set(Vcs3::rangeX, 0.48f), y->set(Vcs3::stickX, 1);
        pin(*y, Vcs3::rOsc1Sine, Vcs3::cOut1), pin(*y, Vcs3::rStickX, Vcs3::cFreq1, Vcs3::yellow);
        ck("...and through a yellow pin, one and a bit", near(strongest(run(*y, 0.8f).l, 414), 200.0 * std::exp2(3 * 0.35), 0.006));
    }
    {   // the waves
        const auto wave = [](int row, int shape, float k, float hz) {
            auto s = bare();
            s->set(shape, k);
            s->set(Vcs3::freq1, Vcs3::dial(hz)), s->set(Vcs3::freq2, Vcs3::dial(hz)), s->set(Vcs3::freq3, Vcs3::dial3(std::min(hz, 500.0f)));
            pin(*s, row, Vcs3::cOut1);
            s->set(Vcs3::level1, 0.3f);
            return run(*s, 0.7f).l;
        };
        const V sine = wave(Vcs3::rOsc1Sine, Vcs3::shape1, 0.5f, 400), half = wave(Vcs3::rOsc1Sine, Vcs3::shape1, 0.0f, 400), ramp = wave(Vcs3::rOsc1Ramp, Vcs3::shape1, 0.5f, 400);
        ck("osc 1: a sine in SHAPE's middle", partial(sine, 800) < 0.01 * partial(sine, 400) && partial(sine, 1200) < 0.01 * partial(sine, 400));
        ck("...halves of one at its end, with their own harmonics (1, 1/5, 3/35)", near(partial(half, 800) / partial(half, 400), 0.2, 0.05) && near(partial(half, 1200) / partial(half, 400), 3.0 / 35, 0.08));
        ck("...and a ramp (1, 1/2, 1/3)", near(partial(ramp, 800) / partial(ramp, 400), 0.5, 0.05) && near(partial(ramp, 1200) / partial(ramp, 400), 1.0 / 3, 0.05));
        const V even = wave(Vcs3::rOsc2Square, Vcs3::shape2, 0.5f, 400), tri = wave(Vcs3::rOsc2Tri, Vcs3::shape2, 0.5f, 400), saw = wave(Vcs3::rOsc2Tri, Vcs3::shape2, 0.0f, 400);
        ck("osc 2: a square in the middle, a triangle beside it", partial(even, 800) < 0.02 * partial(even, 400) && near(partial(even, 1200) / partial(even, 400), 1.0 / 3, 0.06) &&
                                                                     partial(tri, 800) < 0.02 * partial(tri, 400) && near(partial(tri, 1200) / partial(tri, 400), 1.0 / 9, 0.08));
        ck("...a saw at the end", near(partial(saw, 800) / partial(saw, 400), 0.5, 0.06));
        // nothing folded down: between the harmonics of a high note there is silence
        double worst = 0;
        for (const V& x : {wave(Vcs3::rOsc1Ramp, Vcs3::shape1, 0.5f, 3300), wave(Vcs3::rOsc2Square, Vcs3::shape2, 0.4f, 3300), wave(Vcs3::rOsc2Tri, Vcs3::shape2, 0.1f, 3300)})
            for (double f = 500; f < 16000; f += 237)
                if (std::fabs(std::remainder(f, 3300)) > 200) worst = std::max(worst, partial(x, f) / partial(x, 3300));
        std::printf("  the loudest folded back: %.0f dB\n", 20 * std::log10(worst));
        ck("a high note's harmonics do not fold back", worst < 0.006);
    }
    {   // the ladder
        const auto through = [](float hz, float response, float at) {
            auto s = bare();
            s->set(Vcs3::sine1, 0.15f), s->set(Vcs3::freq1, Vcs3::dial(hz));
            s->set(Vcs3::cutoff, std::log2(at / 5.0f) / 11.5f), s->set(Vcs3::response, response);
            pin(*s, Vcs3::rOsc1Sine, Vcs3::cFilter), pin(*s, Vcs3::rFilter, Vcs3::cOut1);
            return 20.0 * std::log10(partial(run(*s, 0.8f).l, static_cast<double>(hz)) + 1e-9);
        };
        const double low = through(40, 0, 1000), one = through(1000, 0, 1000), four = through(4000, 0, 1000), eight = through(8000, 0, 1000);
        std::printf("  open: 1 kHz %.1f dB, 4 kHz %.1f dB, 8 kHz %.1f dB \n", one - low, four - low, eight - low);
        // Stinchcombe's transfer function of it: 1 / (s^4 + 8.335 s^3 + 20.207 s^2 + 13.677 s + 1), whistling at s = 1.281j
        const auto h = [](double x) { x *= 1.281; const double re = x * x * x * x - 20.207 * x * x + 1, im = 13.677 * x - 8.335 * x * x * x; return -10 * std::log10(re * re + im * im); };
        ck("its curve is the circuit's", std::fabs(one - low - (h(1) - h(0.04))) < 1.0 && std::fabs(four - low - (h(4) - h(0.04))) < 1.5 && std::fabs(eight - low - (h(8) - h(0.04))) < 2.0);
        ck("RESPONSE lifts the corner, and keeps the lows", through(1000, 0.6f, 1000) > one + 15 && std::fabs(through(40, 0.6f, 1000) - low) < 1.5);
        auto s = bare();
        s->set(Vcs3::cutoff, std::log2(3000 / 5.0f) / 11.5f), s->set(Vcs3::response, 0.65f);
        pin(*s, Vcs3::rFilter, Vcs3::cOut1);
        const float before = rms(run(*s, 1.0f).l, 24000);
        s->set(Vcs3::response, 0.85f);
        const V x = run(*s, 1.5f).l;
        ck("it is silent at 6.5, whistles at 8.5, where FREQUENCY says", before < 1e-3f && rms(x, 48000) > 0.05f && near(strongest(x, 3000), 3000, 0.04));
    }
    {   // the shaper
        const auto times = [](float a, float on, float d, float off, float seconds) {   // when the trapezoid is up, at the top, down, up again
            auto s = bare();
            s->set(Vcs3::attack, a), s->set(Vcs3::onTime, on), s->set(Vcs3::decay, d), s->set(Vcs3::off, off);
            run(*s, 0.08f);
            s->noteOn(60, 100);
            run(*s, 0.004f);
            s->noteOff(60);
            std::vector<float> e;
            for (float t = 0; t < seconds; t += static_cast<float>(block) / rate) run(*s, 0.001f), e.push_back(s->light(Vcs3::lTrapezoid));
            return e;
        };
        const float step = static_cast<float>(block) / rate;
        const auto e = times(0.6f, 0.4f, 0.5f, 1.0f, 3.0f);
        float up = 0, top = 0, whole = 0;
        for (float x : e) { if (x >= 1.0f) top += step; if (x > 0.0f) whole += step; if (x > 0 && x < 1 && top <= 0) up += step; }
        std::printf("  up %.3f (%.3f) top %.3f (%.3f) down %.3f (%.3f)\n", up, Vcs3::attackSeconds(0.6f), top, Vcs3::onSeconds(0.4f), whole - up - top, Vcs3::decaySeconds(0.5f));
        ck("ATTACK, ON and DECAY last what they say", near(up + 0.005f, Vcs3::attackSeconds(0.6f), 0.1) && near(top, Vcs3::onSeconds(0.4f), 0.05) && near(whole - up - top, Vcs3::decaySeconds(0.5f), 0.1));
        ck("with OFF at MANUAL it waits", e.back() == 0.0f);
        const auto r = times(0.0f, 0.0f, 0.2f, 0.5f, 3.0f);
        int starts = 0;
        for (std::size_t i = 1; i < r.size(); ++i) starts += r[i - 1] == 0.0f && r[i] > 0.0f;
        const float every = Vcs3::attackSeconds(0) + Vcs3::decaySeconds(0.2f) + Vcs3::offSeconds(0.5f);
        ck("else it goes round by itself", std::abs(static_cast<float>(starts) - 3.0f / every) <= 1.5f && starts > 5);
        auto s = bare();
        s->set(Vcs3::attack, 0), s->set(Vcs3::onTime, 0), s->set(Vcs3::decay, 0.1f);
        pin(*s, Vcs3::rOsc1Sine, Vcs3::cEnvelope), pin(*s, Vcs3::rSignal, Vcs3::cOut1);
        ck("shut, the shaper lets nothing by", peak(run(*s, 0.2f).l) < 1e-5f);
        s->noteOn(60, 100);
        ck("...open as long as a key is held", rms(run(*s, 1.0f).l, 40000) > 0.05f);
        s->noteOff(60);
        ck("...and the red button is a key", rms(run(*s, 0.5f).l, 12000) < 1e-5f && (s->set(Vcs3::button, 1), rms(run(*s, 0.5f).l, 12000) > 0.05f));
    }
    {   // the ring: two sines become their sum and their difference
        auto s = bare();
        s->set(Vcs3::freq1, Vcs3::dial(1000)), s->set(Vcs3::freq2, Vcs3::dial(300)), s->set(Vcs3::shape2, 0.5f);
        pin(*s, Vcs3::rOsc1Sine, Vcs3::cRingA), pin(*s, Vcs3::rOsc2Tri, Vcs3::cRingB), pin(*s, Vcs3::rRing, Vcs3::cOut1);
        const V x = run(*s, 0.7f).l;
        ck("the ring modulator: sum and difference, neither of the two", partial(x, 700) > 0.02 && near(partial(x, 700), partial(x, 1300), 0.03) && partial(x, 1000) < 0.02 * partial(x, 700) && partial(x, 300) < 0.02 * partial(x, 700));
    }
    {   // the springs
        auto s = bare();
        s->set(Vcs3::mix, 1), s->set(Vcs3::attack, 0), s->set(Vcs3::onTime, 0), s->set(Vcs3::decay, 0);
        pin(*s, Vcs3::rNoise, Vcs3::cEnvelope), pin(*s, Vcs3::rSignal, Vcs3::cReverb), pin(*s, Vcs3::rReverb, Vcs3::cOut1);
        run(*s, 0.1f);
        s->noteOn(60, 127);
        run(*s, 0.003f);
        s->noteOff(60);
        const V x = run(*s, 3.0f).l;
        const float early = rms(x, 0, 1900), first = rms(x, 2400, 9600), later = rms(x, 48000, 57600), last = rms(x, 130000);
        std::printf("  early %.5f first %.5f later %.5f last %.5f\n", early, first, later, last);
        ck("a click comes back from the springs, again and again, and dies away", early < 0.1f * first && later > 0.01f * first && later < 0.5f * first && last < 0.2f * later);
    }
    {   // the keys
        auto s = bare();
        pin(*s, Vcs3::rKeys, Vcs3::cMeter);
        const auto volts = [&] { run(*s, 0.3f); return s->light(Vcs3::lMeter); };
        s->noteOn(72, 100);
        const float c5 = volts();
        s->noteOn(48, 100);
        const float c3 = volts();
        s->noteOff(48);
        const float back = volts();
        s->noteOff(72);
        ck("a key is a voltage; let go of, the one before it, then it stays", near(c5, 0.32, 0.01) && near(c3, -0.32, 0.01) && near(back, 0.32, 0.01) && near(volts(), 0.32, 0.01));
        s->midiBend.store(1);
        ck("the wheel bends it two semitones", near(volts(), 0.32 * 14 / 12, 0.01));
        s->set(Vcs3::bendTo, 1);
        ck("...or is the stick's", near(volts(), 0.32, 0.01));
        s->midiBend.store(0);
        s->set(Vcs3::glide, 0.9f);
        s->noteOn(48, 100);
        run(*s, 0.05f);
        const float under = s->light(Vcs3::lMeter);
        ck("GLIDE takes it there slowly", under > -0.2f && under < 0.31f && volts() < 0.1f);
        auto t = bare();
        pin(*t, Vcs3::rTouch, Vcs3::cMeter);
        t->noteOn(60, 30);
        run(*t, 0.3f);
        const float soft = t->light(Vcs3::lMeter);
        t->noteOn(62, 120);
        run(*t, 0.3f);
        ck("how hard is a voltage too", soft > 0.1f && near(t->light(Vcs3::lMeter) / soft, 4.0, 0.03));
    }
    {   // the sequencer
        auto s = bare();
        pin(*s, Vcs3::rKeys, Vcs3::cMeter);
        s->set(Vcs3::sqRun, 1), s->set(Vcs3::sqSync, 0), s->set(Vcs3::sqClock, 0.5f);
        std::set<int> steps;
        float least = 9, highest = -9;
        for (int st = 0; st < 16; ++st) s->set(Vcs3::sqKnob(0, st), static_cast<float>(st % 5) / 24.0f * 6.0f);
        bool gates = false;
        for (int k = 0; k < 900; ++k) {
            run(*s, 0.005f);
            steps.insert(s->sqStepShown());
            gates = gates || s->gateShown();
            least = std::min(least, s->light(Vcs3::lMeter)), highest = std::max(highest, s->light(Vcs3::lMeter));
        }
        ck("the sequencer plays the keys' row", steps.size() >= 16 && gates && near(highest - least, 0.64, 0.05));
    }
    {   // resting, and not
        auto s = bare();
        ck("quiet for a while it still listens", run(*s, 5.0f).any);
        for (int k = 0; k < 9; ++k) run(*s, 5.0f);
        const bool rests = !run(*s, 0.1f).any;
        s->noteOn(60, 100);
        ck("...for long, it rests until a key", rests && run(*s, 0.1f).any);
        s->noteOff(60);
        for (int k = 0; k < 11; ++k) run(*s, 5.0f);
        const bool again = !run(*s, 0.1f).any;
        const int hole = Vcs3::pinControl(Vcs3::rOsc1Sine, Vcs3::cOut1);
        s->set(hole, Vcs3::withPin(s->get(hole), Vcs3::cOut1, Vcs3::white));
        s->set(Vcs3::sine1, 0.7f);
        ck("...or a pin, with no key", again && run(*s, 0.5f).any);
        s->on.store(false);
        run(*s, 1.0f);
        ck("switched off it costs nothing", !run(*s, 0.1f).any);
    }
    {   // every control at both ends, and boards nobody would dare: nothing may run away
        std::mt19937 dice(7);
        bool ok = true;
        for (int c = 0; c < Vcs3::sqKnobs; ++c) {
            if (c >= Vcs3::pins && c < Vcs3::volume) continue;
            for (int end = 0; end < 2; ++end) {
                Vcs3 s;
                s.on.store(true);
                s.prepare(48000);
                s.set(c, end ? static_cast<float>(std::max(1, Vcs3::spec(c).positions - 1)) : 0.0f);
                s.noteOn(50, 100);
                const Sound x = run(s, 0.12f);
                if (!sane(x.l) || !sane(x.r)) ok = false, std::printf("  %s at %d\n", Vcs3::spec(c).name, end);
            }
        }
        ck("every control at its ends", ok);
        bool storms = true;
        for (int k = 0; k < 60; ++k) {
            Vcs3 s;
            s.on.store(true);
            s.prepare(k % 5 ? 48000 : 96000);
            for (int c = 0; c < Vcs3::pins; ++c) s.set(c, Vcs3::spec(c).positions ? 0.0f : static_cast<float>(dice() % 1001) / 1000.0f);
            for (int c = Vcs3::pins; c < Vcs3::volume; ++c) s.set(c, static_cast<float>(k == 0 ? 0x5555 : dice() & dice() & (k % 3 ? dice() : ~0u) & 0xFFFF));
            s.noteOn(static_cast<int>(dice() % 128), 127);
            const Sound x = run(s, 0.5f);
            if (!sane(x.l) || !sane(x.r)) storms = false, std::printf("  board %d\n", k);
        }
        ck("sixty boards of random pins, one of them full", storms);
    }
    {   // the sounds
        std::set<std::string> names;
        bool ok = true;
        for (const Vcs3::Preset& p : Vcs3::presets()) {
            names.insert(p.name);
            Vcs3 s;
            s.on.store(true);
            for (const auto& [c, value] : p.values) {
                s.set(c, value);
                if (!Vcs3::ofSound(c)) ok = false, std::printf("  %s sets %s\n", p.name, Vcs3::spec(c).name);
            }
            s.prepare(48000);
            V l, r;
            for (int n : {48, 55, 60, 63}) {
                s.noteOn(n, 100);
                for (const Sound& x : {run(s, 0.5f), (s.noteOff(n), run(s, 0.5f))}) l.insert(l.end(), x.l.begin(), x.l.end()), r.insert(r.end(), x.r.begin(), x.r.end());
            }
            float loud = 0;
            for (std::size_t i = 0; i + 9600 <= l.size(); i += 4800) loud = std::max(loud, std::hypot(rms(l, i, i + 9600), rms(r, i, i + 9600)));
            const float db = 20 * std::log10(loud + 1e-9f), top = std::max(peak(l), peak(r));
            std::printf("  %-26s %6.1f dB, peak %.2f\n", p.name, static_cast<double>(db), static_cast<double>(top));
            const bool empty = std::string(p.name) == "ALL PINS OUT";
            if (!sane(l) || !sane(r) || (empty ? top > 1e-5f : db < -20 || db > -7)) ok = false, std::printf("    ^\n");
        }
        ck("the sounds: named apart, none too soft or loud", ok && names.size() == Vcs3::presets().size());
    }
    {
        Vcs3 s;
        s.on.store(true);
        s.prepare(48000);
        s.noteOn(48, 100);
        const auto from = std::chrono::steady_clock::now();
        run(s, 4.0f);
        std::printf("  4 s of LONDON 1969 in %.0f ms (with the sanitizers)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
    std::printf("%s\n", fails ? "FAILED" : "all vcs3 tests passed");
    return fails ? 1 : 0;
}
