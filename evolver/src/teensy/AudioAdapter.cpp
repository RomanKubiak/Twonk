#include "AudioAdapter.hpp"

namespace evolver {

namespace {

/// @brief Convert one float sample to the int16 the audio library carries.
/// @param value a sample in [-1, 1].
/// @return the same sample as int16.
std::int16_t toPcm(float value) {
    const float scaled = value * 32767.0f;
    if (scaled > 32767.0f) return 32767;
    if (scaled < -32768.0f) return -32768;
    return static_cast<std::int16_t>(scaled);
}

}  // namespace

void AudioAdapter::update() {
    audio_block_t* blockLeft = allocate();
    audio_block_t* blockRight = allocate();
    if (blockLeft == nullptr || blockRight == nullptr) {
        if (blockLeft != nullptr) release(blockLeft);
        if (blockRight != nullptr) release(blockRight);
        return;
    }

    engine.renderBlock(left, right);
    for (int i = 0; i < audioBlock; i++) {
        blockLeft->data[i] = toPcm(left[i]);
        blockRight->data[i] = toPcm(right[i]);
    }

    transmit(blockLeft, 0);
    transmit(blockRight, 1);
    release(blockLeft);
    release(blockRight);
}

}  // namespace evolver
