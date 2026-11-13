// Modulation routing: the sample & hold's output lag, and the fact that the VCF
// control mixer does not weigh its inputs equally.
#include "Config.hpp"
#include "Lfo.hpp"
#include "Voice.hpp"

#include <cmath>
#include <cstdio>

using namespace odyssey;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/// @brief How bright a voice is, with its cutoff modulated from @p from.
///
/// Plain RMS will not do: a sawtooth's energy sits in its fundamental, which is
/// below the corner either way, so opening the filter barely moves it. The RMS of
/// the first difference is a 6 dB/oct tilt, which weighs the harmonics the cutoff
/// is actually letting through.
static float brightness(ModSrc from, float depth)
{
    Voice v;
    v.init(static_cast<float>(sampleRate), 0);
    Patch& p = v.patch();
    p.vco1.wave = OscWave::saw; p.vco1.mix = 0.0f;
    p.mixVco1 = 0.8f; p.mixVco2 = 0.0f; p.sub.level = 0.0f;
    p.noiseLevel = 0.0f; p.ringLevel = 0.0f;
    p.filter.cutoff = 300.0f; p.filter.reso = 0.0f; p.filter.kbdTrack = 0.0f;
    p.filter.type = VcfType::ladder;
    p.drive.model = DriveModel::none;
    p.vcaAdsr = false; p.ar.attack = 0.001f;
    // the sample & hold watches the wheel, which is held at 1, so it latches 1
    p.sh.source = ModSrc::wheel; p.sh.clock = ShClock::lfo; p.sh.lag = 0.0f;
    p.lfo.rateHz = 20.0f;
    p.mods[0] = {from, ModDst::cutoff, depth};
    v.setWheel(1.0f);
    v.noteOn(33, 100);                   // low note, so the saw is rich under 300 Hz

    float buf[controlBlock];
    const int warm = 24000, keep = 24000;
    double sum = 0.0;
    float previous = 0.0f;
    for (int i = 0; i < warm + keep; i += controlBlock) {
        v.renderBlock(buf, controlBlock, 0.0f, false);
        for (int k = 0; k < controlBlock; k++) {
            const float d = buf[k] - previous;
            previous = buf[k];
            if (i >= warm) sum += static_cast<double>(d) * d;
        }
    }
    return static_cast<float>(std::sqrt(sum / keep));
}

int main()
{
    // --- OUTPUT LAG ----------------------------------------------------------
    {
        Lfo lfo;
        lfo.init(static_cast<float>(sampleRate));
        // no lag: the step arrives whole
        const float stepped = lfo.sampleHold(1.0f, true, 1.0f);
        ck("with no lag the held value steps straight there", std::fabs(stepped - 1.0f) < 1e-6f);

        Lfo slow;
        slow.init(static_cast<float>(sampleRate));
        const float first = slow.sampleHold(1.0f, true, 0.05f);
        ck("with lag it only sets off towards the step", first > 0.0f && first < 0.2f);
        float v = first;
        for (int i = 0; i < 200; i++) v = slow.sampleHold(1.0f, false, 0.05f);
        ck("and gets there if left alone", v > 0.99f);

        // a lagged hold passes through the values between, which a staircase never does
        Lfo mid;
        mid.init(static_cast<float>(sampleRate));
        mid.sampleHold(1.0f, true, 0.05f);
        for (int i = 0; i < 20; i++) mid.sampleHold(1.0f, false, 0.05f);
        const float partway = mid.sampleHold(-1.0f, true, 0.05f);
        ck("a new step is approached from wherever it was", partway > 0.5f && partway < 1.0f);
    }

    // --- the VCF control mixer's weighting -----------------------------------
    // Keyboard and envelope reach the cutoff through 100K, the sample & hold
    // through 33K, so at the same depth the sample & hold should open the filter
    // about three times as far - in octaves, which is what the ear counts.
    {
        const float plain = brightness(ModSrc::wheel, 0.25f);
        const float viaSh = brightness(ModSrc::sh, 0.25f);
        std::printf("   same depth: wheel %.5f, sample & hold %.5f -> x%.2f brighter\n",
                    plain, viaSh, viaSh / plain);
        ck("the sample & hold has more authority over the cutoff", viaSh > plain * 1.3f);

        // and it is the mixer doing it, not the source: with nothing routed they
        // must land in the same place
        const float noneA = brightness(ModSrc::wheel, 0.0f);
        const float noneB = brightness(ModSrc::sh, 0.0f);
        ck("with no depth the source makes no difference",
           std::fabs(noneA - noneB) < noneA * 0.01f);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
