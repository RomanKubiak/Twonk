#include "Bbd.hpp"

#include "Fast.hpp"

#include "Psram.hpp"

namespace odyssey {

namespace {

float onePole(float& state, float x, float a) {
    state += a * (x - state);
    return state;
}

float hiss(unsigned& seed) {
    seed = seed * 1664525u + 1013904223u;
    return (static_cast<float>(static_cast<int>(seed >> 9)) / 4194304.0f - 1.0f) * 0.0025f;
}

/// @brief Fractional read @p delaySeconds behind the write head.
float tap(const float* buf, std::size_t len, std::size_t wr, float delaySeconds, float fs) {
    float d = delaySeconds * fs;
    auto i = static_cast<std::size_t>(d);
    float frac = d - static_cast<float>(i);
    // wr + len - i is below 2*len (i is clamped under len), so one conditional
    // subtraction replaces the integer division a % would cost every sample
    std::size_t a = wr + len - i;
    if (a >= len) a -= len;
    std::size_t c = a + len - 1;
    if (c >= len) c -= len;
    return buf[a] * (1.0f - frac) + buf[c] * frac;
}

}  // namespace

bool Bbd::init(float fsHz, float maxDelaySeconds) {
    fs = fsHz;
    len = static_cast<std::size_t>(maxDelaySeconds * fs);
    bufL = static_cast<float*>(Psram::alloc(len * sizeof(float)));
    bufR = static_cast<float*>(Psram::alloc(len * sizeof(float)));
    if (!bufL || !bufR) {
        enabled = false;
        return false;
    }
    for (std::size_t i = 0; i < len; i++) bufL[i] = bufR[i] = 0.0f;
    wr = 0;
    quiet = len;
    inLpL = inLpR = outLpL = outLpR = 0.0f;
    noiseSeed = 0x1234u;
    enabled = true;
    set(0.3f, 0.35f, true, false);
    return true;
}

void Bbd::set(float delaySecondsIn, float feedbackIn, bool stereoIn, bool pingpongIn) {
    float maxS = static_cast<float>(len) / fs;
    if (delaySecondsIn < 0.001f) delaySecondsIn = 0.001f;
    if (delaySecondsIn > maxS - 0.001f) delaySecondsIn = maxS - 0.001f;
    delaySeconds = delaySecondsIn;
    feedback = feedbackIn;
    stereo = stereoIn;
    pingpong = pingpongIn;
}

void Bbd::process(float& l, float& r) {
    if (!enabled) return;
    float dryL = l, dryR = r;

    // BBD bandwidth shrinks with delay time (longer delay -> darker).
    float a = 1.0f / (1.0f + delaySeconds * 30.0f);
    float xl = onePole(inLpL, dryL, a);
    float xr = onePole(inLpR, stereo ? dryR : dryL, a);

    float off = stereo ? 0.013f : 0.0f;
    float wl = tap(bufL, len, wr, delaySeconds, fs);
    float wrv = tap(bufR, len, wr, delaySeconds + off, fs);

    wl = onePole(outLpL, wl, a) + hiss(noiseSeed);
    wrv = onePole(outLpR, wrv, a) + hiss(noiseSeed);

    float fl = pingpong ? wrv : wl;
    float fr = pingpong ? wl : wrv;
    const float wl2 = xl + fl * feedback;
    const float wr2 = xr + fr * feedback;
    bufL[wr] = wl2;
    bufR[wr] = wr2;
    const bool sounding = wl2 > 1e-6f || wl2 < -1e-6f || wr2 > 1e-6f || wr2 < -1e-6f;
    quiet = sounding ? 0 : (quiet < len ? quiet + 1 : len);
    if (++wr >= len) wr = 0;

    l = wl;     // fully wet; the engine mixes the return
    r = wrv;
}

}  // namespace odyssey
