#include "Delay.hpp"

#include "Config.hpp"

namespace evolver {

void Delay::init(float* left, float* right, std::size_t frames, float fsHz) {
    bufferLeft = left;
    bufferRight = right;
    length = frames;
    fs = fsHz;
    write = 0;
    quiet = frames;
    if (bufferLeft == nullptr || bufferRight == nullptr) { length = 0; return; }
    for (std::size_t i = 0; i < length; i++) bufferLeft[i] = bufferRight[i] = 0.0f;
}

void Delay::set(float seconds, float feedback) {
    const float longest = length > 2 ? static_cast<float>(length - 2) : 0.0f;
    float samples = seconds * fs;
    if (samples < 1.0f) samples = 1.0f;
    if (samples > longest) samples = longest;
    delaySamples = samples;
    feedbackAmount = feedback;
}

void Delay::processBlock(float* left, float* right, int frames) {
    if (length == 0) return;

    for (int n = 0; n < frames; n++) {
        const float readAt = static_cast<float>(write) + static_cast<float>(length) - delaySamples;
        std::size_t index = static_cast<std::size_t>(readAt) % length;
        const float frac = readAt - static_cast<float>(static_cast<std::size_t>(readAt));
        const std::size_t next = index + 1 >= length ? 0 : index + 1;

        const float wetLeft = bufferLeft[index] + frac * (bufferLeft[next] - bufferLeft[index]);
        const float wetRight = bufferRight[index] + frac * (bufferRight[next] - bufferRight[index]);

        const float inLeft = left[n] + wetLeft * feedbackAmount;
        const float inRight = right[n] + wetRight * feedbackAmount;
        bufferLeft[write] = inLeft;
        bufferRight[write] = inRight;

        const bool sounding = inLeft > 1e-6f || inLeft < -1e-6f || inRight > 1e-6f || inRight < -1e-6f;
        quiet = sounding ? 0 : (quiet < length ? quiet + 1 : length);

        left[n] = wetLeft;
        right[n] = wetRight;
        write = write + 1 >= length ? 0 : write + 1;
    }
}

}  // namespace evolver
