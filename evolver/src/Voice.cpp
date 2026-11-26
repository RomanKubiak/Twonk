#include "Voice.hpp"

#include <cmath>

namespace evolver {

namespace {

/// @brief Hertz for a MIDI note.
float noteToHz(float note) {
    return 440.0f * std::exp2((note - 69.0f) / 12.0f);
}

/// @brief Hertz for a cutoff expressed in the hardware's semitone steps.
float semitoneToHz(float semitone) {
    return 8.1758f * std::exp2(semitone / 12.0f);
}

/// How far a modulation of 1.0 moves a frequency, in octaves.
constexpr float frequencyModOctaves = 4.0f;

/// Cents of wander at the top slop setting.
///
/// The manual calls for "small amounts of frequency drift" and says to use a
/// random LFO or noise for anything larger, so five is a few cents and not a
/// detune control.
constexpr float slopCentsAtFull = 7.0f;

/// How strongly the walk is pulled back towards true each control block.
constexpr float slopReturn = 0.004f;

}  // namespace

void Voice::init(float fsHz, const WaveBank* bank, const PpgTable* ppg) {
    fs = fsHz;
    waves = bank;
    ppgWaves = ppg;
    for (Osc& o : analog) o.init(fs);
    for (DigitalOsc& o : digital) o.init(fs);
    lowpassLeft.init(fs);
    lowpassRight.init(fs);
    highpassLeft.init(fs);
    highpassRight.init(fs);
    external.init(fs);
    filterEnv.init(fs);
    vcaEnv.init(fs);
    env3.init(fs);
    for (Lfo& l : lfo) l.init(fs);
    // The loop crosses the converters on the hardware, so it is band limited
    // every trip around. Just under Nyquist, which is where their filters sit.
    feedbackLeft.setBandLimit(fs * 0.45f);
    feedbackRight.setBandLimit(fs * 0.45f);
    sounding = false;
}

void Voice::setMemory(float* loopLeft, float* loopRight, int loopFrames,
                      float* delayBuffer, std::size_t delayFrames) {
    feedbackLeft.init(loopLeft, loopFrames, fs);
    feedbackRight.init(loopRight, loopFrames, fs);
    delay.init(delayBuffer, delayFrames, fs);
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
    sources.set(ModSource::velocity, velocity);
    sources.set(ModSource::noteNumber, static_cast<float>(note) / 127.0f);
    sounding = true;
}

void Voice::setNote(std::uint8_t note, std::uint8_t vel) {
    heldNote = note;
    velocity = static_cast<float>(vel) / 127.0f;
    baseHz = noteToHz(static_cast<float>(note));
    sources.set(ModSource::velocity, velocity);
    sources.set(ModSource::noteNumber, static_cast<float>(note) / 127.0f);
}

void Voice::noteOff(std::uint8_t note) {
    if (!sounding || note != heldNote) return;
    filterEnv.gateOff();
    vcaEnv.gateOff();
    env3.gateOff();
}

void Voice::setController(ModSource source, float value) {
    sources.set(source, value);
}

void Voice::driftOscillators() {
    if (patchData.slop <= 0.0f) {
        for (float& d : drift) d = 0.0f;
        return;
    }
    const float reach = patchData.slop / 5.0f * slopCentsAtFull;
    for (int i = 0; i < oscCount; i++) {
        drift[i] += noise() * reach * 0.02f;
        drift[i] -= drift[i] * slopReturn;
        if (drift[i] > reach) drift[i] = reach;
        if (drift[i] < -reach) drift[i] = -reach;
    }
}

float Voice::noise() {
    noiseSeed = noiseSeed * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int>(noiseSeed >> 9)) / 4194304.0f - 1.0f;
}

float Voice::renderDigital(int which, float increment) {
    const OscPatch& p = patchData.osc[which];
    const int slot = which - 2;

    // Cross modulation reads the other digital oscillator's last sample, which
    // is what lets both modulate each other at once without either going first.
    const float other = lastDigital[slot == 0 ? 1 : 0];
    const float modulated = increment * (1.0f + other * p.fmAmount);

    float value = 0.0f;
    switch (p.mode) {
        case DigitalMode::vsShape: {
            const float phase = digital[slot].advance(modulated);
            value = waves != nullptr ? waves->sample(p.shape, phase) : 0.0f;
            break;
        }
        case DigitalMode::ppgSweep:
        case DigitalMode::ppgStepped: {
            const float phase = digital[slot].advance(modulated);
            if (ppgWaves == nullptr) break;
            value = p.mode == DigitalMode::ppgSweep
                        ? ppgWaves->sample(p.table, p.wavePosition, phase)
                        : ppgWaves->sampleStepped(p.table, p.wavePosition, phase);
            break;
        }
    }

    if (p.ringAmount > 0.0f) value = value * (1.0f - p.ringAmount) + value * other * p.ringAmount;
    return value;
}

