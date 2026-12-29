#include "BucketBrigade.hpp"

#include <algorithm>
#include <cmath>

/// @file BucketBrigade.cpp
/// @brief The bucket brigade; see BucketBrigade.hpp.
namespace bbd {

namespace {
constexpr float pi = 3.14159265358979f;
}

float timeSeconds(float value) { return 0.0005f * std::pow(2000.0f, std::clamp(value, 0.0f, 1.0f)); }
float rateHz(float value) { return 0.02f * std::pow(1000.0f, value); }
float toneHz(float value) { return 1500.0f * std::pow(10.0f, value); }
float feedbackAmount(float value) { return (value - 0.5f) * 1.9f; }

void Unit::Lp2::set(float hz, float q, float sampleRate)
{
    const float w = 2.0f * pi * std::clamp(hz, 10.0f, sampleRate * 0.49f) / sampleRate;
    const float cw = std::cos(w), alpha = std::sin(w) / (2.0f * q);
    const float a0 = 1.0f + alpha;
    b0 = (1.0f - cw) * 0.5f / a0;
    b1 = (1.0f - cw) / a0;
    b2 = b0;
    a1 = -2.0f * cw / a0;
    a2 = (1.0f - alpha) / a0;
}

void Unit::prepare(float sampleRate)
{
    fs = sampleRate;
    for (Chain& c : chains)
        c.buckets.assign(maxStages, 0.0f);
    reset();
}

void Unit::reset()
{
    for (int k = 0; k < 2; ++k) {
        Chain& c = chains[k];
        std::fill(c.buckets.begin(), c.buckets.end(), 0.0f);
        std::vector<float> keep = std::move(c.buckets);
        c = Chain{};
        c.buckets = std::move(keep);   // not copied: this runs on the audio thread
        c.seed = 0x9E3779B9u + static_cast<std::uint32_t>(k) * 7919u;
    }
    lfo = 0.0;
}

void Unit::process(float* left, float* right, unsigned int frames, const float* v, const float* timeNow)
{
    if (chains[1].buckets.empty())
        return;
    const int n = std::min(stagesOf(static_cast<int>(std::lround(v[pStages]))), maxStages);
    if (n != held) {   // another chip: empty, as a fresh one is
        held = n;
        for (Chain& c : chains) std::fill(c.buckets.begin(), c.buckets.end(), 0.0f), c.pos = 0;
    }
    // the clock may not run faster than four ticks a sample: the shortest time these stages allow
    const float minDelay = static_cast<float>(n) / (4.0f * fs);
    const float depth = v[pDepth];
    const float feedback = feedbackAmount(v[pFeedback]);
    const float mix = v[pMix];
    const float spread = v[pSpread] * 0.5f;   // the right chain's LFO behind the left's, up to half a cycle
    const float tone = toneHz(v[pTone]);
    const float age = v[pAge];
    const float driveGain = 0.5f + 3.5f * v[pDrive] * v[pDrive];
    const float lfoStep = rateHz(v[pRate]) / fs;
    // what the years do: charges leak for as long as they are held, noise and the clock grow
    const float leakTime = 2.5f / (1.0f + 8.0f * age);    // seconds for a held charge to fall to 1/e
    const float noise = 0.00025f + 0.0025f * age * age;
    const float bleed = 0.0004f + 0.004f * age;
    const float alias = 1.0f + 0.7f * age;                // the filters let this much above half the clock through
    constexpr float q1 = 0.5411961f, q2 = 1.3065630f;     // a 4-pole Butterworth as two 2-pole sections
    const float compRef = 0.25f;
    const float att = 1.0f - std::exp(-1.0f / (0.004f * fs)), rel = 1.0f - std::exp(-1.0f / (0.06f * fs));
    const float dcCoef = 1.0f - 2.0f * pi * 8.0f / fs;
    float* io[2] = {left, right};
    for (unsigned int i = 0; i < frames; ++i) {
        lfo += lfoStep;
        if (lfo >= 1.0) lfo -= 1.0;
        const float tNorm = std::clamp(timeNow ? timeNow[i] : v[pTime], 0.0f, 1.0f);
        const float base = timeSeconds(tNorm);
        for (int k = 0; k < 2; ++k) {
            Chain& c = chains[k];
            // the time now: its LFO (a triangle, as the pedals' are) swings it either way
            double ph = lfo + (k == 1 ? static_cast<double>(spread) : 0.0);
            ph -= std::floor(ph);
            const float tri = static_cast<float>(ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
            const float delay = std::max(minDelay, base * (1.0f + 0.9f * depth * tri));
            const float bucketRate = static_cast<float>(n) / delay;   // transfers a second: the clock
            // the filters, held under half the clock (and the circuit's TONE): set when they move
            const float cut = std::min({tone, 0.5f * bucketRate * alias, 0.45f * fs});
            if (std::fabs(cut - c.cut) > 0.01f * c.cut || c.cut < 0.0f) {
                c.aa[0].set(cut, q1, fs), c.aa[1].set(cut, q2, fs);
                c.rec[0].set(cut, q1, fs), c.rec[1].set(cut, q2, fs);
                c.cut = cut;
            }
            // in: FEEDBACK, the compander's squeeze, the chip's soft clip, the anti-alias filter
            const float dry = io[k][i];
            float x = dry + feedback * c.last;
            c.compEnv += (std::fabs(x) > c.compEnv ? att : rel) * (std::fabs(x) - c.compEnv);
            x *= std::min(8.0f, std::sqrt(compRef / std::max(c.compEnv, 1e-4f)));
            x = driveGain * x;
            x = x / (1.0f + std::fabs(x)) * (1.0f + 0.15f * x * (x > 0.0f ? 1.0f : 0.0f));   // softer one way: the chip is asymmetric
            x /= driveGain;
            const float filtered = c.aa[1].run(c.aa[0].run(x));
            // the clock: each tick samples the input where it falls between samples, takes the
            // oldest charge off the end of the chain and puts the new one on
            const double ticks = static_cast<double>(bucketRate) / static_cast<double>(fs);
            c.clock += ticks;
            while (c.clock >= 1.0) {
                c.clock -= 1.0;
                const float within = static_cast<float>(1.0 - c.clock / ticks);   // where in this sample it fell
                const float sample = c.before + (filtered - c.before) * std::clamp(within, 0.0f, 1.0f);
                float& b = c.buckets[static_cast<std::size_t>(c.pos)];
                const float out = b;
                c.seed = c.seed * 1664525u + 1013904223u;
                b = sample + noise * (static_cast<float>(static_cast<std::int32_t>(c.seed)) / 2147483648.0f);
                if (++c.pos >= n) c.pos = 0;
                c.bleed = -c.bleed;
                c.held = out * std::exp(-delay / leakTime) + bleed * c.bleed;
            }
            c.before = filtered;
            // out: held between ticks, smoothed by the reconstruction filter, expanded back
            float y = c.rec[1].run(c.rec[0].run(c.held));
            c.expEnv += (std::fabs(y) > c.expEnv ? att : rel) * (std::fabs(y) - c.expEnv);
            y *= std::min(8.0f, c.expEnv / compRef);
            const float hp = y - c.dcIn + dcCoef * c.dcOut;   // what the coupling capacitors leave
            c.dcIn = y;
            c.dcOut = hp;
            c.last = hp;
            io[k][i] = dry + mix * (hp - dry);
        }
    }
}

}  // namespace bbd
