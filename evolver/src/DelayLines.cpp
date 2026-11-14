#include "DelayLines.hpp"

#include <cmath>

namespace evolver {

void DelayLines::init(float* buffer, std::size_t frames, float fsHz) {
    line = buffer;
    length = frames;
    fs = fsHz;
    write = 0;
    quiet = frames;
    filterReturn = 0.0f;
    if (line == nullptr) { length = 0; return; }
    for (std::size_t i = 0; i < length; i++) line[i] = 0.0f;
    for (int t = 0; t < delayTapCount; t++) { tapSamples[t] = 1.0f; tapLevel[t] = 0.0f; }
}

void DelayLines::setTap(int tap, float seconds, float level) {
    if (tap < 0 || tap >= delayTapCount) return;
    const float longest = length > 2 ? static_cast<float>(length - 2) : 1.0f;
    float samples = seconds * fs;
    if (samples < 1.0f) samples = 1.0f;
    if (samples > longest) samples = longest;
    tapSamples[tap] = samples;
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
        summed += (line[index] + frac * (line[next] - line[index])) * tapLevel[t];
    }

    const float written = in + summed * feedbackToDelay;
    line[write] = written;
    write = write + 1 >= length ? 0 : write + 1;

    const bool sounding = written > 1e-6f || written < -1e-6f;
    quiet = sounding ? 0 : (quiet < length ? quiet + 1 : length);

    filterReturn = summed * feedbackToFilter;
    return summed;
}

}  // namespace evolver