Voice::Controls Voice::updateControls(int frames) {
    // --- gather what every source is worth this block ----------------------
    for (int i = 0; i < lfoCount; i++)
        sources.set(static_cast<ModSource>(static_cast<int>(ModSource::lfo1) + i),
                    lfo[i].advance(frames));

    float envFilter = 0.0f;
    float envAmp = 0.0f;
    float envThree = 0.0f;
    for (int n = 0; n < frames; n++) {
        envFilter = filterEnv.tick();
        envAmp = vcaEnv.tick();
        envThree = env3.tick();
    }
    sources.set(ModSource::filterEnv, envFilter);
    sources.set(ModSource::vcaEnv, envAmp);
    sources.set(ModSource::env3, envThree);
    sources.set(ModSource::externalPeak, external.peak());
    sources.set(ModSource::externalFollower, external.follower());
    sources.set(ModSource::noise, noise());

    // --- run every routing --------------------------------------------------
    matrix.clear();
    for (const ModSlot& slot : patchData.mod) matrix.apply(slot, sources);
    for (int i = 0; i < lfoCount; i++)
        matrix.apply(patchData.lfo[i].route,
                     static_cast<ModSource>(static_cast<int>(ModSource::lfo1) + i), sources);
    matrix.apply(patchData.env3Route, ModSource::env3, sources);
    for (int i = 0; i < 4; i++)
        matrix.apply(patchData.seqRoute[i], static_cast<ModSource>(static_cast<int>(ModSource::sequence1) + i), sources);

    // --- turn destinations into this block's numbers ------------------------
    driftOscillators();

    Controls c;
    for (int i = 0; i < oscCount; i++) {
        const OscPatch& p = patchData.osc[i];
        const auto freqDest = static_cast<ModDest>(static_cast<int>(ModDest::osc1Freq) + i);
        const auto levelDest = static_cast<ModDest>(static_cast<int>(ModDest::osc1Level) + i);
        const float semis = p.semitone - 36.0f + (p.fine + drift[i]) * 0.01f
                          + matrix.at(freqDest) * frequencyModOctaves * 12.0f;
        c.increment[i] = baseHz * std::exp2(semis / 12.0f) / fs;
        const float level = p.level + matrix.at(levelDest);
        c.level[i] = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
    }
    for (int i = 0; i < 2; i++) {
        const auto widthDest = static_cast<ModDest>(static_cast<int>(ModDest::osc1Width) + i);
        const float width = patchData.osc[i].pulseWidth + matrix.at(widthDest) * 0.45f;
        c.width[i] = width < 0.05f ? 0.05f : (width > 0.95f ? 0.95f : width);
    }

    const float keyTrack = (static_cast<float>(heldNote) - 60.0f) * patchData.filter.keyAmount;
    const float envToCutoff = envFilter * patchData.filter.envAmount;
    const float cutoffMod = matrix.at(ModDest::lowpassFreq);
    const float split = patchData.filter.split + matrix.at(ModDest::filterSplit);
    const float centre = patchData.filter.semitone + keyTrack
                       + (envToCutoff + cutoffMod) * frequencyModOctaves * 12.0f;
    c.cutoffLeft = semitoneToHz(centre - split * 12.0f);
    c.cutoffRight = semitoneToHz(centre + split * 12.0f);

    const float highpass = patchData.filter.highpassSemitone + matrix.at(ModDest::highpass) * 48.0f;
    c.highpassHz = highpass <= 0.0f ? 0.0f : semitoneToHz(highpass);

    const float resonance = patchData.filter.resonance + matrix.at(ModDest::resonance);
    c.resonance = resonance < 0.0f ? 0.0f : (resonance > 1.0f ? 1.0f : resonance);

    c.noise = patchData.noiseLevel + matrix.at(ModDest::noiseLevel);
    c.externalLevel = 1.0f + matrix.at(ModDest::externalLevel);
    c.vca = envAmp * patchData.vcaLevel * (1.0f + matrix.at(ModDest::vcaAmount));

    const float pan = patchData.pan + matrix.at(ModDest::pan);
    const float panned = pan < -1.0f ? -1.0f : (pan > 1.0f ? 1.0f : pan);
    c.panLeft = std::sqrt(0.5f * (1.0f - panned));
    c.panRight = std::sqrt(0.5f * (1.0f + panned));
    return c;
}

