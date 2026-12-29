// The bucket brigade on the bench (src/MIXER/BBD/BucketBrigade.hpp): an impulse comes out after stages /
// clock, and a long time on few stages loses the highs the clock falls below.
#include "MIXER/BBD/BucketBrigade.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

constexpr float rate = 48000.0f;
int failures = 0;

void ck(const char* what, bool ok)
{
    std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

/// @brief Wet only, no LFO, no feedback, little age.
std::vector<float> setup(float time, int stagesIndex, float tone)
{
    std::vector<float> v = {0.35f, 2.0f, 0.4f, 0.3f, 0.5f, 0.5f, 1.0f, 0.6f, 0.2f, 0.4f};
    v[bbd::pTime] = time;
    v[bbd::pStages] = static_cast<float>(stagesIndex);
    v[bbd::pDepth] = 0.0f;      // still
    v[bbd::pFeedback] = 0.5f;   // none
    v[bbd::pMix] = 1.0f;        // wet only
    v[bbd::pTone] = tone;
    v[bbd::pAge] = 0.0f;        // new
    return v;
}

float timeOf(float seconds) { return std::log(seconds / 0.0005f) / std::log(2000.0f); }

}  // namespace

int main()
{
    // where an impulse comes out: the delay the clock makes
    {
        bbd::Unit chip;
        chip.prepare(rate);
        const std::vector<float> v = setup(timeOf(0.020f), 2, 1.0f);
        std::vector<float> l(128), r(128);
        int peakAt = -1;
        float peak = 0.0f;
        bool finite = true;
        for (int b = 0; b < 40; ++b) {
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            if (b == 0) l[0] = r[0] = 0.5f;
            chip.process(l.data(), r.data(), 128, v.data(), nullptr);
            for (int i = 0; i < 128; ++i) {
                finite = finite && std::isfinite(l[i]);
                if (std::fabs(l[i]) > peak) peak = std::fabs(l[i]), peakAt = b * 128 + i;
            }
        }
        std::printf("bbd: impulse out at %.2f ms\n", peakAt / rate * 1000.0);
        ck("the BBD delays by stages / clock (20 ms)", std::fabs(peakAt / rate - 0.020f) < 0.0015f && finite);
    }
    // a 6 kHz tone through 1024 stages: bright at 5 ms, gone at 300 ms (the clock below it)
    const auto through = [&](float seconds, int stagesIndex) {
        bbd::Unit chip;
        chip.prepare(rate);
        const std::vector<float> v = setup(timeOf(seconds), stagesIndex, 1.0f);
        std::vector<float> l(128), r(128);
        double in = 0.0, out = 0.0;
        for (int b = 0; b < 600; ++b) {
            for (int i = 0; i < 128; ++i) l[i] = r[i] = 0.2f * std::sin(6.2831853f * 6000.0f * static_cast<float>(b * 128 + i) / rate);
            for (int i = 0; i < 128; ++i) in += l[i] * l[i];
            chip.process(l.data(), r.data(), 128, v.data(), nullptr);
            if (b > 200)
                for (int i = 0; i < 128; ++i) out += l[i] * l[i];
        }
        return 10.0 * std::log10(std::max(out, 1e-12) / (in * 399.0 / 600.0));
    };
    const double shortGain = through(0.005f, 2), longGain = through(0.300f, 2), longMany = through(0.300f, 4);
    std::printf("bbd: 6 kHz through 1024 stages: %.1f dB at 5 ms, %.1f dB at 300 ms; 4096 stages at 300 ms: %.1f dB\n", shortGain,
                longGain, longMany);
    ck("a short time on the BBD keeps the highs", shortGain > -6.0);
    ck("a long time on few stages loses them (the clock falls below them)", longGain < shortGain - 20.0);
    ck("more stages at the same time keep more of them", longMany > longGain + 6.0);
    // TIME sample by sample: a sweep stays finite and bounded
    {
        bbd::Unit chip;
        chip.prepare(rate);
        const std::vector<float> v = setup(0.3f, 0, 0.6f);
        std::vector<float> l(128), r(128), t(128);
        bool fine = true;
        for (int b = 0; b < 200; ++b) {
            for (int i = 0; i < 128; ++i) {
                l[i] = r[i] = 0.3f * std::sin(6.2831853f * 440.0f * static_cast<float>(b * 128 + i) / rate);
                t[i] = 0.5f + 0.5f * std::sin(6.2831853f * 30.0f * static_cast<float>(b * 128 + i) / rate);
            }
            chip.process(l.data(), r.data(), 128, v.data(), t.data());
            for (int i = 0; i < 128; ++i) fine = fine && std::isfinite(l[i]) && std::fabs(l[i]) < 4.0f;
        }
        ck("TIME swept at audio rate stays finite and bounded", fine);
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
