#include "Feedback.hpp"

#include <cmath>

namespace evolver {

namespace {

/// The lowest note the frequency control reaches, as a MIDI note number.
constexpr float lowestNote = 24.0f;      ///< C1: step s sings at note 24 + s (measured: 36 is C4)

/// Loop gain per unit of amount: the unit's loop dies away at amount 50 and sings at 56.
constexpr float gainPerAmount = 1.0f / 0.53f;
constexpr float shortBy = 4.4f;              ///< samples: 68 us, and what the way round adds here
constexpr float loopLowpassHz = 14000.0f;    ///< the top of the comb: +9 dB at 7.3 kHz, +5 at 14.7
constexpr float dcBlockHz = 3.0f;
constexpr float rumbleLevel = 0.2f * 4.66e-10f;   ///< the slow part of the analog path's noise, under 40 Hz: from it
constexpr float rumbleCoeff = 0.005f;             ///< the loop grows at its lowest note, as the unit's mostly does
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
    rumble = 0.0f;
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
    // a full period, not inverted, and the whole range of it round the loop: under a saw it is a comb
    // (partials lifted 9 dB and cut 4 where they fall on and between the loop's own at frequency 7,
    // amount 40), 68 us short of the pitch the step names, which is where the unit sings (132 Hz for
    // 130.8) and where the comb's teeth stand (evo_sound.py parts1, 2026-12-27)
    const float hz = noteToHz(lowestNote + semitone);
    float samples = fs / hz - shortBy;
    dcCoeff = 1.0f - std::exp(-6.2831853f * dcBlockHz / fs);
    if (samples < 4.0f) samples = 4.0f;
    if (length > 4 && samples > static_cast<float>(length - 4))
        samples = static_cast<float>(length - 4);
    delaySamples = samples;
    setBandLimit(loopLowpassHz);
    gain = amount;
    nasty = grunge;
}

float Feedback::process(float fromFilter) {
    if (length == 0 || gain <= 0.0f) return 0.0f;

    const float readAt = static_cast<float>(write) + static_cast<float>(length) - delaySamples;
    const int index = static_cast<int>(readAt) % length;
    const float frac = readAt - std::floor(readAt);
    const auto at = [&](int i) { return line[i >= length ? i - length : (i < 0 ? i + length : i)]; };
    // four points (Catmull-Rom): two would dull the top of the comb by up to 5 dB a trip
    const float p0 = at(index - 1), p1 = line[index], p2 = at(index + 1), p3 = at(index + 2);
    const float delayed = p1 + 0.5f * frac * (p2 - p0 + frac * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + frac * (3.0f * (p1 - p2) + p3 - p0)));

    // What goes round the loop has been through a reconstruction filter and an
    // anti-alias filter by the time it comes back.
    banded += bandCoeff * (fromFilter - banded);
    dcState += dcCoeff * (banded - dcState);   // without it a loop that does not invert latches to DC
    // the analog path's own noise (about -70 dB): what the loop grows from when nothing plays, so
    // a long loop (C1 is 32 ms a trip) sings within a note as the unit's does
    noise = noise * 1664525u + 1013904223u;
    const float hiss = static_cast<float>(static_cast<int>(noise)) * 1.5e-13f;
    rumble += rumbleCoeff * (static_cast<float>(static_cast<int>(noise)) * rumbleLevel - rumble);
    line[write] = banded - dcState + hiss + rumble;
    write = write + 1 >= length ? 0 : write + 1;

    const float driven = delayed * gain * gainPerAmount;
    return nasty ? settleNasty(driven / ceiling) * ceiling : clip(driven);
}

}  // namespace evolver
