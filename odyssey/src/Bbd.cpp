#include "Bbd.hpp"

#include <cstring>

#include "Config.hpp"

#include "Fast.hpp"

#include "Psram.hpp"

namespace odyssey {

namespace {

/// The delay line lives in PSRAM, which is reached through the XIP cache, so a
/// scattered read-write per sample costs several times the arithmetic around it
/// (measured: 10% of real time against 4% with the line in SRAM). Both heads
/// move one sample per sample, so a block's worth of each window is contiguous:
/// it is copied into SRAM in one go, worked on there, and copied back. The
/// windows cannot overlap because @ref set keeps the delay longer than a block.
///
/// Storing the line as 16-bit was tried, to halve the bytes moved; on the board
/// it measured the same 9%, so the cost is not raw bandwidth and the conversion
/// was not worth its complexity.
float stageRdL[audioBlock + 1];
float stageRdR[audioBlock + 1];
float stageWrL[audioBlock];
float stageWrR[audioBlock];

/// @brief Copy @p n samples out of a ring buffer, starting at @p from.
void ringRead(const float* buf, std::size_t len, std::size_t from, float* dst, int n) {
    const std::size_t run = len - from;                 // samples before the wrap
    const auto want = static_cast<std::size_t>(n);
    if (run >= want) {
        std::memcpy(dst, buf + from, want * sizeof(float));
        return;
    }
    std::memcpy(dst, buf + from, run * sizeof(float));
    std::memcpy(dst + run, buf, (want - run) * sizeof(float));
}

/// @brief Copy @p n samples into a ring buffer, starting at @p to.
void ringWrite(float* buf, std::size_t len, std::size_t to, const float* src, int n) {
    const std::size_t run = len - to;
    const auto want = static_cast<std::size_t>(n);
    if (run >= want) {
        std::memcpy(buf + to, src, want * sizeof(float));
        return;
    }
    std::memcpy(buf + to, src, run * sizeof(float));
    std::memcpy(buf, src + run, (want - run) * sizeof(float));
}

float hiss(unsigned& seed) {
    seed = seed * 1664525u + 1013904223u;
    return (static_cast<float>(static_cast<int>(seed >> 9)) / 4194304.0f - 1.0f) * 0.0025f;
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
    // A block is staged in SRAM, so the heads must stay more than a block apart
    const float minS = static_cast<float>(audioBlock + 2) / fs;
    if (delaySecondsIn < minS) delaySecondsIn = minS;
    if (delaySecondsIn > maxS - 0.001f) delaySecondsIn = maxS - 0.001f;
    delaySeconds = delaySecondsIn;
    feedback = feedbackIn;
    stereo = stereoIn;
    pingpong = pingpongIn;
}

void Bbd::processBlock(float* l, float* r, int frames) {
    if (!enabled) return;

    // --- control rate: everything that only moves when the controls do ------
    const float coef = 1.0f / (1.0f + delaySeconds * 30.0f);  // BBD bandwidth vs delay
    const float off = stereo ? 0.013f : 0.0f;
    const float fb = feedback;
    const bool st = stereo;
    const bool pp = pingpong;

    const float dL = delaySeconds * fs;
    const float dR = (delaySeconds + off) * fs;
    std::size_t iL = static_cast<std::size_t>(dL);
    std::size_t iR = static_cast<std::size_t>(dR);
    const float fracL = dL - static_cast<float>(iL);
    const float fracR = dR - static_cast<float>(iR);
    if (iL >= len) iL = len - 1;
    if (iR >= len) iR = len - 1;

    // --- hot state in locals, so it is not reloaded every sample ------------
    if (frames > audioBlock) frames = audioBlock;       // the staging buffers' size
    const std::size_t w0 = wr;
    std::size_t ra = w0 + len - iL;
    if (ra >= len) ra -= len;
    std::size_t rb = w0 + len - iR;
    if (rb >= len) rb -= len;

    // Both taps interpolate between a sample and the one before it, so each
    // window starts one sample earlier and is one longer than the block.
    ringRead(bufL, len, ra == 0 ? len - 1 : ra - 1, stageRdL, frames + 1);
    ringRead(bufR, len, rb == 0 ? len - 1 : rb - 1, stageRdR, frames + 1);

    float inL = inLpL, inR = inLpR, outL = outLpL, outR = outLpR;
    unsigned seed = noiseSeed;
    std::size_t q = quiet;

    for (int n = 0; n < frames; n++) {
        const float dryL = l[n];
        const float dryR = st ? r[n] : dryL;
        inL += coef * (dryL - inL);
        inR += coef * (dryR - inR);

        float wetL = stageRdL[n + 1] * (1.0f - fracL) + stageRdL[n] * fracL;
        float wetR = stageRdR[n + 1] * (1.0f - fracR) + stageRdR[n] * fracR;

        outL += coef * (wetL - outL);
        outR += coef * (wetR - outR);

        // The hiss is the output stage's noise floor, so it is added after the
        // feedback is taken: recirculating it would keep the line permanently
        // above the quiet threshold and @ref idle could never become true.
        const float nextL = inL + (pp ? outR : outL) * fb;
        const float nextR = inR + (pp ? outL : outR) * fb;
        stageWrL[n] = nextL;
        stageWrR[n] = nextR;
        const bool sounding = nextL > 1e-6f || nextL < -1e-6f || nextR > 1e-6f || nextR < -1e-6f;
        q = sounding ? 0 : (q < len ? q + 1 : len);

        l[n] = outL + hiss(seed);       // fully wet; the engine mixes the return
        r[n] = outR + hiss(seed);
    }

    ringWrite(bufL, len, w0, stageWrL, frames);
    ringWrite(bufR, len, w0, stageWrR, frames);
    std::size_t w = w0 + static_cast<std::size_t>(frames);
    if (w >= len) w -= len;

    wr = w;
    inLpL = inL; inLpR = inR; outLpL = outL; outLpR = outR;
    noiseSeed = seed;
    quiet = q;
}

}  // namespace odyssey
