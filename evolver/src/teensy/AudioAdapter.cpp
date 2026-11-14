#include "AudioAdapter.hpp"

namespace evolver {

void AudioAdapter::update() {
    audio_block_f32_t* inLeft = receiveReadOnly_f32(0);
    audio_block_f32_t* inRight = receiveReadOnly_f32(1);
    audio_block_f32_t* outLeft = allocate_f32();
    audio_block_f32_t* outRight = allocate_f32();

    if (outLeft == nullptr || outRight == nullptr) {
        if (outLeft != nullptr) release(outLeft);
        if (outRight != nullptr) release(outRight);
        if (inLeft != nullptr) release(inLeft);
        if (inRight != nullptr) release(inRight);
        return;
    }

    // Nothing patched into the inputs is silence, not an absent input: the
    // engine decides whether it is listening, from the patch's input level.
    engine.setExternalInput(inLeft != nullptr ? inLeft->data : silence,
                            inRight != nullptr ? inRight->data : silence);
    engine.renderBlock(outLeft->data, outRight->data);

    transmit(outLeft, 0);
    transmit(outRight, 1);
    release(outLeft);
    release(outRight);
    if (inLeft != nullptr) release(inLeft);
    if (inRight != nullptr) release(inRight);
}

}  // namespace evolver
