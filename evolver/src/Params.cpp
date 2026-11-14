#include "Params.hpp"

namespace evolver {

ParamRange rangeOf(Param id) {
    switch (id) {
        case Param::osc1Freq: case Param::osc2Freq:
        case Param::osc3Freq: case Param::osc4Freq:
            return {0, 120};                    // semitones over ten octaves
        case Param::osc1Fine: case Param::osc2Fine:
        case Param::osc3Fine: case Param::osc4Fine:
            return {0, 100};                    // 0 = -50 cents, 50 = centred
        case Param::osc1Shape: case Param::osc2Shape:
            return {0, 102};                    // 1-4 analog shapes, then the pulse widths
        case Param::osc3Shape: case Param::osc4Shape:
            return {0, 127};                    // one of the 128 waveshapes
        case Param::filterFreq:
            return {0, 164};                    // semitone steps
        case Param::feedbackFreq:
            return {0, 43};
        case Param::delay1Time:
            return {0, 209};
        case Param::lfo1Freq: case Param::lfo2Freq: case Param::lfo4Freq:
            return {0, 160};                    // 0-150 free, then the synced divisions
        case Param::lfo1Shape: case Param::lfo2Shape: case Param::lfo4Shape:
            return {0, 4};
        case Param::outputPan: case Param::delayFeedbackToFilter:
            return {0, 6};
        case Param::grunge:
            return {0, 1};
        case Param::outputHack:
            return {0, 14};
        case Param::triggerSelect:
            return {0, 5};
        case Param::keyOffTranspose:
            return {0, 73};                     // 0 = ignore MIDI notes, else +-36
        default:
            return {0, 100};                    // the great majority are 0 - 100
    }
}

float unitOf(Param id, std::uint8_t value) {
    const ParamRange r = rangeOf(id);
    if (value <= r.min) return 0.0f;
    if (value >= r.max) return 1.0f;
    const float span = static_cast<float>(r.max - r.min);
    return span > 0.0f ? static_cast<float>(value - r.min) / span : 0.0f;
}

}  // namespace evolver
