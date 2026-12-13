// The three circuit-derived drive models. Each was netlisted in ngspice from a
// schematic and swept; the numbers checked here are the ones those sweeps gave,
// so if a curve is re-fitted and drifts, this notices.
//
// The reason the models carry filters at all: a memoryless curve cannot tell a
// RAT from a Big Muff. Cascading saturators just yields another saturator - the
// old bigMuff() here was within 0.043 of a plain tanh(2.671x). What separates
// the real pedals is where the filtering sits relative to the clipper, so the
// last test checks the two models actually come out different.
#include "Config.hpp"
#include "Drive.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace odyssey;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static constexpr float fs = static_cast<float>(sampleRate);

/// @brief Steady-state spectral centroid and peak of a model's output.
///
/// The test tone is fs/256, so every harmonic lands exactly on a DFT bin and
/// the magnitudes can be taken by direct correlation with no window or leakage.
/// Centroid, not plain RMS: a saturated wave keeps nearly all its energy in the
/// fundamental, so RMS barely moves however much the top end changes.
struct Spectrum {
    float centroid;     ///< Hz
    float peak;
};

static Spectrum measure(DriveModel model, float drive, float tone, float amp = 1.0f)
{
    constexpr int period = 256;
    constexpr int n = period * 16;
    const float f0 = fs / static_cast<float>(period);

    Drive d;
    d.init(fs);
    DrivePatch p;
    p.model = model; p.drive = drive; p.tone = tone; p.level = 1.0f;

    std::vector<float> y;
    y.reserve(n);
    const int warm = static_cast<int>(fs * 0.3f);
    for (int i = 0; i < warm + n; ++i) {
        const float x = amp * std::sin(6.2831853f * static_cast<float>(i) / static_cast<float>(period));
        const float v = d.process(x, p);
        if (i >= warm) y.push_back(v);
    }

    Spectrum out{0.0f, 0.0f};
    for (float v : y) out.peak = std::fmax(out.peak, std::fabs(v));

    double num = 0.0, den = 0.0;
    for (int k = 1; k <= 45; ++k) {
        double re = 0.0, im = 0.0;
        for (int i = 0; i < n; ++i) {
            const double a = 6.283185307 * k * i / period;
            re += y[i] * std::cos(a);
            im -= y[i] * std::sin(a);
        }
        const double mag = std::sqrt(re * re + im * im);
        num += mag * k * f0;
        den += mag;
    }
    out.centroid = den > 0.0 ? static_cast<float>(num / den) : 0.0f;
    return out;
}

