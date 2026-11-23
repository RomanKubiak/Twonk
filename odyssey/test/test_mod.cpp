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

/// @brief A voice set for watching its LFO and sample & hold, a note held.
static void watchVoice(Voice& v)
{
    v.init(static_cast<float>(sampleRate), 0);
    Patch& p = v.patch();
    p.mixVco1 = 0.0f; p.mixVco2 = 0.0f; p.sub.level = 0.0f; p.noiseLevel = 0.0f; p.ringLevel = 0.0f;
    p.vcaAdsr = false;
    p.sh.lag = 0.0f;
    v.noteOn(60, 100);
}

/// @brief The distinct values the sample & hold takes over @p blocks control blocks.
static int distinctHeld(Voice& v, int blocks, float* spread = nullptr)
{
    float buf[controlBlock];
    float last = v.shOut(), lo = 1e9f, hi = -1e9f;   // changes from what it held before
    int changes = 0;
    for (int b = 0; b < blocks; b++) {
        v.renderBlock(buf, controlBlock, 0.0f, false);
        const float h = v.shOut();
        if (std::fabs(h - last) > 1e-6f) changes++;
        last = h;
        lo = std::fmin(lo, h), hi = std::fmax(hi, h);
    }
    if (spread) *spread = hi - lo;
    return changes;
}

int main()
{
    // --- the S&H mixer: VCO1 and the noise generator, as on the Odyssey's panel ---
    {
        Voice v;
        watchVoice(v);
        Patch& p = v.patch();
        p.sh.modLevel = 0.0f; p.sh.noiseLevel = 1.0f; p.sh.clock = ShClock::lfo; p.lfo.rateHz = 20.0f;
        float spread = 0.0f;
        const int steps = distinctHeld(v, 48000 / controlBlock, &spread);   // a second: 20 samples
        std::printf("S&H on noise: %d steps in a second, spread %.2f\n", steps, spread);
        ck("the S&H samples the noise generator: a new value every LFO cycle", steps >= 15 && steps <= 25);
        ck("...and the values wander over most of the range", spread > 0.8f);
        p.sh.noiseLevel = 0.0f; p.sh.vco1Level = 1.0f;
        p.vco1.tune = 0.37f;   // VCO1 not a multiple of the LFO, so it is caught at other places
        spread = 0.0f;
        distinctHeld(v, 48000 / controlBlock, &spread);
        ck("the S&H samples VCO1's saw", spread > 0.5f);
        p.sh.vco1Square = true;
        spread = 0.0f;
        distinctHeld(v, 48000 / controlBlock, &spread);
        ck("...or its square: only two values, a full swing apart", std::fabs(spread - 2.0f) < 0.01f);
    }
    // --- the KBD clock: a sample on each key, none between ---
    {
        Voice v;
        watchVoice(v);
        Patch& p = v.patch();
        p.sh.modLevel = 0.0f; p.sh.noiseLevel = 1.0f; p.sh.clock = ShClock::kbd; p.lfo.rateHz = 20.0f;
        distinctHeld(v, 4);   // the held note's own press
        const int idle = distinctHeld(v, 48000 / controlBlock);
        ck("KBD clock: no key, no new sample (the LFO no longer clocks it)", idle == 0);
        int keyed = 0;
        for (int k = 0; k < 5; k++) {
            v.noteOn(static_cast<std::uint8_t>(62 + k), 100);
            keyed += distinctHeld(v, 2);
        }
        ck("KBD clock: a new sample on every key pressed", keyed == 5);
    }
    // --- the old patch: the mod source alone, as before the mixer ---
    {
        Voice v;
        watchVoice(v);
        Patch& p = v.patch();
        p.sh.source = ModSrc::wheel; p.sh.clock = ShClock::lfo; p.lfo.rateHz = 20.0f;
        v.setWheel(0.6f);
        distinctHeld(v, 48000 / controlBlock / 10);
        ck("defaults (MOD up, VCO1 and NOISE down): it latches its source as it did", std::fabs(v.shOut() - 0.6f) < 1e-4f);
    }
    // --- a MIDI-synced LFO: one cycle per division, from the clock's position ---
    {
        Voice v;
        watchVoice(v);
        Patch& p = v.patch();
        p.lfo.sync = LfoSync::midi; p.lfo.wave = LfoWave::sine;
        float buf[controlBlock];
        const auto at = [&](int division, float pulses) {
            p.lfo.div = static_cast<std::uint8_t>(division);
            v.renderBlock(buf, controlBlock, pulses, false);
            return v.lfoOut();
        };
        // 1/4 is 24 pulses: a quarter of its cycle at 6; 3/4 is 72: a quarter at 18; 1/3 is 32: at 8
        ck("1/4: a quarter of the cycle six pulses in", std::fabs(at(8, 6.0f) - 1.0f) < 1e-3f);
        ck("3/4: a cycle over three beats (a quarter of it at 18 pulses)", std::fabs(at(3, 18.0f) - 1.0f) < 1e-3f);
        ck("1/3 (a half-note triplet): a quarter of it at 8 pulses", std::fabs(at(7, 8.0f) - 1.0f) < 1e-3f);
        ck("4/1: four bars a cycle, slower than a beat as the old one could not be", std::fabs(at(0, 96.0f) - 1.0f) < 1e-3f);
    }
    // --- the LFO's S&H wave is the held value, not silence ---
    {
        Voice v;
        watchVoice(v);
        Patch& p = v.patch();
        p.lfo.wave = LfoWave::sampleHold; p.lfo.rateHz = 20.0f;
        p.sh.modLevel = 0.0f; p.sh.noiseLevel = 1.0f; p.sh.clock = ShClock::lfo;
        float buf[controlBlock];
        float lo = 1e9f, hi = -1e9f;
        for (int b = 0; b < 48000 / controlBlock; b++) {
            v.renderBlock(buf, controlBlock, 0.0f, false);
            lo = std::fmin(lo, v.lfoOut()), hi = std::fmax(hi, v.lfoOut());
        }
        ck("the LFO's S&H wave steps through sampled values (it gave 0)", hi - lo > 0.5f);
    }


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
