#include "Bbd.hpp"

#include <cstring>

#include "Config.hpp"

#include "Fast.hpp"

#include "Psram.hpp"

namespace odyssey {

namespace {

/// The delay line lives in PSRAM, which is reached through the XIP cache and
/// written straight through, so a scattered read-write per sample costs several
/// times the arithmetic around it (measured: 10% of real time against 4% with
/// the line in SRAM). Both heads move one sample per sample, so a block's worth
/// of each window is contiguous: it is copied into SRAM in one go, worked on
/// there, and copied back. The windows cannot overlap because @ref set keeps the
/// delay longer than a block.
float stageRdL[audioBlock + 1];
float stageRdR[audioBlock + 1];
float stageWrL[audioBlock];
float stageWrR[audioBlock];

/// The line is stored as 16-bit at this scale, so it holds +-2.0 before
/// clipping. Feedback can push a sustained signal past 1.0 and the clip then
/// acts as the output stage's own limit, which is what the hardware does too.
constexpr float lineScale = 16384.0f;
constexpr float lineInvScale = 1.0f / lineScale;

/// @brief Read @p n samples out of a ring buffer, converting to float.
void ringRead(const std::int16_t* buf, std::size_t len, std::size_t from, float* dst, int n) {
    std::size_t at = from;
    for (int i = 0; i < n; i++) {
        dst[i] = static_cast<float>(buf[at]) * lineInvScale;
        if (++at >= len) at = 0;
    }
}

/// @brief Write @p n samples into a ring buffer, converting from float.
void ringWrite(std::int16_t* buf, std::size_t len, std::size_t to, const float* src, int n) {
    std::size_t at = to;
    for (int i = 0; i < n; i++) {
        float v = src[i] * lineScale;
        if (v > 32767.0f) v = 32767.0f;
        if (v < -32768.0f) v = -32768.0f;
        buf[at] = static_cast<std::int16_t>(v);
        if (++at >= len) at = 0;
    }
}

float hiss(unsigned& seed) {
    seed = seed * 1664525u + 1013904223u;
    return (static_cast<float>(static_cast<int>(seed >> 9)) / 4194304.0f - 1.0f) * 0.0025f;
}

}  // namespace

bool Bbd::init(float fsHz, float maxDelaySeconds) {
    fs = fsHz;
    len = static_cast<std::size_t>(maxDelaySeconds * fs);
    bufL = static_cast<std::int16_t*>(Psram::alloc(len * sizeof(std::int16_t)));
    bufR = static_cast<std::int16_t*>(Psram::alloc(len * sizeof(std::int16_t)));
    if (!bufL || !bufR) {
        enabled = false;
        return false;
    }
    for (std::size_t i = 0; i < len; i++) bufL[i] = bufR[i] = 0;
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
        const float floorLevel = 0.5f * lineInvScale;   // rounds to a stored zero
        const bool sounding = nextL > floorLevel || nextL < -floorLevel ||
                              nextR > floorLevel || nextR < -floorLevel;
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
