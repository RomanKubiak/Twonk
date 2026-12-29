// The BLAST drum model: each rhythm instrument sounds, stays in range and comes to rest; the
// firmware effects (drill, freeze, falls, LFOs) do what they say.
#include "DRUMS/BLAST/BlastDrum.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

constexpr unsigned rate = 48000;

static std::vector<float> render(BlastDrum& d, unsigned frames)
{
    std::vector<float> out(frames);
    for (unsigned at = 0; at < frames; at += 256) d.process(out.data() + at, std::min(256u, frames - at));
    return out;
}

static float peak(const std::vector<float>& v, unsigned from = 0, unsigned to = ~0u)
{
    float p = 0;
    for (unsigned i = from; i < v.size() && i < to; ++i) p = std::max(p, std::fabs(v[i]));
    return p;
}

static bool finite(const std::vector<float>& v)
{
    for (float x : v) if (!std::isfinite(x)) return false;
    return true;
}

/// Rising zero crossings a second in the first @p frames: a rough pitch.
static float crossingsHz(const std::vector<float>& v, unsigned from, unsigned frames)
{
    int n = 0;
    for (unsigned i = from + 1; i < from + frames; ++i) if (v[i - 1] < 0 && v[i] >= 0) ++n;
    return n * float(rate) / float(frames);
}

/// Onsets: where a 2 ms window's peak jumps up after a quieter stretch.
static int onsets(const std::vector<float>& v)
{
    const unsigned w = rate / 500;
    int n = 0;
    float last = 0;
    for (unsigned at = 0; at + w <= v.size(); at += w) {
        const float p = peak(v, at, at + w);
        if (p > 0.05f && p > last * 2.5f) ++n;
        last = p;
    }
    return n;
}

