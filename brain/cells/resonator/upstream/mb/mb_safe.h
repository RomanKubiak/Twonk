// Guarding the DSP against bad numbers.
//
// Host audio can carry NaN or infinity (a plugin before ours glitching).
// The Mutable code never sees either on the hardware, and one NaN in a
// filter's state stays there for good, so a plugin would go silent (or
// stick at full scale) until reloaded. Input is cleaned on the way in;
// a plugin whose output still goes bad resets its DSP's state.

#pragma once

#include <math.h>

// Far above full scale (+24 dB): louder than this is broken, not audio.
static const float MB_SAFE_LIMIT = 16.0f;

// NaN and infinity become silence; huge values are clamped.
static inline float mb_clean(float x)
{
    if (!(x == x))
        return 0.0f;
    return x > MB_SAFE_LIMIT ? MB_SAFE_LIMIT : (x < -MB_SAFE_LIMIT ? -MB_SAFE_LIMIT : x);
}

// Cleans n samples in place; returns true if any was bad (NaN or
// infinite).
static inline bool mb_clean_block(float* x, int n)
{
    bool bad = false;
    for (int i = 0; i < n; ++i) {
        const float v = x[i];
        if (!isfinite(v))
            bad = true;
        x[i] = mb_clean(v);
    }
    return bad;
}
