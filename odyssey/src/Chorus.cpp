#include "Chorus.hpp"

#include "Fast.hpp"

#include <cmath>

namespace odyssey {

namespace {

constexpr float chorusPi = 3.14159265358979323846f;

float readFrac(const std::array<float, 2048>& buf, int wr, float delay) {
    float d = static_cast<float>(wr) - delay;
    while (d < 0.0f) d += 2048.0f;
    int i = static_cast<int>(d);
    float frac = d - static_cast<float>(i);
    int j = (i + 1) % 2048;
    return buf[i] * (1.0f - frac) + buf[j] * frac;
}

}  // namespace

void Chorus::init(float fsHz) {
    buf.fill(0.0f);
    wr = 0;
    fs = fsHz;
    lfoPhase = {0.0f, 0.33f, 0.66f};
    set(0.5f, 0.5f, 0.3f);
}

void Chorus::set(float rateHzIn, float depthIn, float mixIn) {
    rateHz = rateHzIn;
    depth = depthIn;
    mix = mixIn;
}

void Chorus::process(float in, float& l, float& r) {
    buf[wr] = in;

    float base = 0.012f * fs;               // ~12 ms centre delay
    float swing = 0.006f * fs * depth;
    std::array<float, 3> taps{};
    for (int k = 0; k < 3; k++) {
        lfoPhase[k] += rateHz / fs;
        if (lfoPhase[k] >= 1.0f) lfoPhase[k] -= 1.0f;
        float mod = fast::sinTurns(lfoPhase[k]);
        taps[k] = readFrac(buf, wr, base + swing * mod);
    }
    if (++wr >= length) wr = 0;

    float wetL = taps[0] * 0.6f + taps[2] * 0.4f;
    float wetR = taps[1] * 0.6f + taps[2] * 0.4f;
    l += wetL * mix;
    r += wetR * mix;
}

}  // namespace odyssey
