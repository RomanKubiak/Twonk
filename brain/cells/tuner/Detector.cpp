#include "Detector.hpp"

#include <algorithm>
#include <cmath>

/// @file Detector.cpp
/// @brief The TUNER's pitch detector.

namespace tuner {

namespace {

constexpr float silence = 5e-4f;      ///< RMS, about -66 dB: under it nothing is played.
constexpr float clearEnough = 0.80f;  ///< Under this likeness it is noise, or a chord.
constexpr float nearlyBest = 0.93f;   ///< The first peak this close to the best is the period.
constexpr int letGo = 8;              ///< Readings without a pitch until it is given up, about 170 ms.

/// @brief Sum of a[i] * b[i], in eight lanes the compiler can put side by side.
float dot(const float* a, const float* b, int n)
{
    float lane[8] = {};
    for (int i = 0; i + 8 <= n; i += 8)
        for (int k = 0; k < 8; ++k) lane[k] += a[i + k] * b[i + k];
    float sum = 0.0f;
    for (float l : lane) sum += l;
    return sum;
}

}  // namespace

float Detector::Biquad::run(float x)
{
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

void Detector::Biquad::lowpass(float hz, float q, float rate)
{
    const float w = 6.2831853f * hz / rate, c = std::cos(w), alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha;
    b1 = (1.0f - c) / a0;
    b0 = b2 = 0.5f * b1;
    a1 = -2.0f * c / a0;
    a2 = (1.0f - alpha) / a0;
}

void Detector::Biquad::highpass(float hz, float q, float rate)
{
    const float w = 6.2831853f * hz / rate, c = std::cos(w), alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha;
    b0 = b2 = 0.5f * (1.0f + c) / a0;
    b1 = -2.0f * b0;
    a1 = -2.0f * c / a0;
    a2 = (1.0f - alpha) / a0;
}

void Detector::prepare(float sampleRate)
{
    const float rate = sampleRate > 8000.0f ? sampleRate : 48000.0f;
    every = std::max(1, static_cast<int>(std::lround(rate / 12000.0f)));
    lowRate = rate / static_cast<float>(every);
    lags = static_cast<int>(std::ceil(lowRate / lowest)) + 2;
    under.highpass(20.0f, 0.7071f, rate);
    over[0].lowpass(1800.0f, 0.5412f, rate);   // a Butterworth of the fourth order
    over[1].lowpass(1800.0f, 1.3066f, rate);
    ring.assign(static_cast<std::size_t>(window + lags), 0.0f);
    sound.assign(ring.size(), 0.0f);
    energy.assign(ring.size() + 1, 0.0);
    likeness.assign(static_cast<std::size_t>(lags), 0.0f);
    reset();
}

void Detector::reset()
{
    std::fill(ring.begin(), ring.end(), 0.0f);
    under.z1 = under.z2 = 0.0f;
    for (Biquad& b : over) b.z1 = b.z2 = 0.0f;
    at = 0;
    phase = fresh = known = missed = 0;
    next = -1;
    shown = fit = 0.0f;
}

void Detector::process(const float* left, const float* right, unsigned int frames)
{
    if (ring.empty()) return;
    for (unsigned int i = 0; i < frames; ++i) {
        float x = 0.5f * (left[i] + right[i]);
        if (!std::isfinite(x)) x = 0.0f;
        x = over[1].run(over[0].run(under.run(std::clamp(x, -8.0f, 8.0f) + 1e-15f)));
        if (++phase < every) continue;
        phase = 0;
        ring[at] = x;
        if (++at == ring.size()) at = 0;
        ++fresh;
    }
    if (next < 0 && fresh >= hop) begin();
    if (next < 0) return;
    // enough shifts for this block that the reading is done before the next one is due
    const int share = static_cast<int>(static_cast<long>(lags) * static_cast<long>(frames) / (hop * every)) + 1;
    const int end = std::min(lags, next + share);
    for (; next < end; ++next) {
        const std::size_t lag = static_cast<std::size_t>(next);
        const double both = energy[window] + energy[lag + window] - energy[lag];
        likeness[lag] = both > 1e-12 ? static_cast<float>(2.0 * static_cast<double>(dot(sound.data(), sound.data() + lag, window)) / both) : 0.0f;
    }
    if (next == lags) finish();
}

void Detector::begin()
{
    fresh = 0;
    std::copy(ring.begin(), ring.begin() + static_cast<std::ptrdiff_t>(at), std::copy(ring.begin() + static_cast<std::ptrdiff_t>(at), ring.end(), sound.begin()));
    for (std::size_t i = 0; i < sound.size(); ++i) energy[i + 1] = energy[i] + static_cast<double>(sound[i]) * static_cast<double>(sound[i]);
    if (energy.back() < static_cast<double>(silence * silence) * static_cast<double>(sound.size())) {
        fit = 0.0f;
        take(0.0f);
        return;
    }
    next = 0;
}

float Detector::peakAt(int lag, float& height) const
{
    const std::size_t i = static_cast<std::size_t>(lag);
    const float a = likeness[i - 1], b = likeness[i], c = likeness[i + 1], bend = a - 2.0f * b + c;
    const float off = bend < -1e-9f ? std::clamp(0.5f * (a - c) / bend, -0.5f, 0.5f) : 0.0f;
    height = b - 0.25f * (a - c) * off;
    return static_cast<float>(lag) + off;
}

void Detector::finish()
{
    next = -1;
    const auto isPeak = [&](int i) {
        const std::size_t k = static_cast<std::size_t>(i);
        return likeness[k] > 0.0f && likeness[k] >= likeness[k - 1] && likeness[k] > likeness[k + 1];
    };
    // past the hill round no shift at all
    int from = 1;
    while (from < lags && likeness[static_cast<std::size_t>(from)] > 0.0f) ++from;
    float best = 0.0f, height = 0.0f;
    for (int i = from; i < lags - 1; ++i)
        if (isPeak(i)) {
            peakAt(i, height);
            best = std::max(best, height);
        }
    fit = std::clamp(best, 0.0f, 1.0f);
    if (best < clearEnough) return take(0.0f);
    float period = 0.0f;
    for (int i = from; i < lags - 1 && period == 0.0f; ++i)
        if (isPeak(i)) {
            const float p = peakAt(i, height);
            if (height >= nearlyBest * best) period = p;
        }
    if (period <= 0.0f) return take(0.0f);
    // the same period over two, three... of its repeats: the error is shared among them
    for (int k = 2;; ++k) {
        const int near = static_cast<int>(std::lround(period * static_cast<float>(k)));
        if (near + 2 >= lags) break;
        int top = near;
        for (int i : {near - 1, near + 1})
            if (likeness[static_cast<std::size_t>(i)] > likeness[static_cast<std::size_t>(top)]) top = i;
        if (!isPeak(top)) break;
        const float p = peakAt(top, height);
        if (height < nearlyBest * best) break;
        period = p / static_cast<float>(k);
    }
    const float hz = lowRate / period;
    take(hz >= lowest && hz <= highest ? hz : 0.0f);
}

void Detector::take(float hz)
{
    if (hz <= 0.0f) {
        if (++missed >= letGo) {
            known = 0;
            shown = 0.0f;
        }
        return;
    }
    missed = 0;
    if (known == readings) std::move(last.begin() + 1, last.end(), last.begin());
    else ++known;
    last[static_cast<std::size_t>(known - 1)] = hz;
    if (known < 3) return;   // the pick's noise, not the string yet
    std::array<float, readings> sorted = last;
    const auto half = sorted.begin() + known / 2;
    std::nth_element(sorted.begin(), half, sorted.begin() + known);
    const float middle = *half;
    const float apart = shown > 0.0f ? std::fabs(middle / shown - 1.0f) : 1.0f;
    shown = apart > 0.03f ? middle : shown + 0.35f * (middle - shown);   // half a semitone on: another note
}

}  // namespace tuner
