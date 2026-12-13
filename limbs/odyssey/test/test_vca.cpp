// The VCA. A CA3080's output is Iabc * tanh(Vd / 2Vt), so the gain multiplies a
// tanh'd signal rather than the tanh seeing the gain. Two things follow that are
// worth holding on to: a quiet note is shaped exactly as a loud one, and the
// shaping only bites once the mixer is carrying more than one source.
#include "Config.hpp"
#include "Fast.hpp"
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

constexpr float otaDrive = 0.318f;
static float ota(float x) { return fast::tanh(x * otaDrive) / otaDrive; }

/// @brief Output RMS of a voice held open, with the mixer set as given.
static float voiceRms(float mix1, float mix2, float sub, float vcaGain)
{
    Voice v;
    v.init(static_cast<float>(sampleRate), 0);
    Patch& p = v.patch();
    p.vco1.wave = OscWave::sine;
    p.vco2.wave = OscWave::sine;
    p.vco1.mix = 1.0f; p.vco2.mix = 1.0f;
    p.vco2.tune = 0.0f;
    p.mixVco1 = mix1; p.mixVco2 = mix2; p.sub.level = sub;
    p.noiseLevel = 0.0f; p.ringLevel = 0.0f;
    p.filter.cutoff = 18000.0f; p.filter.reso = 0.0f; p.filter.kbdTrack = 0.0f;
    p.drive.model = DriveModel::none; p.drive.drive = 0.0f;
    // The VCA's control is the envelope, so the sustain level is the gain knob.
    p.vcaAdsr = true;
    p.adsr.attack = 0.001f; p.adsr.decay = 0.001f; p.adsr.sustain = vcaGain;
    v.noteOn(60, 100);

    float buf[controlBlock];
    const int warm = 12000, keep = 24000;
    double sum = 0.0;
    for (int i = 0; i < warm + keep; i += controlBlock) {
        v.renderBlock(buf, controlBlock, 0.0f, false);
        if (i >= warm)
            for (int k = 0; k < controlBlock; k++) sum += static_cast<double>(buf[k]) * buf[k];
    }
    return static_cast<float>(std::sqrt(sum / keep));
}

int main()
{
    // --- the curve itself ----------------------------------------------------
    ck("a tiny signal passes at unity", std::fabs(ota(0.01f) / 0.01f - 1.0f) < 0.001f);
    const float atOne = ota(1.0f);
    std::printf("   one source at full scale: %.4f, %.2f dB\n",
                atOne, 20.0f * std::log10(atOne));
    ck("one source at full scale is barely touched", atOne > 0.95f && atOne < 1.0f);

    const float atThree = ota(3.0f) / 3.0f;
    std::printf("   three sources at full:    %.4f of linear, %.2f dB\n",
                atThree, 20.0f * std::log10(atThree));
    ck("a loaded mixer is pulled down noticeably", atThree < 0.85f && atThree > 0.5f);
    ck("and it never inverts or folds", ota(8.0f) > ota(3.0f));

    // --- through the voice ---------------------------------------------------
    const float tiny  = voiceRms(0.05f, 0.0f, 0.0f, 1.0f);
    const float small = voiceRms(0.10f, 0.0f, 0.0f, 1.0f);
    ck("at low level the voice is linear",
       std::fabs(small / tiny - 2.0f) < 2.0f * 0.02f);

    // The filter is padded like the VCA, so a nominal signal stays in the straight
    // part. This used to read x4.70, nearly all of it the ladder saturating its own
    // input at unity scale; asserted now so it cannot drift back.
    const float quiet = voiceRms(0.1f, 0.0f, 0.0f, 1.0f);
    const float half  = voiceRms(0.5f, 0.0f, 0.0f, 1.0f);
    std::printf("   0.1 -> 0.5 on one source: x%.3f (linear would be x5)\n", half / quiet);
    ck("one oscillator at a normal level is barely bent", half / quiet > 4.9f);

    const float one  = voiceRms(1.0f, 0.0f, 0.0f, 1.0f);
    const float all  = voiceRms(1.0f, 1.0f, 1.0f, 1.0f);
    const float gainDb = 20.0f * std::log10(all / one);
    // The filter saturates its own input as a transistor ladder does, so the whole
    // chain gives up rather more than the VCA alone would - which is the point.
    std::printf("   one source -> three:      %+.2f dB (arithmetic says +9.5)\n", gainDb);
    ck("loading the mixer gives far less than the arithmetic says", gainDb < 6.0f);
    ck("but it still gets louder, not quieter", gainDb > 1.0f);

    // --- the gain is outside the shaping -------------------------------------
    // Halving the VCA gain must halve the output exactly: the control scales a
    // signal that has already been shaped, so it cannot change the shaping.
    const float full = voiceRms(1.0f, 1.0f, 1.0f, 1.0f);
    const float halfGain = voiceRms(1.0f, 1.0f, 1.0f, 0.5f);
    std::printf("   half the VCA gain:        %.4f of full\n", halfGain / full);
    ck("the control scales the output exactly", std::fabs(halfGain / full - 0.5f) < 0.01f);

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
