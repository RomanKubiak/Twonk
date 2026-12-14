// The filter's slope and its low end. The service manual's one plain statement
// about the difference between the two instruments is "Uses 24db/octave filter in
// place of 12db/octave", so that is the thing to measure.
#include "Config.hpp"
#include "Filter.hpp"

#include <cmath>
#include <cstdio>

using namespace odyssey;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-56s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/// @brief Steady-state gain in dB at @p hz, measured rather than derived.
static float gainDb(VcfType type, float cutoff, float reso, float hz)
{
    Filter f;
    f.init(static_cast<float>(sampleRate));
    f.setCoeffs(cutoff, reso, 0.0f, type);

    const float amp = 0.02f;            // small, to stay under the saturation
    const int settle = 8000, measure = 24000;
    double sum = 0.0;
    for (int i = 0; i < settle + measure; i++) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float out = f.process(amp * std::sin(6.283185307f * hz * t));
        if (i >= settle) sum += static_cast<double>(out) * out;
    }
    const double rms = std::sqrt(sum / measure);
    return 20.0f * std::log10(static_cast<float>(rms) / (amp * 0.70710678f));
}

int main()
{
    const float fc = 500.0f;

    // --- slope ---------------------------------------------------------------
    for (auto type : {VcfType::twelve, VcfType::ladder, VcfType::arp4075}) {
        const float a = gainDb(type, fc, 0.0f, fc * 4.0f);
        const float b = gainDb(type, fc, 0.0f, fc * 8.0f);
        const float perOctave = b - a;
        const bool two = type == VcfType::twelve;
        const char* name = two ? "I  (4023, two poles)"
                               : (type == VcfType::ladder ? "II (4035, four poles)"
                                                          : "III (4075, four poles)");
        std::printf("   %-24s %6.1f dB/oct between %.0f and %.0f Hz\n",
                    name, perOctave, fc * 4.0f, fc * 8.0f);
        if (two)
            ck("type I rolls off at about 12 dB/oct", perOctave < -9.0f && perOctave > -15.0f);
        else
            ck("the four-pole types roll off at about 24 dB/oct",
               perOctave < -21.0f && perOctave > -27.0f);
    }

    // --- what resonance does to the low end ----------------------------------
    // A ladder loses its bass as the feedback subtracts the input; the 4075 gives
    // most of it back. That is the difference people describe between the two.
    const float low = fc / 8.0f;
    const float ladderQuiet = gainDb(VcfType::ladder, fc, 0.0f, low);
    const float ladderLoud  = gainDb(VcfType::ladder, fc, 0.9f, low);
    const float arpQuiet    = gainDb(VcfType::arp4075, fc, 0.0f, low);
    const float arpLoud     = gainDb(VcfType::arp4075, fc, 0.9f, low);
    const float ladderLoss  = ladderQuiet - ladderLoud;
    const float arpLoss     = arpQuiet - arpLoud;
    std::printf("   low end lost at full resonance: 4035 %.1f dB, 4075 %.1f dB\n",
                ladderLoss, arpLoss);
    ck("the ladder loses low end as resonance comes up", ladderLoss > 3.0f);
    ck("the 4075 keeps more of it than the ladder does", arpLoss < ladderLoss - 1.0f);

    // --- resonance still peaks, and does not run away ------------------------
    for (auto type : {VcfType::twelve, VcfType::ladder, VcfType::arp4075}) {
        const float flat = gainDb(type, fc, 0.0f, fc);
        const float peak = gainDb(type, fc, 0.95f, fc);
        ck("resonance lifts the corner", peak > flat + 6.0f);
        ck("and does not diverge", std::isfinite(peak) && peak < 40.0f);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
