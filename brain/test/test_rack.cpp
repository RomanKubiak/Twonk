// The ATTACK drum model (the RackAttack): the scales are the manual's, the oscillators, crack,
// filter and envelopes do what they say, and every factory sound plays, stays in range and stops.
#include "DrumPresets.hpp"
#include "DrumSynth.hpp"
#include "RackDrum.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

constexpr unsigned rate = 48000;

static std::vector<float> render(RackDrum& d, unsigned frames)
{
    std::vector<float> left(frames, 0.0f), right(frames, 0.0f);
    for (unsigned at = 0; at < frames; at += 256) d.process(left.data() + at, right.data() + at, std::min(256u, frames - at));
    for (unsigned i = 0; i < frames; ++i) left[i] = 0.5f * (left[i] + right[i]);
    return left;
}

static float peak(const std::vector<float>& v, unsigned from = 0, unsigned to = ~0u)
{
    float p = 0;
    for (unsigned i = from; i < v.size() && i < to; ++i) p = std::max(p, std::fabs(v[i]));
    return p;
}

static float crossingsHz(const std::vector<float>& v, unsigned from, unsigned frames)
{
    int n = 0;
    for (unsigned i = from + 1; i < from + frames; ++i) if (v[i - 1] < 0 && v[i] >= 0) ++n;
    return n * float(rate) / float(frames);
}

static bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance * std::fabs(b); }

/// A preset's ATTACK values as RackDrum settings, as DrumSynth reads them.
static RackDrum::Settings settingsOf(const DrumPreset& p)
{
    auto v = [&](int which) { return static_cast<int>(std::lround(p.values[static_cast<std::size_t>(which)])); };
    using S = DrumSynth;
    RackDrum::Settings s;
    for (int o = 0; o < 2; ++o) {
        const int b = o == 0 ? S::raO1Shape : S::raO2Shape;
        s.osc[o] = RackDrum::Osc{v(b), v(b + 1), v(b + 2), v(b + 3), v(b + 4), v(b + 5), v(b + 6), v(b + 7)};
    }
    s.fm = v(S::raFm); s.fmMod = v(S::raFmMod); s.fmCtl = v(S::raFmCtl); s.fmSource = v(S::raFmSrc); s.fmControl = v(S::raFmCtlSrc);
    s.mix1 = v(S::raMix1); s.mix2 = v(S::raMix2); s.ring = v(S::raRing);
    s.osc2Mod = v(S::raO2Mod); s.osc2Ctl = v(S::raO2Ctl); s.osc2Source = v(S::raO2Src); s.osc2Control = v(S::raO2CtlSrc);
    s.crackMix = v(S::raCrackMix); s.crackSpeed = v(S::raCrackSpeed); s.crackLength = v(S::raCrackLength);
    s.filterType = v(S::raFilterType); s.cutoff = v(S::raCutoff); s.reso = v(S::raReso); s.drive = v(S::raDrive); s.keytrack = v(S::raKeytrack);
    for (int m = 0; m < 2; ++m) {
        const int b = m == 0 ? S::raCut1Mod : S::raCut2Mod;
        s.cutMod[m] = v(b); s.cutCtl[m] = v(b + 1); s.cutSource[m] = v(b + 2); s.cutControl[m] = v(b + 3);
    }
    s.volume = v(S::raVolume); s.volMod = v(S::raVolMod); s.volSource = v(S::raVolSrc);
    s.pan = v(S::raPan); s.panMod = v(S::raPanMod); s.panCtl = v(S::raPanCtl); s.panSource = v(S::raPanSrc); s.panControl = v(S::raPanCtlSrc);
    for (int e = 0; e < 2; ++e) {
        const int b = e == 0 ? S::raE1Attack : S::raE2Attack;
        s.env[e] = RackDrum::Env{v(b), v(b + 1), v(b + 2), v(b + 3), v(b + 4)};
    }
    s.lfo[0] = RackDrum::Lfo{v(S::raL1Speed), v(S::raL1Shape), v(S::raL1Sync)};
    s.lfo1OneShot = v(S::raL1OneShot) != 0;
    s.lfo[1] = RackDrum::Lfo{v(S::raL2Speed), v(S::raL2Shape), v(S::raL2Sync)};
    s.lfo2Mod = v(S::raL2Mod); s.lfo2Control = v(S::raL2CtlSrc);
    s.transpose = v(S::raTranspose);
    return s;
}

