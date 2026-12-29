// The Wasp: its filter against the manual's data (12 dB an octave LO and HI, 6 dB BAND, Q from
// flat to the verge of oscillation, the overload limiter, the inverters' uneven clipping), and the
// voice (footage, osc 2's PITCH, GLIDE, the REPEATs, the control envelope's DELAY, power).
#include "ACID/WASP/Wasp.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

constexpr unsigned rate = 48000, block = 256;
constexpr float pi = 3.14159265f;

static std::vector<float> run(Wasp& w, float seconds)
{
    std::vector<float> out, l(block), r(block);
    const int blocks = static_cast<int>(seconds * rate / block);
    for (int b = 0; b < blocks; ++b) {
        w.render(l.data(), r.data(), block);
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

static std::vector<float> tail(const std::vector<float>& x, float seconds)
{
    const std::size_t n = std::min(x.size(), static_cast<std::size_t>(seconds * rate));
    return std::vector<float>(x.end() - static_cast<long>(n), x.end());
}

static float hzOf(const std::vector<float>& x)
{
    int crossings = 0;
    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) ++crossings;
    return static_cast<float>(crossings) / (static_cast<float>(x.size()) / rate);
}

static float rms(const std::vector<float>& x)
{
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return x.empty() ? 0.0f : static_cast<float>(std::sqrt(s / static_cast<double>(x.size())));
}

/// @brief The filter's gain at @p hz for a sine of @p amp, its cutoff at @p fc, at 192 kHz.
static float gainAt(int mode, float fc, float k, float hz, float amp = 0.02f)
{
    const float fs = 192000.0f, g = std::tan(pi * fc / fs);
    Wasp::Filter f;
    double in = 0, out = 0;
    const int n = static_cast<int>(fs * 0.5f);
    for (int i = 0; i < n; ++i) {
        const float x = amp * std::sin(2.0f * pi * hz * static_cast<float>(i) / fs);
        const float y = f.process(x, g, k, mode);
        if (i > n / 2) { in += static_cast<double>(x) * x; out += static_cast<double>(y) * y; }
    }
    return static_cast<float>(std::sqrt(out / in));
}

static float db(float g) { return 20.0f * std::log10(g); }

/// @brief A sine's amplitude at @p hz in @p x (one DFT bin).
static float bin(const std::vector<float>& x, float hz, float fs)
{
    double re = 0, im = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double a = 2.0 * 3.141592653589793 * hz * static_cast<double>(i) / fs;
        re += x[i] * std::cos(a);
        im += x[i] * std::sin(a);
    }
    return static_cast<float>(2.0 * std::sqrt(re * re + im * im) / static_cast<double>(x.size()));
}

/// @brief A Wasp with the filter wide open and no envelope on it: what the oscillators play.
static void open(Wasp& w)
{
    w.prepare(rate);
    w.on = true;
    w.set(Wasp::filterFreq, 1.0f);
    w.set(Wasp::filterEnv, 0.5f);
    w.set(Wasp::filterQ, 0.0f);
    w.set(Wasp::vcaSustain, 1.0f);
}

