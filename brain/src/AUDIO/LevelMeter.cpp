#include "LevelMeter.hpp"

#include <algorithm>
#include <cmath>

/// @file LevelMeter.cpp
/// @brief The level and loudness measurements (LevelMeter.hpp).

namespace {

constexpr float rmsSeconds = 0.3f;
constexpr float peakFallDb = 20.0f;       ///< The peak falls by this many dB ...
constexpr float peakFallSeconds = 1.7f;   ///< ... in this many seconds.
constexpr float clipLevel = 0.999f;
constexpr float vuOmega = 14.0f;          ///< VU movement natural frequency (rad/s): 99% in 300 ms.
constexpr float vuDamping = 0.81f;        ///< VU movement damping: about 1% overshoot.
constexpr float halfPi = 1.5707963f;      ///< Scales a sine's rectified mean to its peak.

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

void LoudnessMeter::configure(unsigned int rate, unsigned int channels)
{
    // the BS.1770 K-weighting at this rate (the filter design libebur128 and the standard use)
    const double fs = static_cast<double>(rate);
    {
        const double f0 = 1681.974450955533, gain = 3.999843853973347, q = 0.7071752369554196;
        const double k = std::tan(3.14159265358979323846 * f0 / fs);
        const double vh = std::pow(10.0, gain / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;
        shelf.b0 = static_cast<float>((vh + vb * k / q + k * k) / a0);
        shelf.b1 = static_cast<float>(2.0 * (k * k - vh) / a0);
        shelf.b2 = static_cast<float>((vh - vb * k / q + k * k) / a0);
        shelf.a1 = static_cast<float>(2.0 * (k * k - 1.0) / a0);
        shelf.a2 = static_cast<float>((1.0 - k / q + k * k) / a0);
    }
    {
        const double f0 = 38.13547087602444, q = 0.5003270373238773;
        const double k = std::tan(3.14159265358979323846 * f0 / fs);
        const double a0 = 1.0 + k / q + k * k;
        highPass.b0 = 1.0f;
        highPass.b1 = -2.0f;
        highPass.b2 = 1.0f;
        highPass.a1 = static_cast<float>(2.0 * (k * k - 1.0) / a0);
        highPass.a2 = static_cast<float>((1.0 - k / q + k * k) / a0);
    }
    shelf.z1.fill(0.0f); shelf.z2.fill(0.0f);
    highPass.z1.fill(0.0f); highPass.z2.fill(0.0f);
    channelCount = channels;
    stepFrames = std::max(1u, rate / 10);
    framesInStep = 0;
    sum = 0.0;
    steps.fill(0.0);
    stepCount = stepAt = 0;
    histogram.fill(0);
    resetWanted.store(false, std::memory_order_relaxed);
    momentary.store(-999.0f, std::memory_order_relaxed);
    shortTerm.store(-999.0f, std::memory_order_relaxed);
    integrated.store(-999.0f, std::memory_order_relaxed);
}

void LoudnessMeter::process(const float* interleaved, unsigned int frames)
{
    if (channelCount == 0)
        return;
    if (resetWanted.exchange(false, std::memory_order_acq_rel)) {
        histogram.fill(0);
        integrated.store(-999.0f, std::memory_order_relaxed);
    }
    const unsigned int measured = std::min<unsigned int>(channelCount, maxChannels);
    unsigned int i = 0;
    while (i < frames) {
        const unsigned int n = std::min(frames - i, stepFrames - framesInStep);
        for (unsigned int c = 0; c < measured; ++c) {
            // both K-weighting stages in transposed direct form II, the state kept in registers
            float s1 = shelf.z1[c], s2 = shelf.z2[c], h1 = highPass.z1[c], h2 = highPass.z2[c];
            double acc = 0.0;
            const float* x = interleaved + static_cast<std::size_t>(i) * channelCount + c;
            for (unsigned int f = 0; f < n; ++f) {
                const float in = x[static_cast<std::size_t>(f) * channelCount];
                const float y = shelf.b0 * in + s1;
                s1 = shelf.b1 * in - shelf.a1 * y + s2;
                s2 = shelf.b2 * in - shelf.a2 * y;
                const float k = y + h1;  // b0 = 1
                h1 = -2.0f * y - highPass.a1 * k + h2;
                h2 = y - highPass.a2 * k;
                acc += static_cast<double>(k) * static_cast<double>(k);
            }
            shelf.z1[c] = s1; shelf.z2[c] = s2; highPass.z1[c] = h1; highPass.z2[c] = h2;
            sum += acc;
        }
        framesInStep += n;
        i += n;
        if (framesInStep == stepFrames)
            publish();
    }
}

namespace {
double toLufs(double meanSquare) { return meanSquare > 0.0 ? -0.691 + 10.0 * std::log10(meanSquare) : -999.0; }
}

void LoudnessMeter::publish()
{
    steps[static_cast<std::size_t>(stepAt)] = sum / static_cast<double>(stepFrames);
    stepAt = (stepAt + 1) % shortSteps;
    stepCount = std::min(stepCount + 1, shortSteps);
    sum = 0.0;
    framesInStep = 0;

    auto window = [&](int count) {
        double total = 0.0;
        for (int s = 1; s <= count; ++s)
            total += steps[static_cast<std::size_t>((stepAt - s + shortSteps) % shortSteps)];
        return total / static_cast<double>(count);
    };
    if (stepCount >= 4) {
        // a gating block: 400 ms, every 100 ms (75 % overlap)
        const double block = window(4);
        const double lufs = toLufs(block);
        momentary.store(static_cast<float>(lufs), std::memory_order_relaxed);
        if (lufs > -70.0) {
            const int bin = std::clamp(static_cast<int>((lufs + 70.0) * 10.0), 0, bins - 1);
            ++histogram[static_cast<std::size_t>(bin)];
        }
    }
    if (stepCount >= shortSteps)
        shortTerm.store(static_cast<float>(toLufs(window(shortSteps))), std::memory_order_relaxed);

    // integrated: the mean of the blocks over the absolute gate sets the relative gate 10 LU
    // under it; the result is the mean of the blocks over both
    auto binEnergy = [](int bin) { return std::pow(10.0, ((static_cast<double>(bin) + 0.5) / 10.0 - 70.0 + 0.691) / 10.0); };
    double energy = 0.0, count = 0.0;
    for (int b = 0; b < bins; ++b)
        if (histogram[static_cast<std::size_t>(b)] != 0) {
            energy += binEnergy(b) * histogram[static_cast<std::size_t>(b)];
            count += histogram[static_cast<std::size_t>(b)];
        }
    if (count == 0.0)
        return;
    const double gate = toLufs(energy / count) - 10.0;
    const int first = std::clamp(static_cast<int>(std::ceil((gate + 70.0) * 10.0 - 0.5)), 0, bins);
    energy = 0.0;
    count = 0.0;
    for (int b = first; b < bins; ++b)
        if (histogram[static_cast<std::size_t>(b)] != 0) {
            energy += binEnergy(b) * histogram[static_cast<std::size_t>(b)];
            count += histogram[static_cast<std::size_t>(b)];
        }
    if (count > 0.0)
        integrated.store(static_cast<float>(toLufs(energy / count)), std::memory_order_relaxed);
}

LoudnessMeter::Reading LoudnessMeter::read() const
{
    Reading reading;
    reading.momentary = momentary.load(std::memory_order_relaxed);
    reading.shortTerm = shortTerm.load(std::memory_order_relaxed);
    reading.integrated = integrated.load(std::memory_order_relaxed);
    return reading;
}
