#include "Filter.hpp"

#include "Fast.hpp"

#include <cmath>

namespace odyssey {

namespace {
constexpr float filterPi = 3.14159265358979323846f;
}

void Filter::init(float fsHz) {
    fs = fsHz;
    lp.fill(0.0f);
    hpPrevIn = hpPrevOut = 0.0f;
}

float Filter::process(float in, float cutoff, float reso, float hpf) {
    if (cutoff < 20.0f) cutoff = 20.0f;
    float nyq = 0.49f * fs;
    if (cutoff > nyq) cutoff = nyq;

    float g = fast::tanPrewarp(cutoff, fs);     // pre-warped coefficient
    float a = g / (1.0f + g);
    float k = 3.95f * reso;                      // resonance feedback

    float x = fast::tanh(in - k * lp[3]);        // input saturation (self-osc limiter)
    lp[0] += 2.0f * a * (x     - lp[0]);
    lp[1] += 2.0f * a * (lp[0] - lp[1]);
    lp[2] += 2.0f * a * (lp[1] - lp[2]);
    lp[3] += 2.0f * a * (lp[2] - lp[3]);
    float out = lp[3];

    if (hpf > 20.0f) {
        float rc = 1.0f / (2.0f * filterPi * hpf);
        float alpha = rc / (rc + 1.0f / fs);
        float hp = alpha * (hpPrevOut + out - hpPrevIn);
        hpPrevIn = out;
        hpPrevOut = hp;
        out = hp;
    }
    return out;
}

}  // namespace odyssey
