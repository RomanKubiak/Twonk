#include "AudioAdapter.hpp"

#include <cmath>

namespace evolver {

void AudioAdapter::update() {
    audio_block_f32_t* in[inputPairs * 2] = {};
    for (int c = 0; c < inputPairs * 2; c++) in[c] = receiveReadOnly_f32(c);

    if (!running) {
        for (int c = 0; c < inputPairs * 2; c++)
            if (in[c] != nullptr) release(in[c]);
        return;
    }

    audio_block_f32_t* out[outputChannels] = {};
    bool short_ = false;
    for (int c = 0; c < outputChannels; c++) {
        out[c] = allocate_f32();
        if (out[c] == nullptr) { short_ = true; break; }
    }
    if (short_) {
        for (int c = 0; c < outputChannels; c++)
            if (out[c] != nullptr) release(out[c]);
        for (int c = 0; c < inputPairs * 2; c++)
            if (in[c] != nullptr) release(in[c]);
        return;
    }

#ifndef EVOLVER_RENDER_MASK
#define EVOLVER_RENDER_MASK 0xFF   // which instances render; a test can leave some silent
#endif
    for (int i = 0; i < instanceCount; i++) {
        if (!(EVOLVER_RENDER_MASK & (1 << i))) {
            for (int n = 0; n < audioBlock; n++) out[2 * i]->data[n] = out[2 * i + 1]->data[n] = 0.0f;
            continue;
        }
        // Nothing patched into an input is silence, not an absent input: the
        // engine decides whether it is listening, from the patch's input level.
        const float* left = in[2 * i] != nullptr ? in[2 * i]->data : silence;
        const float* right = in[2 * i + 1] != nullptr ? in[2 * i + 1]->data : silence;
        engines[i].setExternalInput(left, right);
        float* outLeft = out[2 * i]->data;
        float* outRight = out[2 * i + 1]->data;
        engines[i].renderBlock(outLeft, outRight);

        float p = peak[i], q = inputPeak[i];
        for (int n = 0; n < audioBlock; n++) {
            p = std::fmax(p, std::fmax(std::fabs(outLeft[n]), std::fabs(outRight[n])));
            q = std::fmax(q, std::fmax(std::fabs(left[n]), std::fabs(right[n])));
        }
        peak[i] = p;
        inputPeak[i] = q;
    }

    for (int c = 0; c < outputChannels; c++) {
        transmit(out[c], c);
        release(out[c]);
    }
    for (int c = 0; c < inputPairs * 2; c++)
        if (in[c] != nullptr) release(in[c]);
    rendered = rendered + 1;
}

float AudioAdapter::takePeak(int i) {
    if (i < 0 || i >= instanceCount) return 0.0f;
    __disable_irq();
    const float p = peak[i];
    peak[i] = 0.0f;
    __enable_irq();
    return p;
}

float AudioAdapter::takeInputPeak(int i) {
    if (i < 0 || i >= instanceCount) return 0.0f;
    __disable_irq();
    const float p = inputPeak[i];
    inputPeak[i] = 0.0f;
    __enable_irq();
    return p;
}

}  // namespace evolver
