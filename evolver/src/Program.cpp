#include "Program.hpp"

#include "ProgramSpec.hpp"

#include <cmath>

namespace evolver {

namespace {

float unit(int v, int max) { return static_cast<float>(v) / static_cast<float>(max); }
float bipolar(int v) { return static_cast<float>(v - 99) / 99.0f; }   ///< 0 - 198 to -1 .. +1

ModDest destination(int v) {
    return v >= 0 && v < static_cast<int>(ModDest::count) ? static_cast<ModDest>(v) : ModDest::none;
}

ModSource source(int v) {
    return v >= 0 && v < static_cast<int>(ModSource::count) ? static_cast<ModSource>(v) : ModSource::none;
}

/// @brief Delay tap time in seconds: 0 - 150 free over a second; the synced values
///        (151 - 166) as a fraction of a second until the sequencer clock reaches here.
float delaySeconds(int v) {
    if (v <= 150) return static_cast<float>(v) / 150.0f;
    return static_cast<float>(v - 150) / 16.0f;
}

void oscillator(Patch& p, int osc, int field, int v) {
    OscPatch& o = p.osc[osc];
    switch (field) {
        case 0: o.semitone = static_cast<float>(v); break;
        case 1: o.fine = static_cast<float>(v - 50); break;
        case 2:
            if (osc < 2) {   // analog: three named waves, then the pulse widths
                if (v < 3) o.wave = static_cast<AnalogWave>(v);
                else {
                    o.wave = AnalogWave::pulse;
                    const float w = static_cast<float>(v - 3) / 99.0f;
                    o.pulseWidth = w < 0.01f ? 0.01f : (w > 0.99f ? 0.99f : w);
                }
            } else {
                o.shape = static_cast<std::uint8_t>(v);
                o.mode = DigitalMode::vsShape;
            }
            break;
        default: o.level = unit(v, 100); break;
    }
}

void envelope(EnvPatch& e, int stage, int v) {
    switch (stage) {
        case 0: e.attack = envelopeSeconds(v); break;
        case 1: e.decay = envelopeSeconds(v); break;
        case 2: e.sustain = unit(v, 100); break;
        default: e.release = envelopeSeconds(v); break;
    }
}

void lfo(LfoPatch& l, int field, int v) {
    switch (field) {
        case 0:
            l.synced = v > 150;
            if (!l.synced) l.rateHz = lfoHertz(v);
            break;
        case 1: l.wave = static_cast<LfoWave>(v > 4 ? 4 : v); break;
        case 2: l.route.amount = unit(v > 100 ? v - 100 : v, 100); break;   // over 100: the same, key synced
        default: l.route.destination = destination(v); break;
    }
}

}  // namespace

float envelopeSeconds(int value) {
    return 0.001f * std::pow(10000.0f, static_cast<float>(value) / 110.0f);
}

float lfoHertz(int value) {
    return 0.05f * std::pow(2.0f, static_cast<float>(value) / 16.0f);   // 0.05 Hz .. about 33 Hz
}

void applyProgramParam(Patch& p, int number, int value) {
    if (number < 0 || number >= spec::paramCount) return;
    const spec::Param& info = spec::params[number];
    const int v = value < info.min ? info.min : (value > info.max ? info.max : value);
    if (number < 16) { oscillator(p, number / 4, number % 4, v); return; }
    switch (number) {
        case 16: p.filter.semitone = static_cast<float>(v); break;
        case 17: p.filter.envAmount = bipolar(v); break;
        case 18: case 19: case 20: case 21: envelope(p.filterEnv, number - 18, v); break;
        case 22: p.filter.resonance = unit(v, 100); break;
        case 23: p.filter.keyAmount = unit(v, 100); break;
        case 24: break;   // VCA level: the drone level, which this voice's amplifier does not have yet
        case 25: p.vcaLevel = unit(v, 100); break;
        case 26: case 27: case 28: case 29: envelope(p.vcaEnv, number - 26, v); break;
        case 30: p.outputPan = v > 6 ? 6 : v; break;   // St1 St2 St3 mono rs3 rs2 rs1
        case 31: p.programVolume = unit(v, 100); break;
        case 32: p.feedback.semitone = static_cast<float>(v); break;
        case 33: p.feedback.amount = unit(v, 100); break;
        case 34: p.feedback.grunge = v != 0; break;
        case 35: p.delay.tap[0].timeSeconds = delaySeconds(v); break;
        case 36: p.delay.tap[0].level = unit(v, 100); break;
        case 37: p.delay.feedbackToDelay = unit(v, 100); break;
        case 38: p.delay.feedbackToFilter = unit(v, 100); break;
        case 39: p.outputHack = v; break;
        case 40: case 41: case 42: case 43: lfo(p.lfo[0], number - 40, v); break;
        case 44: case 45: case 46: case 47: lfo(p.lfo[1], number - 44, v); break;
        case 48: p.env3.amount = bipolar(v); p.env3Route.amount = bipolar(v); break;
        case 49: p.env3Route.destination = destination(v); break;
        case 50: case 51: case 52: case 53: envelope(p.env3, number - 50, v); break;
        case 55: p.keyTranspose = v > 73 ? 73 : v; break;
        case 56: case 57: case 58: case 59: {   // Seq 1 - 4 Destination
            FixedRoute& r = p.seqRoute[number - 56];
            r.destination = destination(v);   // 69 - 75 (tempo, MIDI out) are not modelled: none
            // on an oscillator's frequency a step is a semitone, as on the hardware (the matrix
            // reads frequency in units of four octaves, and a step's value comes in as v / 100)
            const bool pitch = r.destination >= ModDest::osc1Freq && r.destination <= ModDest::oscAllFreq;
            r.amount = pitch ? 100.0f / 48.0f : 1.0f;
            break;
        }
        case 60: p.noiseLevel = unit(v, 100); break;
        case 61: p.input.volume = unit(v, 100); break;
        case 62: p.input.mode = static_cast<InputMode>(v > 2 ? 0 : v); break;   // 3 (left audio, right control) not modelled
        case 63: p.input.hack = v; break;
        case 64: p.osc[0].glide = unit(v > 100 ? 100 : v, 100); break;
        case 65: p.osc[0].sync = v != 0; break;
        case 68: p.osc[1].glide = unit(v > 100 ? 100 : v, 100); break;
        case 69: p.slop = static_cast<float>(v); break;
        case 72: p.osc[2].glide = unit(v > 100 ? 100 : v, 100); break;
        case 73: p.osc[2].fmAmount = unit(v, 100); break;
        case 75: p.osc[2].ringAmount = unit(v, 100); break;
        case 76: p.osc[3].glide = unit(v > 100 ? 100 : v, 100); break;
        case 77: p.osc[3].fmAmount = unit(v, 100); break;
        case 79: p.osc[3].ringAmount = unit(v, 100); break;
        case 80: p.filter.poles = v ? FilterPoles::twentyFourDb : FilterPoles::twelveDb; break;
        case 81: p.filterEnv.velocity = unit(v, 100); break;
        case 83: p.filter.split = unit(v, 100); break;
        case 84:   // 0 - 99 after the amplifier, 100 - 199 on the input
            p.filter.highpassPlace = v >= 100 ? DistortionPlace::beforeFilter : DistortionPlace::afterAmplifier;
            p.filter.highpassSemitone = static_cast<float>(v % 100) * 1.64f;
            break;
        case 89: p.vcaEnv.velocity = unit(v, 100); break;
        case 99: p.delay.tap[1].timeSeconds = delaySeconds(v); break;
        case 100: p.delay.tap[1].level = unit(v, 100); break;
        case 101: p.delay.tap[2].timeSeconds = delaySeconds(v); break;
        case 102: p.delay.tap[2].level = unit(v, 100); break;
        case 103:   // 0 - 99 after the amplifier, 100 - 199 on the input
            p.distortionPlace = v >= 100 ? DistortionPlace::beforeFilter : DistortionPlace::afterAmplifier;
            p.distortion = static_cast<float>(v % 100) / 99.0f;
            break;
        case 104: case 105: case 106: case 107: lfo(p.lfo[2], number - 104, v); break;
        case 108: case 109: case 110: case 111: lfo(p.lfo[3], number - 108, v); break;
        case 112: p.env3.delay = envelopeSeconds(v) - 0.001f; break;
        case 113: p.env3.velocity = unit(v, 100); break;
        default: break;
    }
    // the four general slots: source, amount, destination at 85, 90, 93, 96
    static constexpr int slotBase[4] = {85, 90, 93, 96};
    for (int s = 0; s < 4; s++) {
        if (number == slotBase[s]) p.mod[s].source = source(v);
        else if (number == slotBase[s] + 1) p.mod[s].amount = bipolar(v);
        else if (number == slotBase[s] + 2) p.mod[s].destination = destination(v);
    }
}

}  // namespace evolver
