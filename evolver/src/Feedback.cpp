#include "Feedback.hpp"

#include <cmath>

namespace evolver {

namespace {

/// The lowest note the frequency control reaches, as a MIDI note number.
constexpr float lowestNote = 17.0f;      ///< F0

/// @brief Hertz for a MIDI note.
float noteToHz(float note) {
    return 440.0f * std::exp2((note - 69.0f) / 12.0f);
}

/// @brief The soft limit the loop settles against at ordinary levels.
float settle(float x) {
    return x / (1.0f + std::fabs(x));
}

/// @brief A harder, more ragged limit for grunge.
///
/// The manual says grunge "enables nastier feedback at higher levels" and does
/// nothing at low ones, so the curve has to be the same as @ref settle until
/// the loop is being driven and only then part company with it.
float settleNasty(float x) {
    const float soft = settle(x);
    const float magnitude = std::fabs(x);
    if (magnitude < 0.5f) return soft;
    const float hard = x > 0.0f ? 1.0f : -1.0f;
    const float blend = magnitude - 0.5f > 1.0f ? 1.0f : magnitude - 0.5f;
    return soft + blend * (hard * 0.9f - soft);
}

}  // namespace

void Feedback::init(float* buffer, int frames, float fsHz) {
    line = buffer;
    length = frames;
    fs = fsHz;
    write = 0;
    banded = 0.0f;
    if (line == nullptr || length <= 0) { length = 0; return; }
    for (int i = 0; i < length; i++) line[i] = 0.0f;
}

void Feedback::setBandLimit(float cutoffHz) {
    if (cutoffHz <= 0.0f) { bandCoeff = 1.0f; return; }
    const float nyquist = fs * 0.49f;
    const float fc = cutoffHz > nyquist ? nyquist : cutoffHz;
    bandCoeff = 1.0f - std::exp(-6.2831853f * fc / fs);
}

void Feedback::set(float semitone, float amount, bool grunge) {
    const float hz = noteToHz(lowestNote + semitone);
    float samples = fs / hz;
    if (samples < 2.0f) samples = 2.0f;
    if (length > 2 && samples > static_cast<float>(length - 2))
        samples = static_cast<float>(length - 2);
    delaySamples = samples;
    gain = amount;
    nasty = grunge;
}

float Feedback::process(float fromFilter) {
    if (length == 0 || gain <= 0.0f) return 0.0f;

    const float readAt = static_cast<float>(write) + static_cast<float>(length) - delaySamples;
    const int index = static_cast<int>(readAt) % length;
    const float frac = readAt - std::floor(readAt);
    const int next = index + 1 >= length ? 0 : index + 1;
    const float delayed = line[index] + frac * (line[next] - line[index]);

    // What goes round the loop has been through a reconstruction filter and an
    // anti-alias filter by the time it comes back.
    banded += bandCoeff * (fromFilter - banded);
    line[write] = banded;
    write = write + 1 >= length ? 0 : write + 1;

    const float driven = delayed * gain * 1.6f;
    return nasty ? settleNasty(driven) : settle(driven);
}

}  // namespace evolver
