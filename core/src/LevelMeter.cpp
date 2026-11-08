#include "LevelMeter.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr float rmsSeconds = 0.3f;
constexpr float peakFallDb = 20.0f;       ///< The peak falls by this many dB ...
constexpr float peakFallSeconds = 1.7f;   ///< ... in this many seconds.
constexpr float clipLevel = 0.999f;
constexpr float vuOmega = 14.0f;          ///< VU movement natural frequency (rad/s): 99% in 300 ms.
constexpr float vuDamping = 0.81f;        ///< VU movement damping: about 1% overshoot.
constexpr float halfPi = 1.5707963f;      ///< Scales a sine's rectified mean to its peak.

float publishable(double lufs)
{
    return std::isfinite(lufs) ? static_cast<float>(lufs) : -999.0f;
}

}  // namespace

void LevelMeter::setSampleRate(unsigned int rate)
{
    sampleRate = static_cast<float>(std::max(1u, rate));
    rmsCoef = 1.0f - std::exp(-1.0f / (rmsSeconds * sampleRate));
    energy = {};
    vuLevel = vuSpeed = 0.0f;
    for (int c = 0; c < 2; ++c) {
        peak[static_cast<std::size_t>(c)].store(0.0f, std::memory_order_relaxed);
        rms[static_cast<std::size_t>(c)].store(0.0f, std::memory_order_relaxed);
    }
    vu.store(0.0f, std::memory_order_relaxed);
}

void LevelMeter::process(const float* left, const float* right, unsigned int frames, unsigned int stride)
{
    if (frames == 0)
        return;
    const float seconds = static_cast<float>(frames) / sampleRate;
    const float fall = std::pow(10.0f, -peakFallDb / 20.0f * seconds / peakFallSeconds);

    float rectified = 0.0f;
    bool clipped = false;
    for (std::size_t c = 0; c < 2; ++c) {
        const float* in = c == 0 ? left : right;
        float top = 0.0f;
        float sum = 0.0f;
        float e = energy[c];
        for (unsigned int i = 0; i < frames; ++i, in += stride) {
            const float x = *in;
            const float magnitude = std::fabs(x);
            top = std::max(top, magnitude);
            sum += magnitude;
            e += rmsCoef * (x * x - e);
        }
        energy[c] = e;
        rectified += sum;
        clipped = clipped || top >= clipLevel;
        peak[c].store(std::max(top, peak[c].load(std::memory_order_relaxed) * fall), std::memory_order_relaxed);
        rms[c].store(std::sqrt(e), std::memory_order_relaxed);
    }
    if (clipped)
        clips.fetch_add(1, std::memory_order_relaxed);

    // the needle: a damped second-order movement driven by the rectified signal
    const float target = rectified / (2.0f * static_cast<float>(frames)) * halfPi;
    vuSpeed += (vuOmega * vuOmega * (target - vuLevel) - 2.0f * vuDamping * vuOmega * vuSpeed) * seconds;
    vuLevel = std::max(0.0f, vuLevel + vuSpeed * seconds);
    vu.store(vuLevel, std::memory_order_relaxed);
}

LevelMeter::Reading LevelMeter::read() const
{
    Reading reading;
    for (std::size_t c = 0; c < 2; ++c) {
        reading.peak[c] = peak[c].load(std::memory_order_relaxed);
        reading.rms[c] = rms[c].load(std::memory_order_relaxed);
    }
    reading.vu = vu.load(std::memory_order_relaxed);
    reading.clips = clips.load(std::memory_order_relaxed);
    return reading;
}

LoudnessMeter::~LoudnessMeter()
{
    if (state)  // never set when the device did not open
        ebur128_destroy(&state);
    for (std::atomic<ebur128_state*>* slot : {&incoming, &retired})
        if (ebur128_state* s = slot->exchange(nullptr))
            ebur128_destroy(&s);
}

ebur128_state* LoudnessMeter::create() const
{
    // M, S, I in histogram mode: no allocation while processing, and a fixed memory use however
    // long the machine runs. No true peak: 4x oversampling is by far its most expensive part.
    return sampleRate > 0 && channelCount > 0
               ? ebur128_init(channelCount, sampleRate, EBUR128_MODE_S | EBUR128_MODE_I | EBUR128_MODE_HISTOGRAM)
               : nullptr;
}

void LoudnessMeter::configure(unsigned int rate, unsigned int channels)
{
    if (state)
        ebur128_destroy(&state);
    sampleRate = rate;
    channelCount = channels;
    state = create();
    framesSincePublish = 0;
    momentary.store(-999.0f, std::memory_order_relaxed);
    shortTerm.store(-999.0f, std::memory_order_relaxed);
    integrated.store(-999.0f, std::memory_order_relaxed);
}

void LoudnessMeter::process(const float* interleaved, unsigned int frames)
{
    if (ebur128_state* next = incoming.exchange(nullptr, std::memory_order_acq_rel)) {
        retired.store(state, std::memory_order_release);
        state = next;
    }
    if (!state)
        return;
    ebur128_add_frames_float(state, interleaved, frames);

    framesSincePublish += frames;
    if (framesSincePublish < sampleRate / 10)
        return;
    framesSincePublish = 0;
    double value = 0.0;
    if (ebur128_loudness_momentary(state, &value) == EBUR128_SUCCESS)
        momentary.store(publishable(value), std::memory_order_relaxed);
    if (ebur128_loudness_shortterm(state, &value) == EBUR128_SUCCESS)
        shortTerm.store(publishable(value), std::memory_order_relaxed);
    if (ebur128_loudness_global(state, &value) == EBUR128_SUCCESS)
        integrated.store(publishable(value), std::memory_order_relaxed);
}

LoudnessMeter::Reading LoudnessMeter::read() const
{
    Reading reading;
    reading.momentary = momentary.load(std::memory_order_relaxed);
    reading.shortTerm = shortTerm.load(std::memory_order_relaxed);
    reading.integrated = integrated.load(std::memory_order_relaxed);
    return reading;
}

void LoudnessMeter::reset()
{
    if (ebur128_state* old = retired.exchange(nullptr, std::memory_order_acq_rel))
        ebur128_destroy(&old);
    if (ebur128_state* unused = incoming.exchange(create(), std::memory_order_acq_rel))
        ebur128_destroy(&unused);
    integrated.store(-999.0f, std::memory_order_relaxed);
}
