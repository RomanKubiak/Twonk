#include "Voice.hpp"
#include "Program.hpp"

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

/// @brief An oscillator level (0..1, the knob's 0 - 100 with modulation) as a gain: the
///        hardware's law, measured on one (tools/compare, 2026-11-27) - dB below level 100 at
///        each tenth. Far steeper than linear: 50 is -8.6 dB, 20 is -33.
float oscLevelGain(float level) {
    static constexpr float db[11] = {-120.0f, -52.0f, -33.0f, -18.3f, -12.3f, -8.6f, -6.1f, -4.1f, -2.4f, -1.1f, 0.0f};
    if (level <= 0.0f) return 0.0f;
    if (level >= 1.0f) return 1.0f;
    const float at = level * 10.0f;
    const int i = static_cast<int>(at);
    const float d = db[i] + (db[i + 1] - db[i]) * (at - static_cast<float>(i));
    return std::exp2(d * 0.16609640f);   // 10^(d/20)
}

/// How far a modulation of 1.0 moves an oscillator's pitch: the unit's mod slots, mod wheel and
/// pressure move it 0.496 semitones a step, 49.1 for the full 99 (measured, tools/compare).
constexpr float pitchModSemitones = 49.1f;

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
    // a gentle lowpass in the loop (the converters and the analog path): enough that one clean
    // square wins over a busy pattern, too little to dull it
    digitalSmoothing = 1.0f - std::exp(-6.2831853f * 13000.0f / fs);
    feedbackLeft.setBandLimit(5000.0f);
    feedbackRight.setBandLimit(5000.0f);
    sounding = false;
}

void Voice::setMemory(float* loopLeft, float* loopRight, int loopFrames,
                      float* delayBuffer, std::size_t delayFrames) {
    feedbackLeft.init(loopLeft, loopFrames, fs);
    feedbackRight.init(loopRight, loopFrames, fs);
    delay.init(delayBuffer, delayFrames, fs);
}

void Voice::setMemory(float* loopLeft, float* loopRight, int loopFrames,
                      std::int16_t* delayBuffer, std::size_t delayFrames) {
    feedbackLeft.init(loopLeft, loopFrames, fs);
    feedbackRight.init(loopRight, loopFrames, fs);
    delay.init(delayBuffer, delayFrames, fs);
}

void Voice::slideFrom(float oldHz, float newHz, bool legato) {
    // each oscillator with a glide starts the new note from where its pitch was and slides in
    if (oldHz <= 0.0f || newHz <= 0.0f) return;
    const float jump = 12.0f * std::log2(oldHz / newHz);
    for (int i = 0; i < oscCount; i++) {
        const OscPatch& p = patchData.osc[i];
        if (p.glide > 0.0f && (!p.glideFingered || legato)) glideSemis[i] += jump;
        else glideSemis[i] = 0.0f;
    }
}

void Voice::noteOn(std::uint8_t note, std::uint8_t vel) {
    keyless = false;
    heldNote = note;
    velocity = static_cast<float>(vel) / 127.0f;
    const float oldHz = sounding ? baseHz : 0.0f;
    baseHz = noteToHz(static_cast<float>(note));
    slideFrom(oldHz, baseHz, false);
    filterEnv.configure(patchData.filterEnv);
    vcaEnv.configure(patchData.vcaEnv);
    env3.configure(patchData.env3);
    filterEnv.gateOn(velocity);
    vcaEnv.gateOn(velocity);
    env3.gateOn(velocity);
    for (int i = 0; i < lfoCount; i++) {
        lfo[i].configure(patchData.lfo[i]);
        if (patchData.lfo[i].keySync) lfo[i].retrigger();   // key synced: from the start of its cycle
    }
    sources.set(ModSource::velocity, velocity);
    sources.set(ModSource::noteNumber, static_cast<float>(note) / 127.0f);
    sounding = true;
}

