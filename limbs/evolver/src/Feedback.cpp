#include "Feedback.hpp"

#include <cmath>

namespace evolver {

namespace {

/// The lowest note the frequency control reaches, as a MIDI note number.
constexpr float lowestNote = 24.0f;      ///< C1: step s sings at note 24 + s (measured: 36 is C4)

/// Loop gain per unit of amount: the unit's loop is at -56 dB at amount 52 and singing at 56
/// (frequency 24 and 12, any Voice Volume: tools/compare fb_vol, run 31), and the loop's lowpass
/// and DC block take 0.944 of the fundamental on each trip; 0.49 puts the model's growth there
/// (0.52 sang only from 60, and not at all within a note at frequency 12 or 0).
constexpr float gainPerAmount = 1.0f / (0.49f * 0.944f);
/// Where the loop clips: the unit's oscillation is a square, odd harmonics, 18.5 dB above an
/// open saw at osc level 50, and barely louder at amount 100 than at 60 (1 dB).
constexpr float ceiling = 1.8f;

/// @brief Nearly a hard clip at +-ceiling: z / (1 + z^16)^(1/16).
float clip(float x) {
    const float z = x / ceiling;
    const float z2 = z * z, z4 = z2 * z2, z8 = z4 * z4;
    return ceiling * z / std::sqrt(std::sqrt(std::sqrt(std::sqrt(1.0f + z8 * z8))));
}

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
    dcState = 0.0f;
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
    // a full period, not inverted: below the point where it sings the unit's loop lifts a saw's
    // harmonics (+2.6 dB at amount 20, +5.3 at 40 - an inverting loop would cut the even ones),
    // and once it sings the clip makes it a square, odd harmonics only. The loop's lowpass (three
    // times the pitch) lags the fundamental atan(1/3) = 0.0512 of a period and its DC block (0.1
    // times) leads it atan(0.1) = 0.0159: the delay is a period less the difference.
    const float hz = noteToHz(lowestNote + semitone);
    float samples = fs / hz * (1.0f + 0.0159f - 0.0512f);
    dcCoeff = 1.0f - std::exp(-6.2831853f * hz * 0.1f / fs);
    if (samples < 2.0f) samples = 2.0f;
    if (length > 2 && samples > static_cast<float>(length - 2))
        samples = static_cast<float>(length - 2);
    delaySamples = samples;
    // the loop's lowpass follows its pitch (three times it): the fundamental gains 1.2 dB a trip
    // on its octave, so it wins, and the clip squares it again - every setting sings one clean
    // square at its pitch, as the unit's loop does
    // (five times sharpens the squares edges toward the units, but at amount 100 frequencies 24
    // and 36 then sing an octave up: tools/compare run 32, model_probe)
    setBandLimit(hz * 3.0f < 100.0f ? 100.0f : hz * 3.0f);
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
    dcState += dcCoeff * (banded - dcState);   // without it a loop that does not invert latches to DC
    // the analog path's own noise (about -70 dB): what the loop grows from when nothing plays, so
    // a long loop (C1 is 32 ms a trip) sings within a note as the unit's does
    noise = noise * 1664525u + 1013904223u;
    const float hiss = static_cast<float>(static_cast<int>(noise)) * 1.5e-13f;
    line[write] = banded - dcState + hiss;
    write = write + 1 >= length ? 0 : write + 1;

    const float driven = delayed * gain * gainPerAmount;
    return nasty ? settleNasty(driven / ceiling) * ceiling : clip(driven);
}

}  // namespace evolver
