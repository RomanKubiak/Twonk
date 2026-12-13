// The duophonic key rules. Pitch is checked by measuring the rendered tone, so
// these test what you actually hear, not just the bookkeeping.
#include "Proto.hpp"
#include "Voice.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace odyssey;

std::uint32_t fakeUs = 0;
static int fails = 0;
static void ck(const char* what, bool ok) {
    std::printf("%-56s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static float noteHz(int note) {
    return 440.0f * std::pow(2.0f, (static_cast<float>(note) - 69.0f) / 12.0f);
}

/// Render a while, then find the strongest frequency in a band by correlation.
/// A plain sine per oscillator keeps this unambiguous.
static float dominantHz(Voice& v, float lowHz, float highHz) {
    const int n = 24000;                        // 0.5 s
    std::vector<float> sig(static_cast<std::size_t>(n));
    float buf[controlBlock];
    for (int i = 0; i < n; i += controlBlock) {
        v.renderBlock(buf, controlBlock, 0.0f, false);
        for (int k = 0; k < controlBlock; k++) sig[static_cast<std::size_t>(i + k)] = buf[k];
    }
    float best = 0.0f, bestMag = -1.0f;
    for (float hz = lowHz; hz <= highHz; hz += 0.25f) {
        float re = 0.0f, im = 0.0f;
        for (int i = 0; i < n; i++) {
            const float a = 6.28318531f * hz * static_cast<float>(i) / 48000.0f;
            re += sig[static_cast<std::size_t>(i)] * std::cos(a);
            im += sig[static_cast<std::size_t>(i)] * std::sin(a);
        }
        const float mag = re * re + im * im;
        if (mag > bestMag) { bestMag = mag; best = hz; }
    }
    return best;
}

/// One VCO at a time, so its pitch can be read on its own.
static void soloVco(Voice& v, int which) {
    Patch& p = v.patch();
    p.vco1.wave = OscWave::sine;
    p.vco2.wave = OscWave::sine;
    p.mixVco1 = which == 1 ? 1.0f : 0.0f;
    p.mixVco2 = which == 2 ? 1.0f : 0.0f;
    p.vco1.mix = 1.0f;
    p.vco2.mix = 1.0f;
    p.sub.level = 0.0f;
    p.noiseLevel = 0.0f;
    p.ringLevel = 0.0f;
    p.vco2.tune = 0.0f;                 // no default detune, so pitch is exact
    p.filter.cutoff = 18000.0f;
    p.filter.reso = 0.0f;
    p.filter.kbdTrack = 0.0f;
    p.drive.drive = 0.0f;
    p.vcaAdsr = false;                  // a plain gate: steady level while held
    p.ar.attack = 0.001f;
}

static bool near(float got, float want) { return std::fabs(got - want) < want * 0.01f; }

int main() {
    // --- monophonic: last-note priority, and release falls back -------------
    {
        Voice v; v.init(48000.0f, 0);
        soloVco(v, 1);
        v.patch().duo = false;
        v.noteOn(60, 100);
        v.noteOn(67, 100);
        const float a = dominantHz(v, noteHz(55), noteHz(72));
        ck("mono: the newest key sounds", near(a, noteHz(67)));
        v.noteOff(67);
        const float b = dominantHz(v, noteHz(55), noteHz(72));
        ck("mono: releasing it falls back to the key still held", near(b, noteHz(60)));
        ck("mono: still sounding with one key down", v.heldKeys() == 1 && v.active());
        v.noteOff(60);
        ck("mono: no keys held after the last release", v.heldKeys() == 0);
    }

    // --- duophonic: lowest to VCO1, highest to VCO2 -------------------------
    {
        Voice v1; v1.init(48000.0f, 0);
        soloVco(v1, 1);
        v1.patch().duo = true;
        v1.noteOn(60, 100);
        v1.noteOn(67, 100);
        const float lo = dominantHz(v1, noteHz(55), noteHz(72));
        ck("duo: VCO1 takes the lowest key", near(lo, noteHz(60)));

        Voice v2; v2.init(48000.0f, 0);
        soloVco(v2, 2);
        v2.patch().duo = true;
        v2.noteOn(60, 100);
        v2.noteOn(67, 100);
        const float hi = dominantHz(v2, noteHz(55), noteHz(72));
        ck("duo: VCO2 takes the highest key", near(hi, noteHz(67)));
    }

    // --- press order must not matter; only pitch order does -----------------
    {
        Voice v; v.init(48000.0f, 0);
        soloVco(v, 1);
        v.patch().duo = true;
        v.noteOn(67, 100);          // high first
        v.noteOn(60, 100);
        const float lo = dominantHz(v, noteHz(55), noteHz(72));
        ck("duo: press order does not change the split", near(lo, noteHz(60)));
    }

    // --- one key held drives both VCOs --------------------------------------
    {
        Voice v; v.init(48000.0f, 0);
        soloVco(v, 2);
        v.patch().duo = true;
        v.noteOn(64, 100);
        const float hz = dominantHz(v, noteHz(58), noteHz(70));
        ck("duo: a single key drives VCO2 as well", near(hz, noteHz(64)));
    }

    // --- a third key, then a release, falls back to what is still down ------
    {
        Voice v; v.init(48000.0f, 0);
        soloVco(v, 1);
        v.patch().duo = true;
        v.noteOn(60, 100);
        v.noteOn(64, 100);
        v.noteOn(67, 100);
        const float a = dominantHz(v, noteHz(55), noteHz(72));
        ck("duo: with three keys VCO1 still takes the lowest", near(a, noteHz(60)));
        v.noteOff(60);
        const float b = dominantHz(v, noteHz(55), noteHz(72));
        ck("duo: releasing the lowest promotes the next one up", near(b, noteHz(64)));
        ck("duo: two keys still held", v.heldKeys() == 2);
    }

    // --- holding the same key twice must not leak a slot --------------------
    {
        Voice v; v.init(48000.0f, 0);
        v.patch().duo = true;
        v.noteOn(60, 100);
        v.noteOn(60, 100);
        ck("a repeated key does not take a second slot", v.heldKeys() == 1);
        v.noteOff(60);
        ck("one release is enough to let it go", v.heldKeys() == 0);
    }

    // --- an unknown note-off is ignored ------------------------------------
    {
        Voice v; v.init(48000.0f, 0);
        v.noteOn(60, 100);
        v.noteOff(72);
        ck("a note-off for a key we never had is ignored", v.heldKeys() == 1 && v.active());
    }

    // --- more keys than the voice tracks ------------------------------------
    {
        Voice v; v.init(48000.0f, 0);
        soloVco(v, 1);
        v.patch().duo = true;
        for (int n = 48; n < 48 + 12; n++) v.noteOn(static_cast<std::uint8_t>(n), 100);
        ck("the held set does not overflow", v.heldKeys() <= 8);
        const float lo = dominantHz(v, noteHz(50), noteHz(62));
        std::printf("   (12 keys from 48; VCO1 at %.1f Hz, lowest still tracked is %d)\n",
                    lo, 48 + 12 - 8);
        ck("VCO1 tracks the lowest key still remembered", near(lo, noteHz(48 + 12 - 8)));
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