void Voice::setNote(std::uint8_t note, std::uint8_t vel) {
    keyless = false;
    heldNote = note;
    velocity = static_cast<float>(vel) / 127.0f;
    const float oldHz = baseHz;
    baseHz = noteToHz(static_cast<float>(note));
    slideFrom(oldHz, baseHz, true);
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

/// How far a voice's output may go before the guard holds it (the engine soft-limits the mix).
constexpr float voiceCeiling = 4.0f;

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
    // exponential FM (see fmDepth): the other oscillator moves this one's pitch by fmAmount octaves
    // at its full swing; a step past a whole turn folds, as the unit's digital oscillators do
    const float fm = p.fmAmount + fmExtra[slot];
    float modulated = fm > 0.0f ? increment * std::exp2(other * fm) : increment;
    if (modulated >= 1.0f) modulated -= std::floor(modulated);

    float value = 0.0f;
    switch (p.mode) {
        case DigitalMode::vsShape: {
            const float phase = digital[slot].advance(modulated);
            // Shape Mod: a sequence's step moves the waveshape on from the one set (by its 0 - 100)
            int shape = p.shape;
            if (p.shapeMod >= 1 && p.shapeMod <= 4)
                shape += static_cast<int>(std::lround(sources.at(static_cast<ModSource>(static_cast<int>(ModSource::sequence1) + p.shapeMod - 1)) * 100.0f));
            shape = shape < 0 ? 0 : (shape > 127 ? 127 : shape);
            value = waves != nullptr ? waves->sample(shape, phase) : 0.0f;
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

    // ring modulation adds the product to the oscillator rather than fading to it: on the unit the
    // level rises 1.8 dB at 100 with two sines (exactly the product added) and the fundamental stays
    if (ringK[slot] > 0.0f) value *= ringC[slot] * (1.0f + other * ringK[slot]);
    return value;
}

EnvPatch Voice::modulatedEnvelope(const EnvPatch& e, int which) const {
    const auto at = [&](ModDest first) { return matrix.at(static_cast<ModDest>(static_cast<int>(first) + which)); };
    const float a = at(ModDest::env1Attack), d = at(ModDest::env1Decay), r = at(ModDest::env1Release);
    EnvPatch m = e;
    if (a != 0.0f && e.attackStep >= 0.0f) m.attack = envelopeAttack(e.attackStep + a * 100.0f);
    if (d != 0.0f && e.decayStep >= 0.0f) m.decay = envelopeDecay(e.decayStep + d * 100.0f);
    if (r != 0.0f && e.releaseStep >= 0.0f) m.release = envelopeRelease(e.releaseStep + r * 100.0f);
    return m;
}

Voice::Controls Voice::updateControls(int frames) {
    // --- gather what every source is worth this block ----------------------
    // (a synced LFO runs at the program's tempo whether or not the sequencer does: on the unit its
    // pitch swings through the note with the sequencer stopped - tools/compare lfo_sync_pitch, run 51)
    // the matrix's LFO frequency and amount destinations add steps to the parameters - a unit is
    // some 100 (Env 3 held at +10 / +25 / +50 takes a 2.4 Hz LFO to 3.3 / 4.8 / 14 Hz and an
    // amount of 10 to about 20 / 35 / 60: env3_dests3, run 77); read from the last block's matrix,
    // since this block's is built from what the LFOs give
    for (int i = 0; i < lfoCount; i++) {
        const LfoPatch& l = patchData.lfo[i];
        lfoFreqMod[i] = matrix.at(static_cast<ModDest>(static_cast<int>(ModDest::lfo1Freq) + i));
        lfoAmountMod[i] = matrix.at(static_cast<ModDest>(static_cast<int>(ModDest::lfo1Amount) + i));
        if (!l.synced && lfoFreqMod[i] != 0.0f) {
            const float step = l.step + lfoFreqMod[i] * 100.0f;
            lfo[i].setRate(lfoHertz(static_cast<int>(std::lround(step < 0.0f ? 0.0f : (step > 150.0f ? 150.0f : step)))));
        } else if (!l.synced) {
            lfo[i].setRate(l.rateHz);
        }
        sources.set(static_cast<ModSource>(static_cast<int>(ModSource::lfo1) + i), lfo[i].advance(frames));
    }

    // the envelopes' attack, decay and release destinations (52 - 63) add to their stages' steps,
    // a unit some 100 of them, as the LFO destinations do (not measured on the unit); last block's
    // matrix, as the LFOs read it
    filterEnv.configure(modulatedEnvelope(patchData.filterEnv, 0));
    vcaEnv.configure(modulatedEnvelope(patchData.vcaEnv, 1));
    env3.configure(modulatedEnvelope(patchData.env3, 2));
    // Env 3's own amount (destination 50) and its velocity (parameter 113), from the same block:
    // both add to the amount the program sets, as Env 1's do
    FixedRoute env3Route = patchData.env3Route;
    {
        const float a = env3Route.amount;
        env3Route.amount = a + matrix.at(ModDest::env3Amount) + (a < 0.0f ? -1.0f : 1.0f) * velocity * patchData.env3.velocity;
    }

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
    // oscillators 3 and 4 as sources: their latest sample, taken each control block (the manual:
    // destinations "not able to keep up with audio mod, but it's fun anyway")
    sources.set(ModSource::osc3, lastDigital[0]);
    sources.set(ModSource::osc4, lastDigital[1]);

    // --- run every routing --------------------------------------------------
    matrix.clear();
    for (const ModSlot& slot : patchData.mod) matrix.apply(slot, sources);
    for (const ModSlot& slot : patchData.controllerRoute) matrix.apply(slot, sources);
    for (int i = 0; i < lfoCount; i++) {
        // an LFO moves its destination about half as far as an envelope or a mod slot does: a
        // triangle at amount 100 swings the pitch 21.6 semitones each way where full scale gives 43
        // (lfo_depth, run 59: 0.51), the cutoff 0.47 of Env 3's semitone a step (lfo_cutoff against
        // cutoff_mod), a reverse saw's top sits the highpass where Env 3 at the same amount does
        // (highpass_lfo_depth, run 71: 0.5)
        FixedRoute route = patchData.lfo[i].route;
        if (lfoAmountMod[i] != 0.0f) route.amount = lfoAmount(patchData.lfo[i].amountStep + lfoAmountMod[i] * 100.0f);
        route.amount *= route.destination >= ModDest::osc1Freq && route.destination <= ModDest::oscAllFreq ? 0.51f : 0.49f;
        matrix.apply(route, static_cast<ModSource>(static_cast<int>(ModSource::lfo1) + i), sources);
    }
    matrix.apply(env3Route, ModSource::env3, sources);
    for (int i = 0; i < 4; i++)
        matrix.apply(patchData.seqRoute[i], static_cast<ModSource>(static_cast<int>(ModSource::sequence1) + i), sources);

    // --- turn destinations into this block's numbers ------------------------
    driftOscillators();

    Controls c;
    // the oscillators' pitch, as the hardware has it (measured against one): the key, moved by
    // Key Off / Transpose (37 = as played), plus each oscillator's frequency in semitones - so
    // frequency 0 plays the key and 36 three octaves up. Key Off (0): no key, the frequency
    // alone as a note number.
    const int transpose = patchData.keyTranspose;
    const float bend = sources.at(ModSource::pitchBend);   // -1 .. +1, the wheel's range in semitones
    // (Master Transpose moves the key too; Key Off's fixed note it leaves where it is)
    const float keyHz = transpose == 0 || keyless ? noteToHz(0.0f) : baseHz * std::exp2((static_cast<float>(transpose - 37) + transposeSemis) / 12.0f);
    for (int i = 0; i < oscCount; i++) {
        const OscPatch& p = patchData.osc[i];
        const auto freqDest = static_cast<ModDest>(static_cast<int>(ModDest::osc1Freq) + i);
        const auto levelDest = static_cast<ModDest>(static_cast<int>(ModDest::osc1Level) + i);
        if (glideSemis[i] != 0.0f) {
            glideSemis[i] *= p.glide > 0.0f ? std::exp(-static_cast<float>(frames) / (p.glide * fs)) : 0.0f;
            if (std::fabs(glideSemis[i]) < 0.001f) glideSemis[i] = 0.0f;
        }
        const float oscKeyHz = p.keyOff ? noteToHz(0.0f) : keyHz;
        const float semis = p.semitone + glideSemis[i] + (p.fine + drift[i]) * 0.01f
                          + matrix.at(freqDest) * pitchModSemitones
                          + bend * patchData.bendRange;
        // the unit's oscillators go no higher than about 12.5 kHz: a modulation that would push
        // them past it leaves them there (mod wheel at 80 and at 99 both land on 12.3 - 12.5 kHz)
        c.increment[i] = std::fmin(oscKeyHz * std::exp2(semis / 12.0f), 12500.0f) / fs;
        c.level[i] = oscLevelGain(p.level + matrix.at(levelDest));
        // the digital oscillators reach the filter 8 dB hotter than the analog ones at the same
        // level (measured: a sine at 50 is 10 dB over a saw at 50 on the unit, 2 dB in the model)
        if (i >= 2) c.level[i] *= 2.5f;
    }
    for (int i = 0; i < 2; i++) {
        const auto widthDest = static_cast<ModDest>(static_cast<int>(ModDest::osc1Width) + i);
        // the unit's pulse thins out faster toward the ends than the steps say: shape 5 (2 %) is 9.5
        // dB under a 2 % pulse, shape 15 (12 %) 1 dB under (tools/compare pulse_dc, run 41) - the
        // width stretched 1.034 about the middle (1.037 left shape 5 2.8 dB under; 1.034 puts shapes
        // 5 - 52 within 0.6 dB, run 43), so the last 1.6 % at each end is already silent
        // (a unit of modulation moves the width 150 %: Env 3 held at +25 takes a 10 % pulse to a
        // square, +50 past it to some 85 % - env3_dests, run 74; 0.45 was a guess)
        const float width = 0.5f + (patchData.osc[i].pulseWidth + matrix.at(widthDest) * 1.5f - 0.5f) * 1.034f;
        c.width[i] = width < 0.0f ? 0.0f : (width > 1.0f ? 1.0f : width);   // the full range: 0 and 1 are silence
    }

    // measured on the hardware (tools/compare, 2026-11-27), its filter singing as a probe:
    // key tracking counts from note 0 at 1.385 semitones a note at amount 100 (25: +16.6 at C3,
    // +24.9 at C5), and each step of Filter Env Amount moves the cutoff 1.78 semitones
    // (+19.5 per 11 steps), so the full +-99 spans 176 - the whole filter and more
    const float keyTrack = (static_cast<float>(heldNote) + transposeSemis) * patchData.filter.keyAmount * 1.385f;
    // the Env 1 (filter envelope) amount destination adds to the parameter, a unit for 99 steps:
    // Env 3 held at +10 / +25 lifts the unit's singing filter 17.8 / 45.6 semitones more with its
    // envelope at full (env3_dests2, run 76)
    const float envSemitones = envFilter * (patchData.filter.envAmount + matrix.at(ModDest::env1Amount)) * 176.0f;
    // FM by modulation: a unit is some 80 steps of the FM amount (Env 3 held at +10 / +25 moves the
    // carrier as FM 8 / 20 do: env3_dests2, run 76), in the octaves fmDepth reckons
    fmExtra[0] = matrix.at(ModDest::fm4to3) * 80.0f * 0.1053f;
    fmExtra[1] = matrix.at(ModDest::fm3to4) * 80.0f * 0.1053f;
    // ... and Ring Mod by modulation the same some 80 steps a unit (Env 3 held at +25 / +50 rings
    // as 20 / 40 do: env3_dests3, run 77)
    for (int k = 0; k < 2; k++) {
        const float m = matrix.at(k == 0 ? ModDest::ring4to3 : ModDest::ring3to4);
        const float steps = patchData.osc[2 + k].ringStep + m * 80.0f;
        ringK[k] = ringProduct(steps);
        ringC[k] = ringCarrier(steps);
    }
    const float cutoffMod = matrix.at(ModDest::lowpassFreq);
    const float split = patchData.filter.split + matrix.at(ModDest::filterSplit);
    // Filter Velocity adds to the filter envelope's amount with the note's velocity, so it follows
    // the envelope: with the envelope held at full, Filter Velocity 100 lifts the cutoff about 15
    // semitones at velocity 16 and opens it from 32 up (measured) - 120 at full velocity
    const float velocitySemitones = envFilter * velocity * patchData.filterEnv.velocity * 120.0f;
    const float centre = patchData.filter.semitone + keyTrack + envSemitones + velocitySemitones
                       + cutoffMod * 100.0f;   // a semitone a step of modulation: Env 3 held on the
                                               // filter +5 / +10 / +20 / +40 moves it +4.9 / +9.9 /
                                               // +19.9 / +40.1 on the unit (cutoff_mod, run 72)
    // the hardware's cutoff steps are note numbers twelve below their value: its filter sings at
    // 208 Hz at 68, 418 at 80, 834 at 92 ... (measured on one, tools/compare 2026-11-27)
    // ... and it goes no lower than about 29 Hz: it sings 30 - 36 Hz at 20 and at 32 alike
    // Filter 1 / Filter 2 Frequency (64, 65): the left or the right lowpass alone, a semitone a
    // step as the both-sides destination (by the same reading; not measured apart)
    c.cutoffLeft = std::fmax(29.0f, semitoneToHz(centre + matrix.at(ModDest::filter1Freq) * 100.0f - 12.0f - split * 12.0f));
    c.cutoffRight = std::fmax(29.0f, semitoneToHz(centre + matrix.at(ModDest::filter2Freq) * 100.0f - 12.0f + split * 12.0f));

    // modulation moves the highpass 50 semitones a unit at first (the corner on a 131 Hz saw's
    // harmonics with Env 3 held +1 - +20 from steps 1 and 20, hp_fit.cpp, runs 86 - 87) and 70
    // by a full unit (+20 m|m|: the levels at +35 - +99 within about 1 dB, highpass_mod, run 73). Set to 0 it is out of the way and modulation does not bring it
    // in (hp_lift, run 86). Moved at all it rings more at low corners - it lifts the fundamental
    // of a 131 Hz saw 6 - 7 dB with its corner near 80 Hz, nothing by 240 - Q 0.925 + 0.2
    // (100 Hz / corner)^6.25, as a digital filter's coarse coefficients would; still, Q 0.85.
    const float highpassMod = matrix.at(ModDest::highpass);
    const float highpass = patchData.filter.highpassSemitone + highpassMod * 50.0f + highpassMod * std::fabs(highpassMod) * 20.0f;
    c.highpassHz = patchData.filter.highpassSemitone <= 0.0f ? 0.0f : semitoneToHz(highpass);
    c.highpassQ = 0.85f;
    if (c.highpassHz > 0.0f && std::fabs(highpassMod) > 1e-4f) {
        const float q = 0.925f + 0.2f * std::pow(100.0f / std::fmax(c.highpassHz, 20.0f), 6.25f);
        c.highpassQ = q > 2.0f ? 2.0f : q;
    }

    // a unit of modulation is 0.6 of the resonance's range: Env 3 held at +50 from 40 does not set
    // the unit's filter singing and lifts it as 70 would (env3_dests, run 74)
    // ... Filter 1 / Filter 2 Resonance (66, 67) the same on one side
    const float resonance = patchData.filter.resonance + matrix.at(ModDest::resonance) * 0.6f;
    const auto clampUnit = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
    c.resonanceLeft = clampUnit(resonance + matrix.at(ModDest::filter1Res) * 0.6f);
    c.resonanceRight = clampUnit(resonance + matrix.at(ModDest::filter2Res) * 0.6f);

    // Distortion (68): a unit for its 99 steps, added to the amount (not measured on the unit)
    c.distortion = clampUnit(patchData.distortion + matrix.at(ModDest::distortion));

    c.noise = patchData.noiseLevel + matrix.at(ModDest::noiseLevel);
    c.externalLevel = 1.0f + matrix.at(ModDest::externalLevel);
    // VCA Level is the amplifier's floor and the envelope opens it from there (bank 2 program 22:
    // level 100, envelope amount 0, plays on the unit)
    // ... and the VCA destination adds to that floor, never below nothing, through a curve: 0.31 x
    // m^1.33 for a modulation m (an LFO square at amount 25 / 50 / 100 with the envelope out of the
    // way plays at -38 / -30 / -22 dB, a triangle's upper half at -36, and with the envelope full
    // nothing moves: tools/compare lfo_vca, lfo_vca_shape, runs 54 - 59)
    const float vcaMod = matrix.at(ModDest::vcaAmount);
    // (0.80 with the LFOs' half scale: 0.31 as first fitted to the LFO at full scale)
    // (Amp Env Velocity, 89, adds to the envelope's amount with the note's velocity as Filter
    // Velocity does to Env 1's - by the same reading; not measured on the unit's amplifier)
    const float vca = patchData.vcaBase + (vcaMod > 0.0f ? 0.80f * std::pow(vcaMod, 1.33f) : 0.0f)
                    + envAmp * (patchData.vcaLevel + matrix.at(ModDest::env2Amount)   // Env 2 amount, as Env 1's
                                + velocity * patchData.vcaEnv.velocity);
    c.vca = vca < 0.0f ? 0.0f : (vca > 1.0f ? 1.0f : vca);

    // Output Pan: each channel placed between the outputs with a linear law (mono is -6 dB a
    // side), the left channel this far to the right for St1 .. rs1 and the right channel the
    // mirror; pan modulation slides both the same way, positive to the left, clipping at the
    // ends without narrowing (tools/compare pan_out, pan_mod, run 85). The tuned loop is taken
    // after this, so the setting decides what feeds back where, as the manual says.
    static constexpr float toRight[7] = {0.0f, 0.30f, 0.40f, 0.50f, 0.60f, 0.70f, 1.0f};
    const float base = toRight[patchData.outputPan < 0 ? 0 : (patchData.outputPan > 6 ? 6 : patchData.outputPan)];
    // the slide against the modulation: 0.76 of it up to 0.525 (amount 66 at velocity 100: a
    // fifth of the way for 33, two fifths for 66), steeper beyond (0.78 of the way at 99)
    const float panMod = matrix.at(ModDest::pan), panSize = std::fabs(panMod);
    const float slideSize = panSize <= 0.525f ? 0.76f * panSize : 0.40f + 1.45f * (panSize - 0.525f);
    const float slide = patchData.pan + (panMod > 0.0f ? -slideSize : slideSize);   // pan: -1 hard left
    const auto place = [](float at, float& toLeft, float& toRight_) {
        const float p = at < 0.0f ? 0.0f : (at > 1.0f ? 1.0f : at);
        toLeft = 1.0f - p;
        toRight_ = p;
    };
    place(base + slide, c.panLeft, c.leftToRight);
    place(1.0f - base + slide, c.rightToLeft, c.panRight);
    return c;
}

void Voice::renderBlock(float* left, float* right, const float* externalLeft,
                        const float* externalRight, int frames) {
    const bool hasInput = patchData.input.volume > 0.0f && externalLeft != nullptr;
    if (patchData.vcaBase > 0.0f) sounding = true;   // a drone sounds with no note at all
    if (!sounding && !hasInput) {
        for (int n = 0; n < frames; n++) left[n] = right[n] = 0.0f;
        return;
    }

    // (the envelopes are configured every control block, with their time modulation, and the
    // distortion whenever its modulated amount moves)
    external.set(patchData.input.volume, patchData.input.mode, patchData.input.hack);
    outputHack.set(patchData.outputHack);

    for (int base = 0; base < frames; base += controlBlock) {
        const int n = frames - base < controlBlock ? frames - base : controlBlock;
        const Controls c = updateControls(n);

        const float loopSemitone = patchData.feedback.semitone
                                 + matrix.at(ModDest::feedbackFreq) * 50.0f;   // half a semitone a step:
                                 // Env 3 held at +10 / +25 / +50 moves the unit's loop +5 / +12.6 /
                                 // +25.3 semitones (env3_dests, run 74); 12 was a guess
        // (Feedback Amount by modulation, a unit for its 100 steps: Env 3 held at +25 from 40 sets
        // the unit's loop singing - env3_dests3, run 77)
        const float loopAmount = std::fmax(0.0f, std::fmin(1.0f, patchData.feedback.amount + matrix.at(ModDest::feedbackFilterAmount)));
        feedbackLeft.set(loopSemitone, loopAmount, patchData.feedback.grunge);
        feedbackRight.set(loopSemitone, loopAmount, patchData.feedback.grunge);
        lowpassLeft.setCoeffs(c.cutoffLeft, c.resonanceLeft, patchData.filter.poles);
        lowpassRight.setCoeffs(c.cutoffRight, c.resonanceRight, patchData.filter.poles);
        if (c.distortion != distortionSet) {
            distortion.set(c.distortion);
            distortionSet = c.distortion;
        }
        highpassLeft.setCutoff(c.highpassHz, c.highpassQ);
        highpassRight.setCutoff(c.highpassHz, c.highpassQ);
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
            // the digital oscillators reach the analog section through the unit's DAC and its
            // smoothing: the same waveshapes measure 10 - 19 % darker there (spectral centroid) than
            // straight from the table, so a gentle lowpass (one pole, 13 kHz: 10 kHz overshot to 5 % dark)
            smooth3 += digitalSmoothing * (renderDigital(2, c.increment[2]) - smooth3);
            smooth4 += digitalSmoothing * (renderDigital(3, c.increment[3]) - smooth4);
            const float d3 = smooth3;
            const float d4 = smooth4;
            lastDigital[0] = d3;
            lastDigital[1] = d4;

            // the noise reaches the filter 5.5 dB hotter than the model had it and through the same DAC
            // smoothing as the digital oscillators (measured: level and centroid)
            smoothNoise += digitalSmoothing * (noise() * c.noise * 1.9f - smoothNoise);
            const float hiss = smoothNoise;
            // i00 - i99: the distortion before the filter reaches the external input alone (the
            // manual; and the unit measures no change on its oscillators there)
            const bool inputDistortion = patchData.distortionPlace == DistortionPlace::beforeFilter;
            // ... and so does the highpass at i00 - i99
            const bool inputHighpass = patchData.filter.highpassPlace == DistortionPlace::beforeFilter;
            float inL = inputDistortion ? distortion.process(inLeft) : inLeft;
            float inR = inputDistortion ? distortion.process(inRight) : inRight;
            if (inputHighpass) inL = highpassLeft.process(inL), inR = highpassRight.process(inR);
            float sumLeft = a1 * c.level[0] + d3 * c.level[2] + hiss + inL;
            float sumRight = a2 * c.level[1] + d4 * c.level[3] + hiss + inR;

            // The delay's second feedback path returns here, at the filter input.
            const float returned = delay.toFilterInput();
            sumLeft += returned;
            sumRight += returned;

            // The tuned loop closes around the filters: taken at the voice's output (after the
            // amplifier and the pan - the manual: Output Pan changes what feeds back where),
            // delayed to its pitch and returned here, at the filter input. One sample late,
            // which the loop's own delay absorbs.
            sumLeft += feedbackLeft.process(loopTapLeft);
            sumRight += feedbackRight.process(loopTapRight);


            // Filter Audio Mod: the analog oscillators move the cutoffs at audio rate, osc 1 the left
            // and osc 2 the right (the manual). Against the hardware (tools/compare audio_mod2, run 84:
            // 131 Hz saws, cutoff 60 and 90): a full amount brightens by 35 - 40 Hz of centroid and
            // loses 3.5 - 4.5 dB at either cutoff. The cutoff falls as the oscillator rises, 1.4
            // octaves for its full swing, and the level loss is flat (the same at both cutoffs, which
            // a cutoff offset is not),
            // growing as the square of the amount: x(1 - 0.34 amount^2).
            float filteredLeft, filteredRight;
            if (patchData.audioMod > 0.0f) {
                const float depth = -1.4f * patchData.audioMod, keep = 1.0f - 0.34f * patchData.audioMod * patchData.audioMod;
                filteredLeft = keep * lowpassLeft.process(sumLeft, a1 * depth);
                filteredRight = keep * lowpassRight.process(sumRight, a2 * depth);
            } else {
                filteredLeft = lowpassLeft.process(sumLeft);
                filteredRight = lowpassRight.process(sumRight);
            }

            float outLeft = (filteredLeft * c.panLeft + filteredRight * c.rightToLeft) * c.vca;
            float outRight = (filteredLeft * c.leftToRight + filteredRight * c.panRight) * c.vca;
            if (patchData.filter.highpassPlace == DistortionPlace::afterAmplifier) {
                outLeft = highpassLeft.process(outLeft);
                outRight = highpassRight.process(outRight);
            }
            loopTapLeft = outLeft;
            loopTapRight = outRight;

            // the manual's order: filter, amplifier, distortion, then the delay - fed from here,
            // summed to mono, so it echoes only what the amplifier let through
            if (patchData.distortionPlace == DistortionPlace::afterAmplifier) {
                outLeft = distortion.process(outLeft);
                outRight = distortion.process(outRight);
            }
            const float echo = delay.process((outLeft + outRight) * 0.5f);
            tailPeak = std::fmax(tailPeak, std::fabs(echo));
            outLeft += echo;
            outRight += echo;
            outLeft = outputHack.process(outLeft);
            outRight = outputHack.process(outRight);

            // only a guard against a runaway: the engine scales the voices by 0.4 and soft-limits the
            // mix, so a clip at +-1 here clipped peaks the unit passes (a full digital sine with its
            // ring product rose 0.7 dB instead of the unit's 1.8: tools/compare ring43)
            const float vl = outLeft * patchData.programVolume, vr = outRight * patchData.programVolume;
            left[at] = vl < -voiceCeiling ? -voiceCeiling : (vl > voiceCeiling ? voiceCeiling : vl);
            right[at] = vr < -voiceCeiling ? -voiceCeiling : (vr > voiceCeiling ? voiceCeiling : vr);
        }
    }

    // the note is over when the amplifier has closed and the echoes have died away: a second and
    // a bit of silence from the delay (its longest tap is a second) after the last of them
    if (vcaEnv.idle() && !hasInput && patchData.vcaBase <= 0.0f) {
        bool echoing = false;   // a delay tap up: wait for its echoes, else the note is simply over
        for (int t = 0; t < delayTapCount; t++) echoing = echoing || patchData.delay.tap[t].level > 0.0f;
        quietSamples = tailPeak > 1e-5f ? 0 : quietSamples + frames;
        if (!echoing || quietSamples > static_cast<int>(fs * 1.2f)) sounding = false;
    } else {
        quietSamples = 0;
    }
    tailPeak = 0.0f;
}

}  // namespace evolver