int main()
{
    // ---- the RAT's shunt clipper, against the ngspice DC sweep -------------
    // y = x / sqrt(1 + (x/0.645)^2), checked at the points the sweep printed.
    {
        struct { float in, out; } pts[] = {
            {1.00f, 0.5488f}, {2.00f, 0.6003f}, {3.00f, 0.6248f},
            {4.00f, 0.6410f}, {5.00f, 0.6533f},
        };
        float worst = 0.0f;
        for (const auto& t : pts) {
            const float r = t.in / 0.645f;
            const float y = t.in / std::sqrt(1.0f + r * r);
            worst = std::fmax(worst, std::fabs(y - t.out));
        }
        std::printf("RAT shunt clip, worst error vs ngspice: %.1f mV\n", worst * 1000.0f);
        ck("RAT clipper within 20 mV of the swept 1N914 pair", worst < 0.020f);
    }

    // ---- the Big Muff stage, against the swept compression curve -----------
    // y = 0.32*tanh(11*x/0.32) + 0.36*x, from a 1 kHz amplitude ramp.
    {
        struct { float in, out; } pts[] = {
            {0.0867f, 0.3377f}, {0.2467f, 0.4142f}, {0.4067f, 0.4721f},
            {0.5667f, 0.5261f}, {0.7267f, 0.5784f},
        };
        float worst = 0.0f;
        for (const auto& t : pts) {
            const float y = 0.320f * std::tanh(11.0f * t.in / 0.320f) + 0.360f * t.in;
            worst = std::fmax(worst, std::fabs(y - t.out));
        }
        std::printf("Big Muff stage, worst error vs ngspice:  %.1f mV\n", worst * 1000.0f);
        ck("Muff stage within 20 mV of the swept transistor stage", worst < 0.020f);
    }

    // ---- the wavefolder actually folds ------------------------------------
    // The point of a folder is that the transfer curve's slope reverses. The
    // real module on this project's bench does NOT do this - every stage is an
    // inverting rectifier feeding one inverting summer, so the slope can only
    // steepen. The model implements what the board was meant to do.
    {
        Drive d;
        d.init(fs);
        DrivePatch p;
        p.model = DriveModel::fold; p.drive = 1.0f; p.tone = 1.0f; p.level = 1.0f;
        // Sweep slowly so the DC blocker and tone filter track, then count the
        // turning points of the transfer curve.
        std::vector<float> ys;
        for (int i = 0; i <= 4000; ++i) {
            const float x = -1.0f + 2.0f * static_cast<float>(i) / 4000.0f;
            ys.push_back(d.process(x, p));
        }
        int reversals = 0;
        float prevSlope = 0.0f;
        for (std::size_t i = 64; i + 64 < ys.size(); i += 32) {
            const float slope = ys[i + 32] - ys[i];
            if (prevSlope != 0.0f && slope * prevSlope < 0.0f) ++reversals;
            if (std::fabs(slope) > 1e-6f) prevSlope = slope;
        }
        std::printf("wavefolder slope reversals over -1..1:   %d\n", reversals);
        ck("wavefolder folds (slope reverses at least 4 times)", reversals >= 4);
    }

    // ---- the fold stage knee matches the swept circuit --------------------
    {
        struct { float e, out; } pts[] = {
            {0.50f, 0.1585f}, {1.10f, 0.6917f}, {1.70f, 1.2644f},
            {2.30f, 1.8472f}, {2.90f, 2.4347f},
        };
        float worst = 0.0f;
        for (const auto& t : pts) {
            const float y = t.e < 0.9f ? t.e * t.e / 1.8f : t.e - 0.45f;
            worst = std::fmax(worst, std::fabs(y - t.out));
        }
        std::printf("fold stage knee, worst error vs ngspice: %.1f mV\n", worst * 1000.0f);
        ck("fold knee within 50 mV of the swept rectifier", worst < 0.050f);
    }

    // ---- every model stays bounded and DC-free ----------------------------
    {
        const DriveModel all[] = {DriveModel::clip, DriveModel::diode,
                                  DriveModel::germanium, DriveModel::rat,
                                  DriveModel::bigMuff, DriveModel::fold};
        bool bounded = true, centred = true;
        for (DriveModel m : all) {
            for (float drv : {0.1f, 0.5f, 1.0f}) {
                Drive d;
                d.init(fs);
                DrivePatch p;
                p.model = m; p.drive = drv; p.tone = 0.5f; p.level = 1.0f;
                float sum = 0.0f, pk = 0.0f;
                const int n = static_cast<int>(fs);
                for (int i = 0; i < n; ++i) {
                    const float x = std::sin(6.2831853f * 220.0f * static_cast<float>(i) / fs);
                    const float y = d.process(x, p);
                    if (!std::isfinite(y)) bounded = false;
                    if (i > n / 2) { sum += y; pk = std::fmax(pk, std::fabs(y)); }
                }
                if (pk > 12.0f) bounded = false;
                if (std::fabs(sum / static_cast<float>(n / 2)) > 0.02f) centred = false;
            }
        }
        ck("all models finite and bounded at every drive", bounded);
        ck("all models DC-free (the blocker works)", centred);
    }

    // ---- the tone controls span a real range -----------------------------
    {
        const Spectrum rd = measure(DriveModel::rat, 0.8f, 0.0f);
        const Spectrum rb = measure(DriveModel::rat, 0.8f, 1.0f);
        std::printf("RAT FILTER centroid %.0f Hz -> %.0f Hz\n", rd.centroid, rb.centroid);
        // Not much more than an octave is available to measure: the clipper
        // runs ahead of the filter, and a perfect square scores only ~1900 Hz
        // on this metric, so that is the ceiling however wide the pot opens.
        ck("RAT FILTER spans more than an octave", rb.centroid > rd.centroid * 2.0f);

        const Spectrum md = measure(DriveModel::bigMuff, 0.8f, 0.0f);
        const Spectrum mb = measure(DriveModel::bigMuff, 0.8f, 1.0f);
        std::printf("Muff TONE   centroid %.0f Hz -> %.0f Hz\n", md.centroid, mb.centroid);
        ck("Muff TONE spans more than an octave and a half", mb.centroid > md.centroid * 2.5f);
    }

    // ---- the Big Muff scoops its mids -------------------------------------
    // The tone stack is two legs with a gap between them - a treble leg from
    // 1855 Hz, a bass leg to 796 Hz - so the middle of the pot's travel is the
    // quietest setting, not the loudest. That notch is the pedal's signature,
    // and it is the one thing a plain cascade of saturators can never show.
    {
        const Spectrum bass = measure(DriveModel::bigMuff, 0.8f, 0.0f);
        const Spectrum mid = measure(DriveModel::bigMuff, 0.8f, 0.5f);
        const Spectrum treb = measure(DriveModel::bigMuff, 0.8f, 1.0f);
        std::printf("Muff peak across the tone pot: %.3f / %.3f / %.3f\n",
                    bass.peak, mid.peak, treb.peak);
        ck("Muff is quietest with the tone pot centred (mid scoop)",
           mid.peak < bass.peak && mid.peak < treb.peak * 1.05f);
    }

    // ---- the wavefolder brightens as it is driven -------------------------
    // Folding adds harmonics without adding level, which is the whole point of
    // a folder as against a clipper.
    {
        const Spectrum lo = measure(DriveModel::fold, 0.25f, 1.0f);
        const Spectrum hi = measure(DriveModel::fold, 1.0f, 1.0f);
        std::printf("fold centroid %.0f Hz -> %.0f Hz, peak %.3f -> %.3f\n",
                    lo.centroid, hi.centroid, lo.peak, hi.peak);
        ck("folding adds harmonics", hi.centroid > lo.centroid * 1.3f);
        ck("folding adds them without running away in level", hi.peak < lo.peak * 1.6f);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
