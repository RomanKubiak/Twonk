#include "Voice.hpp"

#include <cmath>

namespace evolver {

namespace {

/// @brief Hertz for a MIDI note.
float noteToHz(float note) {
    return 440.0f * std::exp2((note - 69.0f) / 12.0f);
}

}  // namespace

void Voice::init(float fsHz, const WaveBank* bank, const PpgTable* ppg) {
    fs = fsHz;
    waves = bank;
    ppgWaves = ppg;
    for (DigitalOsc& o : digital) o.init(fs);
    for (Osc& o : analog) o.init(fs);
    filterLeft.init(fs);
    filterRight.init(fs);
    filterEnv.init(fs);
    vcaEnv.init(fs);
    env3.init(fs);
    for (Lfo& l : lfo) l.init(fs);
    sounding = false;
}

void Voice::noteOn(std::uint8_t note, std::uint8_t vel) {
    heldNote = note;
    velocity = static_cast<float>(vel) / 127.0f;
    baseHz = noteToHz(static_cast<float>(note));
    filterEnv.configure(patchData.filterEnv);
    vcaEnv.configure(patchData.vcaEnv);
    env3.configure(patchData.env3);
    filterEnv.gateOn(velocity);
    vcaEnv.gateOn(velocity);
    env3.gateOn(velocity);
    for (int i = 0; i < lfoCount; i++) lfo[i].configure(patchData.lfo[i]);
    sounding = true;
}

void Voice::noteOff(std::uint8_t note) {
    if (!sounding || note != heldNote) return;
    filterEnv.gateOff();
    vcaEnv.gateOff();
    env3.gateOff();
}

float Voice::renderDigital(int which, float increment) {
    const OscPatch& p = patchData.osc[which];
    switch (p.mode) {
        case DigitalMode::vsShape: {
            const float phase = digital[which].advance(increment);
            return waves != nullptr ? waves->sample(p.shape, phase) : 0.0f;
        }
        case DigitalMode::ppgSweep:
        case DigitalMode::ppgStepped: {
            // The phase lives in the same oscillator whichever mode is running,
            // so switching modes does not jump the waveform.
            const float phase = digital[which].advance(increment);
            if (ppgWaves == nullptr) return 0.0f;
            return p.mode == DigitalMode::ppgSweep
                       ? ppgWaves->sample(p.table, p.wavePosition, phase)
                       : ppgWaves->sampleStepped(p.table, p.wavePosition, phase);
        }
    }
    return 0.0f;
}

Voice::Controls Voice::updateControls(int frames) {
    Controls c;

    float filterMod = 0.0f;
    // The LFOs run so their phases stay honest; routing them is the mod
    // matrix's job and is not written yet.
    for (int i = 0; i < lfoCount; i++) (void)lfo[i].advance(frames);

    for (int i = 0; i < oscCount; i++) {
        const OscPatch& p = patchData.osc[i];
        const float semis = p.semitone - 36.0f + p.fine * 0.01f;
        c.increment[i] = baseHz * std::exp2(semis / 12.0f) / fs;
    }

    float env = 0.0f;
    for (int n = 0; n < frames; n++) env = filterEnv.tick();
    filterMod += env * patchData.filter.envAmount;

    const float keyTrack = (static_cast<float>(heldNote) - 60.0f) * patchData.filter.keyAmount;
    const float semitone = patchData.filter.semitone + keyTrack + filterMod * 48.0f;
    c.cutoffHz = 8.1758f * std::exp2(semitone / 12.0f);

    const float pan = patchData.pan;
    c.panLeft = std::sqrt(0.5f * (1.0f - pan));
    c.panRight = std::sqrt(0.5f * (1.0f + pan));
    return c;
}

void Voice::renderBlock(float* left, float* right, int frames) {
    if (!sounding) {
        for (int n = 0; n < frames; n++) left[n] = right[n] = 0.0f;
        return;
    }

    vcaEnv.configure(patchData.vcaEnv);
    filterEnv.configure(patchData.filterEnv);

    for (int base = 0; base < frames; base += controlBlock) {
        const int n = frames - base < controlBlock ? frames - base : controlBlock;
        const Controls c = updateControls(n);
        filterLeft.setCoeffs(c.cutoffHz, patchData.filter.resonance, patchData.filter.poles);
        filterRight.setCoeffs(c.cutoffHz, patchData.filter.resonance, patchData.filter.poles);

        for (int i = 0; i < n; i++) {
            const float amp = vcaEnv.tick() * patchData.vcaLevel;

            float mix = 0.0f;
            mix += renderDigital(0, c.increment[0]) * patchData.osc[0].level;
            mix += renderDigital(1, c.increment[1]) * patchData.osc[1].level;

            const float a3 = analog[0].render(c.increment[2], patchData.osc[2].wave,
                                              patchData.osc[2].pulseWidth);
            if (patchData.osc[3].sync) analog[1].syncFrom(analog[0]);
            const float a4 = analog[1].render(c.increment[3], patchData.osc[3].wave,
                                              patchData.osc[3].pulseWidth);
            mix += a3 * patchData.osc[2].level;
            mix += a4 * patchData.osc[3].level;

            // One mix into two filters: the sides only part company here.
            const float l = filterLeft.process(mix) * amp * c.panLeft;
            const float r = filterRight.process(mix) * amp * c.panRight;
            left[base + i] = clampUnit(l * patchData.programVolume);
            right[base + i] = clampUnit(r * patchData.programVolume);
        }
    }

    if (vcaEnv.idle()) sounding = false;
}

}  // namespace evolver