int main()
{
    const char* names[] = {"BD", "SD", "TOM", "HAT", "CYM"};
    for (int inst = 0; inst < BlastDrum::instrumentCount; ++inst) {
        BlastDrum d;
        d.setSampleRate(rate);
        CHECK(!d.sounding());
        BlastDrum::Settings s;
        s.instrument = inst;
        s.tuneHz = inst == BlastDrum::bassDrum ? 150.0f : 400.0f;
        s.decay = 7;
        BlastDrum::Hit h;
        h.gate = rate / 8;
        d.hit(s, h);
        CHECK(d.sounding());
        const std::vector<float> a = render(d, rate * 3);
        const float p = peak(a);
        std::printf("%-4s peak %.3f, first 50 ms %.3f, after 2 s %.5f\n", names[inst], p, peak(a, 0, rate / 20), peak(a, rate * 2));
        CHECK(finite(a));
        CHECK(p > 0.05f);          // it sounds
        CHECK(p < 1.2f);           // and stays in range
        CHECK(peak(a, rate * 2) < 1e-3f);
        CHECK(!d.sounding());      // and rests
    }

    {   // the level of the hit attenuates
        BlastDrum loud, quiet;
        loud.setSampleRate(rate), quiet.setSampleRate(rate);
        BlastDrum::Settings s;
        BlastDrum::Hit h;
        h.gate = rate / 8;
        loud.hit(s, h);
        h.level = 0.25f;
        quiet.hit(s, h);
        const float pl = peak(render(loud, rate / 4)), pq = peak(render(quiet, rate / 4));
        std::printf("level: full %.3f, quarter %.3f\n", pl, pq);
        CHECK(pq < pl * 0.4f && pq > pl * 0.1f);
    }

    {   // the pitch fall drops the kick's pitch, as the device's: F-number 640 (30 Hz) at the
        // fastest fall loses 2000 a second, so 0.2..0.3 s in the channel is near 30 - 23.7 = 6.3 Hz
        BlastDrum d;
        d.setSampleRate(rate);
        BlastDrum::Settings s;
        s.tuneHz = 640.0f * 49715.9f / 1048576.0f;
        s.mult = 8;                // x8 on the sounding operator, for counting
        s.modLevel = 0;            // a plain sine
        s.fall = 1.0f;
        s.decay = 12;
        BlastDrum::Hit h;
        h.gate = rate;
        d.hit(s, h);
        const std::vector<float> a = render(d, rate / 2);
        const float early = crossingsHz(a, 0, rate / 50), late = crossingsHz(a, rate / 5, rate * 3 / 10);
        std::printf("fall: %.0f Hz -> %.0f Hz\n", early, late);
        CHECK(early > 150.0f && late < early * 0.4f);  // 20 ms of crossings: 50 Hz steps
    }

    {   // a negative fall rises, and stops at the top of block 0 (48.5 Hz on the channel)
        BlastDrum d;
        d.setSampleRate(rate);
        BlastDrum::Settings s;
        s.tuneHz = 10.0f;
        s.mult = 8;
        s.modLevel = 0;
        s.fall = -1.0f;
        s.decay = 15;
        BlastDrum::Hit h;
        h.gate = rate * 2;
        d.hit(s, h);
        const std::vector<float> a = render(d, rate * 3 / 2);
        const float early = crossingsHz(a, 0, rate / 50), late = crossingsHz(a, rate, rate / 2);
        std::printf("rise: %.0f Hz -> %.0f Hz\n", early, late);
        CHECK(early < 120.0f && std::fabs(late - 8.0f * 48.5f) < 12.0f);
    }

    {   // no fall: TUNE is the pitch (x1)
        BlastDrum d;
        d.setSampleRate(rate);
        BlastDrum::Settings s;
        s.tuneHz = 220.0f;
        s.modLevel = 0;
        s.fall = 0.0f;
        s.decay = 12;
        BlastDrum::Hit h;
        h.gate = rate;
        d.hit(s, h);
        const std::vector<float> a = render(d, rate / 2);
        const float hz = crossingsHz(a, rate / 20, rate / 4);
        std::printf("tune 220: %.1f Hz\n", hz);
        CHECK(std::fabs(hz - 220.0f) < 6.0f);
    }

    {   // drill strikes the key again within the gate
        BlastDrum d;
        d.setSampleRate(rate);
        BlastDrum::Settings s;
        s.instrument = BlastDrum::snare;
        s.decay = 4;
        s.drill = 3;               // x4
        BlastDrum::Hit h;
        h.gate = rate / 2;
        d.hit(s, h);
        const int n = onsets(render(d, rate * 3 / 4));
        std::printf("drill x4: %d onsets\n", n);
        CHECK(n == 4);
    }

    {   // freeze: an open decay holds past the gate, as the key-off is never written
        BlastDrum frozen, plain;
        frozen.setSampleRate(rate), plain.setSampleRate(rate);
        BlastDrum::Settings s;
        s.instrument = BlastDrum::tom;
        s.decay = 15;
        s.attack = 0;
        BlastDrum::Hit h;
        h.gate = rate / 10;
        plain.hit(s, h);
        s.freezeSeconds = 0.05f;
        frozen.hit(s, h);
        const std::vector<float> a = render(plain, rate), b = render(frozen, rate);
        std::printf("freeze: plain after 0.8 s %.4f, frozen %.4f\n", peak(a, rate * 8 / 10), peak(b, rate * 8 / 10));
        CHECK(peak(a, rate * 8 / 10) < 0.02f);
        CHECK(peak(b, rate * 8 / 10) > 0.1f);
        CHECK(frozen.sounding());
        s.freezeSeconds = 0.0f;   // the next hit lets go again
        frozen.hit(s, h);
        render(frozen, rate * 2);
        CHECK(!frozen.sounding());
    }

    {   // tremolo moves the level
        BlastDrum d;
        d.setSampleRate(rate);
        BlastDrum::Settings s;
        s.instrument = BlastDrum::tom;
        s.decay = 15;
        s.tremDepth = 1.0f;
        s.tremRate = 8.0f;
        s.tremShape = 4;          // square
        BlastDrum::Hit h;
        h.gate = rate;
        d.hit(s, h);
        const std::vector<float> a = render(d, rate / 2);
        float lo = 10, hi = 0;
        for (unsigned at = rate / 50; at + rate / 100 < a.size(); at += rate / 100) {
            const float p = peak(a, at, at + rate / 100);
            lo = std::min(lo, p), hi = std::max(hi, p);
        }
        std::printf("tremolo: %.3f .. %.3f\n", lo, hi);
        CHECK(hi > lo * 4.0f);
    }

    {   // every waveform and multiplier on every instrument, with the effects on: finite, in range
        for (int inst = 0; inst < BlastDrum::instrumentCount; ++inst)
            for (int wave = 0; wave < 8; ++wave) {
                BlastDrum d;
                d.setSampleRate(44100);
                BlastDrum::Settings s;
                s.instrument = inst;
                s.wave = s.modWave = wave;
                s.mult = s.modMult = (wave * 2 + inst) & 15;
                s.feedback = 7;
                s.modLevel = 63;
                s.fall = s.modFall = 0.7f;
                s.vibDepth = 0.5f, s.vibShape = wave;
                s.tremDepth = 0.5f, s.tremShape = 9 - wave;
                s.wiggle = 1.0f;
                s.drill = 5;
                BlastDrum::Hit h;
                h.gate = 6000;
                h.pitch = 12;
                d.hit(s, h);
                const std::vector<float> a = render(d, 22050);
                CHECK(finite(a));
                CHECK(peak(a) < 1.5f);
            }
    }

    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
