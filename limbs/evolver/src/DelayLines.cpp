#include "DelayLines.hpp"

#include <cmath>

namespace evolver {

void DelayLines::init(std::int16_t* buffer, std::size_t frames, float fsHz) {
    init(static_cast<float*>(nullptr), 0, fsHz);
    narrow = buffer;
    if (narrow == nullptr) return;
    length = frames;
    quiet = frames;
    for (std::size_t i = 0; i < length; i++) narrow[i] = 0;
}

void DelayLines::store(std::size_t i, float v) {
    if (line) { line[i] = v; return; }
    // v is within +-2 already. Truncated toward zero, not rounded: a rounded feedback loop can hold
    // a step or two for ever (a limit cycle), and the line would never go idle
    const float scaled = v * 16384.0f;
    narrow[i] = static_cast<std::int16_t>(scaled >= 32767.0f ? 32767.0f : (scaled <= -32768.0f ? -32768.0f : scaled));
}

void DelayLines::init(float* buffer, std::size_t frames, float fsHz) {
    line = buffer;
    narrow = nullptr;
    length = frames;
    fs = fsHz;
    write = 0;
    quiet = frames;
    filterReturn = 0.0f;
    for (int t = 0; t < delayTapCount; t++) { tapSamples[t] = 1.0f; tapLevel[t] = 0.0f; }
    if (line == nullptr) { length = 0; return; }
    for (std::size_t i = 0; i < length; i++) line[i] = 0.0f;
}

void DelayLines::setTap(int tap, float seconds, float level, bool moving) {
    if (tap < 0 || tap >= delayTapCount) return;
    const float longest = length > 2 ? static_cast<float>(length - 2) : 1.0f;
    float samples = seconds * fs;
    if (samples < 1.0f) samples = 1.0f;
    if (samples > longest) samples = longest;
    // whole samples, as the unit reads them: its loop loses the same 0.13 dB a trip at 1 kHz and at 8
    // (evo_sound.py parts5), where a tap between two samples dulled every one of ours
    // - but one that a modulation moves glides between them, as the unit's does
    tapSamples[tap] = moving ? samples : std::floor(samples + 0.05f);
    tapLevel[tap] = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
}

void DelayLines::setFeedback(float toDelay, float toFilter) {
    feedbackToDelay = toDelay;
    feedbackToFilter = toFilter;
}

float DelayLines::process(float in) {
    if (length == 0) { filterReturn = 0.0f; return 0.0f; }

    float summed = 0.0f;
    for (int t = 0; t < delayTapCount; t++) {
        if (tapLevel[t] <= 0.0f) continue;
        const float readAt = static_cast<float>(write) + static_cast<float>(length) - tapSamples[t];
        const std::size_t index = static_cast<std::size_t>(readAt) % length;
        const float frac = readAt - std::floor(readAt);
        const std::size_t next = index + 1 >= length ? 0 : index + 1;
        const float a = read(index);
        summed += (a + frac * (read(next) - a)) * tapLevel[t];
    }

    // the unit's delay is 16-bit: a feedback that runs away clips there rather than growing for ever
    float written = in + summed * feedbackToDelay;
    written = written > 2.0f ? 2.0f : (written < -2.0f ? -2.0f : written);
    store(write, written);
    write = write + 1 >= length ? 0 : write + 1;

    const bool sounding = written > 1e-6f || written < -1e-6f;
    quiet = sounding ? 0 : (quiet < length ? quiet + 1 : length);

    // Feedback 2 goes back into the analog filter, whose input is AC coupled: no DC through it, so
    // the taps adding in phase at DC cannot latch the two loops together (program 6, bank 1, with
    // three taps up and both feedbacks high, plays on the unit; without this it stuck at a rail)
    const float back = summed * feedbackToFilter;
    returnDc += 0.0013f * (back - returnDc);   // about 10 Hz at 48 kHz
    filterReturn = back - returnDc;
    return summed;
}

}  // namespace evolver
