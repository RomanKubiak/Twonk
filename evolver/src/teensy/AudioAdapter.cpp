#include "AudioAdapter.hpp"

namespace evolver {

void AudioAdapter::update() {
    audio_block_f32_t* in[inputPairs * 2] = {};
    for (int c = 0; c < inputPairs * 2; c++) in[c] = receiveReadOnly_f32(c);

    audio_block_f32_t* out[outputChannels] = {};
    float* data[outputChannels] = {};
    bool short_ = false;
    for (int c = 0; c < outputChannels; c++) {
        out[c] = allocate_f32();
        if (out[c] == nullptr) { short_ = true; break; }
        data[c] = out[c]->data;
    }

    if (short_) {
        for (int c = 0; c < outputChannels; c++)
            if (out[c] != nullptr) release(out[c]);
        for (int c = 0; c < inputPairs * 2; c++)
            if (in[c] != nullptr) release(in[c]);
        return;
    }

    // Nothing patched into an input is silence, not an absent input: the engine
    // decides whether it is listening, from the patch's input level.
    engine.setExternalInput(in[0] != nullptr ? in[0]->data : silence,
                            in[1] != nullptr ? in[1]->data : silence);
    engine.renderChannels(data);

    for (int c = 0; c < outputChannels; c++) {
        transmit(out[c], c);
        release(out[c]);
    }
    for (int c = 0; c < inputPairs * 2; c++)
        if (in[c] != nullptr) release(in[c]);
}

}  // namespace evolver