void Voice::renderBlock(float* left, float* right, const float* externalLeft,
                        const float* externalRight, int frames) {
    const bool hasInput = patchData.input.volume > 0.0f && externalLeft != nullptr;
    if (!sounding && !hasInput) {
        for (int n = 0; n < frames; n++) left[n] = right[n] = 0.0f;
        return;
    }

    vcaEnv.configure(patchData.vcaEnv);
    filterEnv.configure(patchData.filterEnv);
    env3.configure(patchData.env3);
    external.set(patchData.input.volume, patchData.input.mode, patchData.input.hack);
    distortion.set(patchData.distortion);
    outputHack.set(patchData.outputHack);

    for (int base = 0; base < frames; base += controlBlock) {
        const int n = frames - base < controlBlock ? frames - base : controlBlock;
        const Controls c = updateControls(n);

        const float loopSemitone = patchData.feedback.semitone
                                 + matrix.at(ModDest::feedbackFreq) * 12.0f;
        feedbackLeft.set(loopSemitone, patchData.feedback.amount, patchData.feedback.grunge);
        feedbackRight.set(loopSemitone, patchData.feedback.amount, patchData.feedback.grunge);
        lowpassLeft.setCoeffs(c.cutoffLeft, c.resonance, patchData.filter.poles);
        lowpassRight.setCoeffs(c.cutoffRight, c.resonance, patchData.filter.poles);
        highpassLeft.setCutoff(c.highpassHz);
        highpassRight.setCutoff(c.highpassHz);
        for (int t = 0; t < delayTapCount; t++) {
            const auto timeDest = static_cast<ModDest>(static_cast<int>(ModDest::delay1Time) + t);
            const auto levelDest = static_cast<ModDest>(static_cast<int>(ModDest::delay1Amount) + t);
            const DelayTap& tap = patchData.delay.tap[t];
            delay.setTap(t, tap.timeSeconds * (1.0f + matrix.at(timeDest)),
                         tap.level + matrix.at(levelDest));
        }
        delay.setFeedback(patchData.delay.feedbackToDelay + matrix.at(ModDest::delayFeedback1),
                          patchData.delay.feedbackToFilter + matrix.at(ModDest::delayFeedback2));

        for (int i = 0; i < n; i++) {
            const int at = base + i;

            float inLeft = 0.0f;
            float inRight = 0.0f;
            if (hasInput)
                external.process(externalLeft[at], externalRight[at], &inLeft, &inRight);
            inLeft *= c.externalLevel;
            inRight *= c.externalLevel;

            // Oscillators 1 and 3 are the left channel, 2 and 4 the right.
            // Oscillator 2 goes first because it is the sync master: when it
            // wraps it resets oscillator 1, and that has to happen before
            // oscillator 1 produces this sample rather than the next one.
            const float a2 = analog[1].render(c.increment[1], patchData.osc[1].wave, c.width[1]);
            if (patchData.osc[0].sync) analog[0].syncFrom(analog[1]);
            const float a1 = analog[0].render(c.increment[0], patchData.osc[0].wave, c.width[0]);
            const float d3 = renderDigital(2, c.increment[2]);
            const float d4 = renderDigital(3, c.increment[3]);
            lastDigital[0] = d3;
            lastDigital[1] = d4;

            const float hiss = noise() * c.noise;
            float sumLeft = a1 * c.level[0] + d3 * c.level[2] + hiss + inLeft;
            float sumRight = a2 * c.level[1] + d4 * c.level[3] + hiss + inRight;

            // The delay's second feedback path returns here, at the filter input.
            const float returned = delay.toFilterInput();
            sumLeft += returned;
            sumRight += returned;

            // The tuned loop closes around the filters, so its return joins the
            // sum and its input is taken after the highpass.
            sumLeft += feedbackLeft.process(sumLeft);
            sumRight += feedbackRight.process(sumRight);

            if (patchData.distortionPlace == DistortionPlace::beforeFilter) {
                sumLeft = distortion.process(sumLeft);
                sumRight = distortion.process(sumRight);
            }
            if (patchData.filter.highpassPlace == DistortionPlace::beforeFilter) {
                sumLeft = highpassLeft.process(sumLeft);
                sumRight = highpassRight.process(sumRight);
            }

            float filteredLeft = lowpassLeft.process(sumLeft);
            float filteredRight = lowpassRight.process(sumRight);

            // The delay is fed from here, summed to mono as the manual says.
            const float echo = delay.process((filteredLeft + filteredRight) * 0.5f);

            float outLeft = filteredLeft * c.vca * c.panLeft;
            float outRight = filteredRight * c.vca * c.panRight;
            if (patchData.filter.highpassPlace == DistortionPlace::afterAmplifier) {
                outLeft = highpassLeft.process(outLeft);
                outRight = highpassRight.process(outRight);
            }
            outLeft += echo;
            outRight += echo;

            if (patchData.distortionPlace == DistortionPlace::afterAmplifier) {
                outLeft = distortion.process(outLeft);
                outRight = distortion.process(outRight);
            }
            outLeft = outputHack.process(outLeft);
            outRight = outputHack.process(outRight);

            left[at] = clampUnit(outLeft * patchData.programVolume);
            right[at] = clampUnit(outRight * patchData.programVolume);
        }
    }

    if (vcaEnv.idle() && !hasInput) sounding = false;
}

}  // namespace evolver