int main()
{
    // --- the scales: the manual's numbers ---
    CHECK(near(RackDrum::pitchHz(0, 0), 0.0079f, 0.02f));        // C-11
    CHECK(near(RackDrum::pitchHz(127, 0), 18700.0f, 0.02f));     // D10
    CHECK(near(RackDrum::pitchHz(90, 0), 261.63f, 0.001f));      // C4
    CHECK(near(RackDrum::pitchHz(90, 64), 277.18f, 0.001f));     // 100 cents up
    CHECK(near(RackDrum::cutoffHz(64), 440.0f, 0.001f));         // "64 ... oscillates with 440Hz"
    CHECK(near(RackDrum::crackHz(0), 1.0f, 0.001f) && near(RackDrum::crackHz(127), 5000.0f, 0.001f));
    CHECK(near(RackDrum::decaySeconds(32), 0.045f, 0.001f));     // the side stick's 45 ms
    CHECK(RackDrum::attackSeconds(0) == 0.0f);
    CHECK(RackDrum::fmCycles(127) == 8.0f && RackDrum::fmCycles(0) == 0.0f);

    // --- a plain sine: its pitch, its level, its end ---
    {
        RackDrum d;
        d.setSampleRate(rate);
        RackDrum::Settings s;   // the initial sound: a sine at C4, decay 80
        s.env[1].decay = 60;
        d.hit(s, RackDrum::Hit{});
        const std::vector<float> out = render(d, rate * 3);
        CHECK(near(crossingsHz(out, 0, rate / 4), 261.6f, 0.03f));
        CHECK(peak(out, 0, 480) > 0.4f && peak(out, 0, 480) < 1.0f);
        CHECK(!d.sounding());
        CHECK(peak(out, rate * 5 / 2) < 1e-4f);
    }

    // --- pitch modulation: envelope 1 raises osc 1 at the start ---
    {
        RackDrum d;
        d.setSampleRate(rate);
        RackDrum::Settings s;
        s.osc[0].pitch = 70;  // 65 Hz
        s.osc[0].pitchMod = 127;
        s.osc[0].pitchSource = RackDrum::env1;
        s.env[0].decay = 40;
        s.env[1].decay = 80;
        d.hit(s, RackDrum::Hit{});
        const std::vector<float> out = render(d, rate);
        CHECK(crossingsHz(out, 0, rate / 50) > 4.0f * crossingsHz(out, rate / 2, rate / 4));
    }

    // --- the crack modulator: LENGTH bursts, then a steady tone ---
    {
        RackDrum d;
        d.setSampleRate(rate);
        RackDrum::Settings s;
        s.osc[0].shape = RackDrum::noise;
        s.crackMix = 127;
        s.crackSpeed = 70;    // ~109 Hz
        s.crackLength = 3;
        s.env[1].decay = 90;
        d.hit(s, RackDrum::Hit{});
        const std::vector<float> out = render(d, rate / 4);
        const float hz = RackDrum::crackHz(70);
        const unsigned period = static_cast<unsigned>(rate / hz);
        // each cycle falls to nothing at its end
        for (int c = 0; c < 3; ++c)
            CHECK(peak(out, (c + 1) * period - period / 12, (c + 1) * period - 2) < 0.35f * peak(out, c * period, c * period + period / 8));
        // after three no more
        CHECK(peak(out, 3 * period + period * 7 / 8, 4 * period - 2) > 0.5f * peak(out, 3 * period, 3 * period + period / 8));
    }

    // --- a self-oscillating filter sings at its cutoff, from nothing ---
    {
        RackDrum d;
        d.setSampleRate(rate);
        RackDrum::Settings s;
        s.mix1 = 0;
        s.reso = 127;
        s.cutoff = 64;
        s.env[1].decay = 90;
        d.hit(s, RackDrum::Hit{});
        const std::vector<float> out = render(d, rate);
        CHECK(peak(out, rate / 4, rate / 2) > 0.05f);
        CHECK(near(crossingsHz(out, rate / 4, rate / 4), 440.0f, 0.06f));
    }

    // --- the release: none set, a held sound still lets go at the end of the gate ---
    {
        RackDrum d;
        d.setSampleRate(rate);
        RackDrum::Settings s;
        s.env[1].sustain = 127;
        s.env[1].decay = 40;
        RackDrum::Hit hit;
        hit.gate = rate / 10;
        d.hit(s, hit);
        const std::vector<float> out = render(d, rate * 2);
        CHECK(peak(out, rate / 20, rate / 10) > 0.4f);
        CHECK(!d.sounding());
    }

    // --- every ATTACK preset: in range, sounding, finite, and done in time ---
    int attack = 0, quiet = 0, endless = 0;
    for (int i = 0; i < DrumPresets::count(); ++i) {
        const DrumPreset& p = DrumPresets::at(i);
        if (static_cast<int>(p.values[DrumSynth::model] + 0.5f) != DrumSynth::modelAttack) continue;
        ++attack;
        for (int q = DrumSynth::raO1Shape; q <= DrumSynth::raTranspose; ++q) {
            const DrumSynth::ParamInfo& info = DrumSynth::info(q);
            const float value = p.values[static_cast<std::size_t>(q)];
            if (value < info.min || value > info.max) {
                std::printf("FAIL preset %s: %s = %g out of %g..%g\n", p.name.c_str(), info.id, double(value), double(info.min), double(info.max));
                ++failures;
            }
        }
        RackDrum d;
        d.setSampleRate(rate);
        RackDrum::Hit hit;
        hit.gate = rate / 8;
        d.hit(settingsOf(p), hit);
        std::vector<float> left(256), right(256);
        float loud = 0.0f;
        bool finite = true;
        unsigned frames = 0;
        for (; frames < rate * 20 && d.sounding(); frames += 256) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            d.process(left.data(), right.data(), 256);
            for (unsigned k = 0; k < 256; ++k) {
                finite = finite && std::isfinite(left[k]) && std::isfinite(right[k]);
                loud = std::max(loud, std::max(std::fabs(left[k]), std::fabs(right[k])));
            }
        }
        if (!finite) { std::printf("FAIL preset %s: not finite\n", p.name.c_str()); ++failures; }
        // the resonant and boosted ones go past 1, as on the device
        if (loud > 5.0f) { std::printf("FAIL preset %s: peak %g\n", p.name.c_str(), double(loud)); ++failures; }
        if (loud < 0.003f) { ++quiet; std::printf("note: preset %s peaks at %g\n", p.name.c_str(), double(loud)); }
        if (d.sounding()) ++endless;
    }
    std::printf("%d ATTACK presets, %d nearly silent, %d still sounding after 20 s\n", attack, quiet, endless);
    CHECK(attack > 1000);
    CHECK(quiet < attack / 50);
    CHECK(endless < attack / 50);

    if (failures == 0) std::printf("test_rack: all passed\n");
    return failures == 0 ? 0 : 1;
}
