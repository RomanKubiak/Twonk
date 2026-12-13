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

void Chorus::processBlock(const float* in, float* l, float* r, int frames) {
    const float base = 0.012f * fs;             // ~12 ms centre delay
    const float swing = 0.006f * fs * depth;

    for (int start = 0; start < frames; start += controlBlock) {
        const int n = frames - start < controlBlock ? frames - start : controlBlock;
        const float inv = 1.0f / static_cast<float>(n);

        // tap delays at the start and end of this control block, then walk between
        std::array<float, 3> tap{}, step{};
        for (int k = 0; k < 3; k++) {
            tap[k] = base + swing * fast::sinTurns(lfoPhase[k]);
            lfoPhase[k] = fast::wrap01(lfoPhase[k] + rateHz * static_cast<float>(n) / fs);
            const float next = base + swing * fast::sinTurns(lfoPhase[k]);
            step[k] = (next - tap[k]) * inv;
        }

        for (int i = 0; i < n; i++) {
            const float x = in[start + i];
            buf[wr] = x;
            quiet = (x > 1e-6f || x < -1e-6f) ? 0 : (quiet < length ? quiet + 1 : length);

            const float a = readFrac(buf, wr, tap[0]);
            const float b = readFrac(buf, wr, tap[1]);
            const float c = readFrac(buf, wr, tap[2]);
            tap[0] += step[0];
            tap[1] += step[1];
            tap[2] += step[2];
            if (++wr >= length) wr = 0;

            l[start + i] += (a * 0.6f + c * 0.4f) * mix;
            r[start + i] += (b * 0.6f + c * 0.4f) * mix;
        }
    }
}

}  // namespace odyssey
