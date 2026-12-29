// The PIF and the Laika: the multivibrator against ngspice's runs of the pifpaf netlist, the PIF's
// controls (and that it has no others), the Laika's sections.
#include "ACID/LAIKA/Laika.hpp"
#include "ACID/PIF/Pif.hpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

constexpr unsigned rate = 48000, block = 128;

template <class S> static std::vector<float> run(S& s, float seconds)
{
    std::vector<float> out, l(block), r(block);
    for (int b = 0; b < static_cast<int>(seconds * rate / block); ++b) {
        if (!s.render(l.data(), r.data(), block)) std::fill(l.begin(), l.end(), 0.0f);
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}
static std::vector<float> tail(const std::vector<float>& x, float seconds)
{
    return std::vector<float>(x.end() - static_cast<long>(seconds * rate), x.end());
}
static float rms(const std::vector<float>& x)
{
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return static_cast<float>(std::sqrt(s / static_cast<double>(x.size())));
}
static bool sane(const std::vector<float>& x)
{
    for (float v : x) if (!std::isfinite(v) || std::fabs(v) > 1.5f) return false;
    return true;
}
/// @brief Its pitch, by the strongest autocorrelation from @p lo to @p hi Hz.
static float pitch(const std::vector<float>& x, float lo, float hi)
{
    const int n = 8192, first = static_cast<int>(rate / hi), last = static_cast<int>(rate / lo);
    std::vector<double> c(static_cast<std::size_t>(last + 2));
    double best = -1e30;
    int at = first;
    for (int d = first - 1; d <= last + 1; ++d) {
        double s = 0;
        for (int i = 0; i < n; ++i) s += static_cast<double>(x[static_cast<std::size_t>(i)]) * x[static_cast<std::size_t>(i + d)];
        c[static_cast<std::size_t>(d)] = s;
    }
    for (int d = first; d <= last; ++d) if (c[static_cast<std::size_t>(d)] > best) { best = c[static_cast<std::size_t>(d)]; at = d; }
    const double l = c[static_cast<std::size_t>(at - 1)], m = c[static_cast<std::size_t>(at)], r = c[static_cast<std::size_t>(at + 1)];
    const double den = l - 2 * m + r;
    return static_cast<float>(rate / (at + (std::fabs(den) > 1e-12 ? 0.5 * (l - r) / den : 0.0)));
}
static float cents(float a, float b) { return 1200.0f * std::log2(a / b); }

int main()
{
    using soviet::Multivibrator;
    {   // ngspice-47 on the pifpaf's VCO netlist (KT315 cards from the data sheet), 6.2 V
        struct Run { float rt, c, hz; };
        const Run spice[] = {{5000, 47e-9f, 3364.96f}, {5000, 188e-9f, 841.8f}, {10000, 47e-9f, 1478.81f}, {10000, 94e-9f, 739.74f},
                             {20000, 47e-9f, 732.04f}, {20000, 188e-9f, 183.11f}, {45000, 47e-9f, 327.57f}, {45000, 188e-9f, 81.92f}};
        float worst = 0, worstRun = 0;
        for (const Run& s : spice) {
            worst = std::max(worst, std::fabs(cents(Multivibrator::hzAt(s.rt, s.c), s.hz)));
            Multivibrator m;
            m.rt = s.rt;
            m.c = s.c;
            int falls = 0, first = 0, last = 0;
            for (int i = 0; i < 192000; ++i) {
                m.step(1.0f / 192000.0f, true);
                if (m.fell && i > 20000) { if (!falls++) first = i; last = i; }
            }
            worstRun = std::max(worstRun, std::fabs(cents(192000.0f * static_cast<float>(falls - 1) / static_cast<float>(last - first), s.hz)));
        }
        std::printf("  against ngspice: the formula within %.1f cents, the running circuit %.1f\n", static_cast<double>(worst), static_cast<double>(worstRun));
        ck("the multivibrator's pitch is ngspice's, within 50 cents", worst < 50 && worstRun < 50);
        // ngspice's collector, 10k and 94n, v(t) after its rise begins: 6.06 V at the top, 0.03 - 0.05 at the bottom
        Multivibrator m;
        m.c = 94e-9f;
        float top = 0, bottom = 9;
        for (int i = 0; i < 40000; ++i) { const float v = m.step(1.0f / 192000.0f, true); if (i > 20000) { top = std::max(top, v); bottom = std::min(bottom, v); } }
        ck("...its collector's swing too (6.06 V to 0.05)", std::fabs(top - 6.06f) < 0.1f && bottom > -0.3f && bottom < 0.1f);
    }

    const auto play = [](Pif& p) { p.prepare(rate); p.on = true; };
    {
        ck("the PIF has its own six controls, and NOISE", Pif::sqKnobs == 7);
        Pif p;
        play(p);
        ck("no key, no sound", rms(run(p, 0.2f)) == 0.0f);
        float worst = 0;
        for (int n : {48, 55, 60, 64, 71}) {
            p.noteOn(n, 100);
            const auto x = tail(run(p, 0.8f), 0.5f);
            const float want = Pif::keyHz(Pif::keyOf(n)) / 2.0f;
            worst = std::max(worst, std::fabs(cents(pitch(x, want * 0.7f, want * 1.4f), want)));
            ck("a key sounds", rms(x) > 0.02f && sane(x));
            p.noteOff(n);
            run(p, 0.1f);
        }
        std::printf("  the 1-2 register, farthest from its note: %.1f cents\n", static_cast<double>(worst));
        ck("its keys in tune, only approximately (within 30 cents)", worst < 30);
        p.noteOn(60, 100);
        p.noteOn(52, 100);
        const float hz = pitch(tail(run(p, 0.5f), 0.4f), 180, 400);
        ck("of two keys the highest plays", std::fabs(cents(hz, Pif::keyHz(12) / 2.0f)) < 40);
        p.allNotesOff();
        ck("let go, it stops at once", rms(tail(run(p, 0.4f), 0.2f)) < 1e-3f);
    }
    {   // the registers, an octave apart
        float hz[3];
        for (int r = 0; r < 3; ++r) {
            Pif p;
            play(p);
            for (int c = 0; c < 3; ++c) p.set(Pif::regLow + c, c == r ? 1.0f : 0.0f);
            p.set(Pif::tone, 1.0f);
            p.noteOn(57, 100);
            hz[r] = pitch(tail(run(p, 0.6f), 0.4f), 50.0f * static_cast<float>(1 << r) * 1.6f, 50.0f * static_cast<float>(1 << r) * 3.0f);
        }
        std::printf("  A through M-1, 1-2, 2-3: %.1f, %.1f, %.1f Hz\n", static_cast<double>(hz[0]), static_cast<double>(hz[1]), static_cast<double>(hz[2]));
        ck("the registers are octaves", std::fabs(cents(hz[1], hz[0]) - 1200) < 15 && std::fabs(cents(hz[2], hz[1]) - 1200) < 15);
        Pif p;
        play(p);
        p.set(Pif::regMid, 0.0f);
        p.noteOn(57, 100);
        ck("no register, no sound", rms(tail(run(p, 0.6f), 0.2f)) < 1e-3f);
    }
    {
        const auto level = [&](int c, float v) { Pif p; play(p); p.set(c, v); p.noteOn(60, 100); return rms(tail(run(p, 0.5f), 0.3f)); };
        ck("VOLUME all the way down is silent", level(Pif::volume, 0) < 1e-3f);
        ck("TONE takes the top off", level(Pif::tone, 0) < 0.9f * level(Pif::tone, 1));
        Pif p;
        play(p);
        p.set(Pif::vibrato, 1.0f);
        p.noteOn(60, 100);
        const auto x = run(p, 1.5f);
        float lo = 1e9f, hi = 0;
        for (int i = 24000; i + 14000 < static_cast<int>(x.size()); i += 1200) {
            // a short window: crossings would jitter, so the pitch over 85 ms is taken two ways
            const std::vector<float> s(x.begin() + i, x.begin() + i + 14000);
            const float h = pitch(s, 200, 350);
            lo = std::min(lo, h);
            hi = std::max(hi, h);
        }
        ck("VIBRATO moves the pitch", hi > lo * 1.0005f);
        p.on = false;
        ck("switched off it stops", rms(tail(run(p, 1.5f), 0.1f)) == 0.0f);
    }

    {   // the set's own noise
        const auto both = [](auto& s, int noise) {
            s.prepare(rate);
            s.on = true;
            s.noteOn(60, 100);
            const float note = rms(tail(run(s, 0.8f), 0.4f));
            s.noteOff(60);
            run(s, 4.0f);
            const float without = rms(run(s, 0.3f));
            s.set(noise, 1.0f);
            const float with = rms(tail(run(s, 0.6f), 0.3f));
            s.on = false;
            const float off = rms(tail(run(s, 4.0f), 0.2f));
            const float under = 20.0f * std::log10(with / note);
            std::printf("  its noise: %.1f dB under a note of %.3f\n", static_cast<double>(-under), static_cast<double>(note));
            return without == 0.0f && off == 0.0f && under < -25.0f && under > -40.0f;
        };
        Pif p;
        Laika s;
        ck("the PIF's NOISE: heard with no key, gone when switched off", both(p, Pif::noise));
        ck("the Laika's", both(s, Laika::noise));
    }

    const auto wake = [](Laika& s) {   // the saw of VCO 1, the filter open
        s.prepare(rate);
        s.on = true;
        s.set(Laika::mix2, 0); s.set(Laika::vcfFreq, 1); s.set(Laika::vcfEnv, 0); s.set(Laika::vcfRes, 0); s.set(Laika::adsrS, 1);
    };
    {
        Laika s;
        wake(s);
        ck("the Laika: no key, no sound", rms(run(s, 0.2f)) == 0.0f);
        s.noteOn(57, 100);
        auto x = tail(run(s, 0.6f), 0.5f);
        std::printf("  its A: %.1f Hz\n", static_cast<double>(pitch(x, 150, 300)));
        ck("VCO 1 in tune (its drift within 15 cents)", std::fabs(cents(pitch(x, 150, 300), 220)) < 15 && sane(x));
        s.set(Laika::v1Coarse, 1.0f);
        ck("COARSE up, two octaves", std::fabs(cents(pitch(tail(run(s, 0.5f), 0.4f), 700, 1100), 880)) < 20);
        s.set(Laika::v1Coarse, 0.5f);
        s.set(Laika::octave, 0.0f);
        ck("TRANSPOSE down, two octaves", std::fabs(cents(pitch(tail(run(s, 0.5f), 0.4f), 40, 80), 55)) < 20);
        s.noteOff(57);
        ck("let go, it dies away", rms(tail(run(s, 4.0f), 0.2f)) < 1e-3f);
    }
    {   // DUO: two keys, an oscillator each
        Laika s;
        wake(s);
        s.set(Laika::duo, 1); s.set(Laika::mix1, 0); s.set(Laika::mix2, 1); s.set(Laika::v2Fine, 0.5f);
        s.noteOn(69, 100);
        s.noteOn(57, 100);
        ck("DUO: VCO 2 plays the high key", std::fabs(cents(pitch(tail(run(s, 0.6f), 0.5f), 300, 600), 440)) < 15);
        s.set(Laika::mix1, 1); s.set(Laika::mix2, 0);
        ck("...VCO 1 the low one", std::fabs(cents(pitch(tail(run(s, 0.6f), 0.5f), 150, 300), 220)) < 15);
    }
    {   // SYNC: VCO 2 takes VCO 1's pitch
        Laika s;
        wake(s);
        s.set(Laika::v2Sync, 1); s.set(Laika::mix1, 0); s.set(Laika::mix2, 1); s.set(Laika::mix2Src, 0); s.set(Laika::v2Coarse, 0.5f + 7.0f / 48.0f);
        s.noteOn(57, 100);
        const auto x = tail(run(s, 0.6f), 0.5f);
        ck("SYNC: VCO 2 a fifth up still plays VCO 1's pitch", std::fabs(cents(pitch(x, 150, 400), 220)) < 20 && sane(x));
    }
    {   // PW, noise, the ring modulator, S/H, the filter
        const auto with = [&](auto set) { Laika s; wake(s); set(s); s.noteOn(57, 100); auto x = tail(run(s, 0.8f), 0.6f); if (!sane(x)) { std::printf("  not sane\n"); ++fails; } return x; };
        const auto square = with([](Laika& s) { s.set(Laika::mix1Src, 1); });
        const auto thin = with([](Laika& s) { s.set(Laika::mix1Src, 1); s.set(Laika::v1Pw, 1); });
        ck("PULSE WIDTH thins the square", rms(thin) < 0.7f * rms(square));
        ck("the noise sounds", rms(with([](Laika& s) { s.set(Laika::mix1, 0); s.set(Laika::mixNoise, 1); })) > 0.02f);
        ck("the ring modulator sounds", rms(with([](Laika& s) { s.set(Laika::mix1, 0); s.set(Laika::mixNoise, 1); s.set(Laika::mixNoiseSrc, 1); s.set(Laika::v2Coarse, 0.6f); })) > 0.05f);
        ck("the filter shut is quiet", rms(with([](Laika& s) { s.set(Laika::vcfFreq, 0); s.set(Laika::vcfKbd, 0); })) < 0.2f * rms(with([](Laika&) {})));
        ck("the HPF thins it", rms(with([](Laika& s) { s.set(Laika::hpfFreq, 1); })) < 0.6f * rms(with([](Laika&) {})));
        const auto held = with([](Laika& s) { s.set(Laika::v1Fm2, 0.6f); s.set(Laika::lfoFreq, 0.9f); });
        float lo = 1e9f, hi = 0;
        for (std::size_t i = 0; i + 10000 < held.size(); i += 2000) {
            int n = 0;
            for (std::size_t j = i + 1; j < i + 2000; ++j) if (held[j - 1] < 0 && held[j] >= 0) ++n;
            lo = std::min(lo, static_cast<float>(n));
            hi = std::max(hi, static_cast<float>(n));
        }
        ck("S/H on the pitch steps it about", hi >= lo + 4);
    }
    {   // the ladder on its own
        const float fs = 192000.0f;
        const auto gain = [&](float hz, float fc, float k) {
            Laika::Ladder f;
            const float g = 1.0f - std::exp(-2.0f * soviet::pi * fc / fs);
            double in = 0, out = 0, mean = 0;
            std::vector<float> ys;
            for (int i = 0; i < 96000; ++i) {
                const float x = 0.1f * std::sin(2.0f * soviet::pi * hz * static_cast<float>(i) / fs), y = f.process(x, g, k);
                if (i >= 48000) { in += static_cast<double>(x) * x; ys.push_back(y); mean += static_cast<double>(y); }
            }
            mean /= static_cast<double>(ys.size());
            for (float y : ys) out += (static_cast<double>(y) - mean) * (static_cast<double>(y) - mean);
            return 10.0 * std::log10(out / in);
        };
        const double slope = gain(4000, 1000, 0) - gain(8000, 1000, 0);
        std::printf("  the ladder: %.1f dB an octave\n", slope);
        ck("the filter: 24 dB an octave", slope > 20 && slope < 26);
        const auto rings = [&](float k) {
            Laika::Ladder f;
            float lo = 9, hi = -9;
            for (int i = 0; i < 192000; ++i) {
                const float y = f.process(i < 20 ? 1.0f : 0.0f, 0.032f, k);
                if (i > 180000) { lo = std::min(lo, y); hi = std::max(hi, y); }
            }
            return hi - lo;
        };
        ck("...RESONANCE at the top oscillates, at three quarters it does not", rings(4.6f) > 0.1f && rings(3.4f) < 1e-3f);
    }
    {   // the sequencer: the PIF's keys; the Laika's two oscillators and a knob
        Pif p;
        play(p);
        p.set(Pif::sqKnob(0, 0), 5.0f / 24.0f);   // F, held: 24 semitones a knob
        p.set(Pif::sqLength, 0);
        p.set(Pif::sqSync, 0);
        p.set(Pif::sqWidth, 1);
        p.set(Pif::sqDest + 1, 0);
        p.set(Pif::sqRun, 1);
        auto x = tail(run(p, 0.8f), 0.6f);
        ck("the PIF's sequencer plays its keys", std::fabs(cents(pitch(x, 120, 250), Pif::keyHz(5) / 2.0f)) < 30);
        p.set(Pif::sqRun, 0);
        ck("...and stops", rms(tail(run(p, 2.5f), 0.2f)) < 1e-3f);

        const auto duo = [&](bool hearTwo, float pageB) {
            Laika s;
            wake(s);
            s.set(Laika::v2Fine, 0.5f);
            s.set(Laika::mix1, hearTwo ? 0.0f : 1.0f);
            s.set(Laika::mix2, hearTwo ? 1.0f : 0.0f);
            s.set(Laika::sqKnob(0, 0), 0.0f);          // A: C
            s.set(Laika::sqKnob(1, 0), 7.0f / 24.0f);  // B: G
            s.set(Laika::sqDest + 1, pageB);
            s.set(Laika::sqDest + 2, 0);
            s.set(Laika::sqLength, 0);
            s.set(Laika::sqSync, 0);
            s.set(Laika::sqWidth, 1);
            s.set(Laika::sqRun, 1);
            const auto y = tail(run(s, 0.8f), 0.6f);
            return pitch(y, 80, 300);
        };
        const float c3 = 130.81f, g3 = 196.0f;
        ck("the Laika's sequencer: page A plays VCO 1", std::fabs(cents(duo(false, 2), c3)) < 15);
        ck("...page B VCO 2, at the same time", std::fabs(cents(duo(true, 2), g3)) < 15);
        ck("...with B off, VCO 2 follows A", std::fabs(cents(duo(true, 0), c3)) < 15);
        ck("its pages start as PITCH 1, PITCH 2, VCF FREQ", std::string(Laika::positionName(Laika::sqDest, static_cast<int>(Laika::spec(Laika::sqDest).def))) == "PITCH 1" &&
               std::string(Laika::positionName(Laika::sqDest + 1, static_cast<int>(Laika::spec(Laika::sqDest + 1).def))) == "PITCH 2" &&
               std::string(Laika::positionName(Laika::sqDest + 2, static_cast<int>(Laika::spec(Laika::sqDest + 2).def))) == "VCF FREQ");
        Laika s;
        wake(s);
        s.set(Laika::vcfFreq, 0.2f);
        s.set(Laika::sqSync, 0);
        s.set(Laika::sqWidth, 1);
        s.set(Laika::sqRun, 1);
        for (int st = 0; st < 16; ++st) s.set(Laika::sqKnob(2, st), 0.0f);
        const float shut = rms(tail(run(s, 1.0f), 0.8f));
        for (int st = 0; st < 16; ++st) s.set(Laika::sqKnob(2, st), 1.0f);
        ck("...page C moves the filter meanwhile", rms(tail(run(s, 1.0f), 0.8f)) > 1.3f * shut);
    }
    {   // every knob to both its ends
        bool ok = true;
        for (int c = 0; c < Laika::sqKnobs; ++c)
            for (float v : {0.0f, 1.0f, 2.0f}) {
                if (v > 1.0f && Laika::spec(c).positions < 3) continue;
                Laika s;
                s.prepare(rate);
                s.on = true;
                s.set(Laika::vcfRes, 1.0f);
                s.set(Laika::mixNoise, 1.0f);
                s.set(c, v);
                s.noteOn(96, 100);
                ok = ok && sane(run(s, 0.15f));
            }
        ck("every control at its ends: no NaN, nothing past full scale", ok);
    }
    {
        const auto cost = [](auto& s) {
            s.prepare(rate);
            s.on = true;
            s.noteOn(60, 100);
            const auto t0 = std::chrono::steady_clock::now();
            run(s, 5.0f);
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 5.0 * 100.0;
        };
        Pif p;
        Laika s;
        const double cp = cost(p), cl = cost(s);
        std::printf("  cost here: PIF %.2f %%, Laika %.2f %% of a core\n", cp, cl);
    }
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