int main()
{
    // --- the filter -------------------------------------------------------------------------------------
    {
        const float flat = 1.41421356f;
        const float lo1 = gainAt(0, 1000, flat, 4000), lo2 = gainAt(0, 1000, flat, 8000);
        std::printf("  LO: %.1f dB at 4 kHz, %.1f dB at 8 kHz\n", db(lo1), db(lo2));
        ck("LO: 12 dB an octave above the cutoff", std::fabs(db(lo1) - db(lo2) - 12.0f) < 1.5f);
        ck("LO: maximally flat at the bottom of Q (no peak, -3 dB at fc)",
           gainAt(0, 1000, flat, 700) < 1.02f && std::fabs(db(gainAt(0, 1000, flat, 1000)) + 3.0f) < 1.0f);
        const float hi1 = gainAt(2, 4000, flat, 1000), hi2 = gainAt(2, 4000, flat, 500);
        ck("HI: 12 dB an octave below the cutoff", std::fabs(db(hi1) - db(hi2) - 12.0f) < 1.5f);
        const float bp1 = gainAt(1, 1000, 1.0f, 4000), bp2 = gainAt(1, 1000, 1.0f, 8000);
        std::printf("  BAND: %.1f dB at 4 kHz, %.1f dB at 8 kHz\n", db(bp1), db(bp2));
        ck("BAND: 6 dB an octave either side", std::fabs(db(bp1) - db(bp2) - 6.0f) < 1.0f);
        const float peak = gainAt(0, 1000, 0.0f, 1000, 0.002f);
        std::printf("  LO at full Q: %.1f x at the cutoff\n", peak);
        ck("full Q: a peak near 12 (the inverters' leak caps it)", peak > 9.0f && peak < 14.0f);
        // the verge of oscillation, not past it: rung and left alone, it dies away
        Wasp::Filter f;
        const float g = std::tan(pi * 1000.0f / 192000.0f);
        f.process(1.0f, g, 0.0f, 0);
        float late = 0.0f;
        for (int i = 0; i < 192000; ++i) {
            const float y = f.process(0.0f, g, 0.0f, 0);
            if (i > 180000) late = std::max(late, std::fabs(y));
        }
        ck("full Q: rung once, it does not go on oscillating", late < 1e-4f);
        // the overload limiter: driven hard at its peak, it is held down
        const float hard = gainAt(0, 1000, 0.0f, 1000, 1.0f);
        std::printf("  LO at full Q, driven at 1.0: %.2f x\n", hard);
        ck("driven hard at full Q, the loop's saturation holds it (the limiter)", hard < 3.0f);
        // the inverters clip unevenly: a loud sine through LO comes out with its second harmonic
        Wasp::Filter u;
        std::vector<float> y;
        const float gu = std::tan(pi * 4000.0f / 192000.0f);
        for (int i = 0; i < 192000; ++i) {
            const float v = u.process(1.6f * std::sin(2.0f * pi * 200.0f * static_cast<float>(i) / 192000.0f), gu, 1.0f, 0);
            if (i >= 96000) y.push_back(v);
        }
        const float h1 = bin(y, 200, 192000), h2 = bin(y, 400, 192000);
        std::printf("  a loud 200 Hz through LO: 2nd harmonic %.1f dB under the 1st\n", db(h1) - db(h2));
        ck("driven, the inverters add even harmonics (they clip unevenly)", h2 > 0.01f * h1);
    }

    // --- the oscillators ----------------------------------------------------------------------------------
    {
        Wasp w;
        open(w);
        w.noteOn(45, 100);   // A2
        const float a = hzOf(tail(run(w, 0.6f), 0.4f));
        std::printf("  A2 at 8': %.1f Hz\n", a);
        ck("A2 at 8' plays 110 Hz", std::fabs(a - 110.0f) < 2.0f);
        w.set(Wasp::osc1Ft, 3.0f);
        ck("FT 4': an octave up", std::fabs(hzOf(tail(run(w, 0.4f), 0.3f)) - 220.0f) < 3.0f);
        w.set(Wasp::osc1Ft, 2.0f);
        w.set(Wasp::osc1Wave, 0.0f);
        w.set(Wasp::osc2Wave, 2.0f);
        ck("osc 2 at its unison mark plays with osc 1", std::fabs(hzOf(tail(run(w, 0.4f), 0.3f)) - 110.0f) < 2.0f);
        w.set(Wasp::osc2Pitch, 1.0f);
        const float up = hzOf(tail(run(w, 0.4f), 0.3f));
        ck("osc 2's PITCH at the top: about 4 semitones up", std::fabs(up - 110.0f * std::exp2(4.0f / 12.0f)) < 3.0f);
        w.set(Wasp::osc2Pitch, 0.0f);
        const float down = hzOf(tail(run(w, 0.4f), 0.3f));
        ck("osc 2's PITCH at the bottom: nearly an octave down", down > 55.0f && down < 62.0f);
    }
    {   // GLIDE: slow from A2 to A4, still on its way after 0.2 s, there after 4
        Wasp w;
        open(w);
        w.set(Wasp::glide, 1.0f);
        w.noteOn(45, 100);
        run(w, 0.5f);
        w.noteOn(69, 100);
        const float mid = hzOf(tail(run(w, 0.25f), 0.05f));
        const float end = hzOf(tail(run(w, 4.0f), 0.2f));
        std::printf("  GLIDE A2 -> A4: %.0f Hz after 0.25 s, %.0f Hz after 4.25 s\n", mid, end);
        ck("GLIDE: on its way after a quarter second", mid > 130.0f && mid < 400.0f);
        ck("GLIDE: there within 3 s or so", std::fabs(end - 440.0f) < 8.0f);
    }

    // --- the envelopes ------------------------------------------------------------------------------------
    {   // the VCA's REPEAT: held, the level goes up and down again and again
        Wasp w;
        open(w);
        w.set(Wasp::vcaSustain, 0.0f);   // the click
        w.set(Wasp::vcaDecay, 0.45f);
        w.noteOn(45, 100);
        const std::vector<float> x = run(w, 2.0f);
        int rises = 0;
        bool low = false;
        for (std::size_t i = 0; i + 480 <= x.size(); i += 480) {
            const float r = rms(std::vector<float>(x.begin() + static_cast<long>(i), x.begin() + static_cast<long>(i + 480)));
            if (r < 0.02f) low = true;
            else if (low && r > 0.1f) { ++rises; low = false; }
        }
        std::printf("  VCA REPEAT, 2 s held: %d new attacks\n", rises);
        ck("VCA REPEAT: attack / decay cycles while the key is held", rises >= 3);
        w.noteOff(45);
        ck("VCA REPEAT: let go, it falls silent", rms(tail(run(w, 1.5f), 0.2f)) < 0.001f);
    }
    {   // the control envelope's DELAY: the filter opens half a second after the key, not at once
        Wasp w;
        w.prepare(rate);
        w.on = true;
        w.set(Wasp::filterFreq, 0.15f);
        w.set(Wasp::filterQ, 0.0f);
        w.set(Wasp::filterEnv, 1.0f);
        w.set(Wasp::envAttack, 0.0f);
        w.set(Wasp::envDecay, 1.0f);
        w.set(Wasp::envDelay, 0.02f + 0.98f * 0.5f);   // 0.5 s
        w.set(Wasp::vcaSustain, 1.0f);
        w.noteOn(45, 100);
        const std::vector<float> x = run(w, 1.0f);
        const auto bright = [&](float from, float to) {
            std::vector<float> d;
            for (std::size_t i = static_cast<std::size_t>(from * rate) + 1; i < static_cast<std::size_t>(to * rate); ++i) d.push_back(x[i] - x[i - 1]);
            return rms(d);
        };
        const float before = bright(0.2f, 0.45f), after = bright(0.6f, 0.85f);
        std::printf("  DELAY 0.5 s: brightness %.4f before, %.4f after\n", before, after);
        ck("the control envelope waits for its DELAY", after > 3.0f * before);
    }
    {   // power: off and silent, it costs nothing
        Wasp w;
        w.prepare(rate);
        std::vector<float> l(block), r(block);
        ck("off: render says there is nothing", !w.render(l.data(), r.data(), block));
        w.on = true;
        w.noteOn(60, 100);
        run(w, 0.3f);
        w.allNotesOff();
        ck("all notes off: it falls silent", rms(tail(run(w, 2.0f), 0.2f)) < 0.001f);
    }
    {   // the cost of a second of it
        Wasp w;
        open(w);
        w.set(Wasp::osc2Wave, 1.0f);
        w.set(Wasp::filterFreq, 0.5f);
        w.set(Wasp::filterQ, 0.8f);
        w.noteOn(45, 100);
        const auto t0 = std::chrono::steady_clock::now();
        run(w, 4.0f);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  4 s of the Wasp: %.1f %% of one core\n", took / 4.0 * 100.0);
    }

    std::printf("%s\n", fails ? "FAILED" : "all ok");
    // --- the step sequencer: it plays the voice, a key transposes it, a page on the filter ----------
    {
        Wasp w;
        open(w);
        w.set(Wasp::sqSync, 0.0f);   // FREE
        w.set(Wasp::sqRange, 0.0f);  // 1 OCT
        w.set(Wasp::sqQuant, 1.0f);  // SEMI
        w.set(Wasp::sqWidth, 1.0f);  // tied: one long gate
        for (int st = 0; st < StepSeq::steps; ++st) w.set(Wasp::sqKnob(0, st), 0.0f);
        ck("sequencer stopped, no keys: silent", rms(tail(run(w, 0.3f), 0.2f)) < 1e-4f);
        w.set(Wasp::sqRun, 1.0f);
        const std::vector<float> c3 = tail(run(w, 0.6f), 0.4f);
        std::printf("  sequencer, knobs at 0: %.1f Hz\n", hzOf(c3));
        ck("RUN: it plays the voice, C at 0 on its knobs (8': 130.8 Hz)", rms(c3) > 0.01f && std::fabs(hzOf(c3) - 130.8f) < 4.0f);
        ck("and steps on", w.sqStepShown() >= 0);
        for (int st = 0; st < StepSeq::steps; ++st) w.set(Wasp::sqKnob(0, st), 0.5f);
        const float fs = hzOf(tail(run(w, 0.6f), 0.4f));
        ck("knobs half way on 1 OCT: six semitones up (185 Hz)", std::fabs(fs - 185.0f) < 5.0f);
        w.noteOn(50, 100);
        const float up = hzOf(tail(run(w, 0.6f), 0.4f));
        ck("a key transposes it: two semitones more (207.7 Hz)", std::fabs(up - 207.7f) < 6.0f);
        w.noteOff(50);
        w.set(Wasp::sqRun, 0.0f);
        ck("stopped again: the keys play, none held: silent", rms(tail(run(w, 1.5f), 0.2f)) < 1e-3f);
    }
    {
        const auto level = [](bool routed) {
            Wasp w;
            open(w);
            w.set(Wasp::filterFreq, 0.02f);
            w.set(Wasp::sqDest + 0, 0.0f);   // page A off: the keys play
            int freqAt = 0;
            for (int d = 0; d < Wasp::sqDestCount(); ++d)
                if (Wasp::sqDestControl(d) == Wasp::filterFreq) freqAt = d;
            w.set(Wasp::sqDest + 1, routed ? static_cast<float>(freqAt) : 0.0f);
            for (int st = 0; st < StepSeq::steps; ++st) w.set(Wasp::sqKnob(1, st), 1.0f);
            w.set(Wasp::sqAmount + 1, 1.0f);
            w.set(Wasp::sqSync, 0.0f);
            w.set(Wasp::sqRun, 1.0f);
            w.noteOn(60, 100);
            return rms(tail(run(w, 0.5f), 0.3f));
        };
        ck("a page on FILTER FREQ opens the filter", level(true) > level(false) * 3.0f);
        ck("the destinations: OFF, PITCH, the 19 knobs, PITCH OSC 2", Wasp::sqDestCount() == 22 && Wasp::sqDestControl(21) == -3);
        ck("the sequencer's keys are the Pro-One's", std::string(Wasp::spec(Wasp::sqRun).key) == "sqrun" &&
           std::string(Wasp::spec(Wasp::sqKnob(2, 15)).key) == "sqc16");
    }

    return fails ? 1 : 0;
}
