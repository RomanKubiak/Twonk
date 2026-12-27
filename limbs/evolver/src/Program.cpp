#include "Program.hpp"

#include "ProgramSpec.hpp"

#include <cmath>
#include <cstdlib>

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
    if (v > 150) return static_cast<float>(v - 150) / 16.0f;
    // the manual: steps 22 - 94 are tuned semitones, a period of C7 (2093 Hz) down to C1 (32.7 Hz);
    // under 22 the times below that; above 94 as the unit measures (tools/compare, 2026-11-27):
    // about 40 ms at 102, then some 20.7 ms a step to 985 ms at 150
    if (v <= 22) return static_cast<float>(v) / 22.0f / 2093.0f;
    if (v <= 94) return 1.0f / (440.0f * std::exp2((static_cast<float>(118 - v) - 69.0f) / 12.0f));
    static constexpr float at[10] = {94, 102, 108, 114, 120, 126, 132, 138, 144, 150};
    static constexpr float ms[10] = {30.6f, 40, 105, 235, 355, 490, 610, 730, 860, 985};
    int i = 0;
    while (i < 8 && static_cast<float>(v) > at[i + 1]) i++;
    const float t = (static_cast<float>(v) - at[i]) / (at[i + 1] - at[i]);
    return 0.001f * (ms[i] + (ms[i + 1] - ms[i]) * t);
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
                    o.pulseWidth = w;   // 3 is 0 %, 102 is 100 %: both silent on the unit
                }
            } else {
                o.shape = static_cast<std::uint8_t>(v);
                o.mode = DigitalMode::vsShape;
            }
            break;
        default: o.level = unit(v, 100); break;
    }
}

/// The envelope stages as the hardware times them (tools/compare, 2026-11-27, its VCA envelope),
/// ms at 0, 10 ... 110: attack from 10 to 90 % of the peak; decay (to sustain 0) and release
/// from their start down 20 dB. The release is about four times the decay at the same value.
/// 100 and 110 are extrapolated (the notes measured were too short for them).
const float attackMs[12] = {5, 10, 25, 55, 110, 225, 415, 735, 1385, 2250, 3700, 6000};
const float decayMs[12] = {5, 15, 35, 75, 135, 200, 315, 435, 665, 1335, 2500, 4500};
const float releaseMs[12] = {3, 30, 125, 290, 530, 765, 1250, 1705, 2620, 4300, 7000, 11000};

/// @brief Seconds for a stage value 0 - 110 from its table, geometric between the tenths.
float envelopeStage(const float* ms, float value) {
    const float v = value < 0.0f ? 0.0f : (value > 110.0f ? 110.0f : value);
    const int i = static_cast<int>(v / 10.0f) >= 11 ? 10 : static_cast<int>(v / 10.0f);
    const float t = (v - static_cast<float>(i * 10)) / 10.0f;
    return 0.001f * ms[i] * std::pow(ms[i + 1] / ms[i], t);
}

/// @brief FM depth for a 0 - 100 amount, in octaves the modulator's full swing moves the carrier.
///        The unit's FM is exponential - a pitch modulation at audio rate: its carrier climbs as
///        the amount rises (1048 Hz to 1083 / 1195 / 1693 / 2759 at 5 / 10 / 20 / 30 with a sine
///        modulator, the sidebands about the moved carrier), which is f x I0(0.073 x amount), the
///        mean of f x exp(0.073 x amount x sin): 0.1053 octaves a step (tools/compare fm43, run 26).
///        Above 30 the swing runs past Nyquist and the unit's spectrum folds down, as here.
float fmDepth(int v) {
    return 0.1053f * static_cast<float>(v);
}

void ring(OscPatch& o, int v) {
    o.ringStep = static_cast<float>(v < 0 ? 0 : (v > 100 ? 100 : v));
    o.ringAmount = ringProduct(o.ringStep);
    o.ringCarrier = ringCarrier(o.ringStep);
}

/// @brief An oscillator's Glide: 0 - 100 the time, 101 - 199 the same fingered (legato only),
///        200 the oscillator off the keys. The time as the unit measures it (tools/compare,
///        2026-11-27): ms for 90 % of an octave at 0, 10 ... 100 - nearly nothing until 70,
///        then steeply longer (1.4 s at 100).
void glide(OscPatch& o, int v) {
    static constexpr float t90ms[11] = {0, 20, 20, 25, 25, 35, 40, 50, 70, 135, 1525};
    o.keyOff = v >= 200;
    o.glideFingered = v > 100 && v < 200;
    const int g = v >= 200 ? 0 : (v > 100 ? v - 100 : v);
    const int i = g / 10 >= 10 ? 9 : g / 10;
    const float t = static_cast<float>(g - i * 10) / 10.0f;
    const float ms = t90ms[i] + (t90ms[i + 1] - t90ms[i]) * t;
    o.glide = ms * 0.001f / 2.3026f;   // 90 % of the way is 2.3 time constants
}

void envelope(EnvPatch& e, int stage, int v) {
    const float s = static_cast<float>(v);
    switch (stage) {
        case 0: e.attack = envelopeAttack(s); e.attackStep = s; break;
        case 1: e.decay = envelopeDecay(s); e.decayStep = s; break;
        case 2: e.sustain = unit(v, 100); break;
        default: e.release = envelopeRelease(s); e.releaseStep = s; break;
    }
}

/// @brief A synced LFO's rate from the program's tempo and clock divide: a step is the divide's
///        MIDI ticks (24 a beat) at the tempo; 151 - 155 are a cycle every 32 / 16 / 8 / 4 / 2
///        steps, 156 - 160 one, two, four, eight, sixteen cycles a step. (Swing values: the
///        average step.) Before this a synced LFO kept whatever rate it last had.
void syncLfo(LfoPatch& l, int tempo, int divide) {
    if (!l.synced) return;
    static constexpr float ticks[13] = {48, 24, 12, 12, 12, 8, 6, 6, 6, 4, 3, 2, 1};
    const float stepSeconds = ticks[divide < 0 ? 0 : (divide > 12 ? 12 : divide)] * 60.0f / (24.0f * static_cast<float>(tempo));
    l.rateHz = l.cyclesPerStep / stepSeconds;
}

/// @brief A synced delay tap's time from the program's tempo and clock divide, in its steps as
///        the unit measures them (tools/compare delay_sync, run 80, tempo 120 in sixteenths): 156 -
///        160 two, one, a half, a quarter, an eighth of a step and 151 - 155 four (the longest the
///        line holds), 161 - 166 the dotted half as long again - six, six, three, one and a half,
///        three quarters, three eighths. Every time read some 10 % long against tempo 120's 125 ms
///        step (555 ms for four, 275 for two), so the step is taken as 1.1 of the tempo's.
void syncDelay(DelayTap& t, int tempo, int divide) {
    if (t.syncSetting <= 150) return;
    static constexpr float steps[16] = {4, 4, 4, 4, 4, 2, 1, 0.5f, 0.25f, 0.125f, 6, 6, 3, 1.5f, 0.75f, 0.375f};
    static constexpr float ticks[13] = {48, 24, 12, 12, 12, 8, 6, 6, 6, 4, 3, 2, 1};
    const float stepSeconds = 1.1f * ticks[divide < 0 ? 0 : (divide > 12 ? 12 : divide)] * 60.0f / (24.0f * static_cast<float>(tempo));
    const int i = (t.syncSetting > 166 ? 166 : t.syncSetting) - 151;
    t.timeSeconds = std::fmin(steps[i] * stepSeconds, 1.0f);
}

void lfo(LfoPatch& l, int field, int v) {
    switch (field) {
        case 0:
            l.synced = v > 150;
            if (!l.synced) l.rateHz = lfoHertz(v), l.step = static_cast<float>(v);
            else l.cyclesPerStep = std::exp2(static_cast<float>((v > 160 ? 160 : v) - 156));   // 151: 1/32 ... 160: 16
            break;
        case 1: l.wave = static_cast<LfoWave>(v > 4 ? 4 : v); break;
        case 2: {   // over 100: the same, key synced
            // the unit's amount is gentle at the bottom - squared below 20 (5 moves the pitch 0.3
            // semitones, 10 moves it 1.3, from 20 up it is proportional): measured, tools/compare
            l.keySync = v > 100;
            const float a = static_cast<float>(v > 100 ? v - 100 : v);
            l.amountStep = a;
            l.route.amount = lfoAmount(a);
            break;
        }
        default: l.route.destination = destination(v); break;
    }
}

}  // namespace

float ringProduct(float steps) {
    // Ring Mod 0 - 100 as the unit measures it (tools/compare ring43, run 45: two sines, the
    // sidebands against the carrier): the product comes in 2.25 times faster than the plain
    // proportion up to 50 and levels off (-19 / -11 / -5.5 / -4 / -3.5 dB at 10 / 25 / 50 / 75 / 100)
    static constexpr float at[6] = {0, 10, 25, 50, 75, 100};
    static constexpr float k[6] = {0.0f, 0.2f, 0.5f, 0.94f, 1.12f, 1.19f};   // run 46: the fit read 1 dB strong, x 0.89
    const float a = steps < 0.0f ? 0.0f : (steps > 100.0f ? 100.0f : steps);
    int i = 0;
    while (i < 4 && a > at[i + 1]) i++;
    return k[i] + (k[i + 1] - k[i]) * (a - at[i]) / (at[i + 1] - at[i]);
}

float ringCarrier(float steps) {
    // the oscillator itself drops 0.08 x amount under ring modulation (its level rises 1.8 dB at 100)
    const float a = steps < 0.0f ? 0.0f : (steps > 100.0f ? 100.0f : steps);
    return 1.0f - 0.08f * a / 100.0f;
}

float lfoAmount(float steps) {
    // the unit's amount is gentle at the bottom - squared below 20 (5 moves the pitch 0.3
    // semitones, 10 moves it 1.3, from 20 up it is proportional): measured, tools/compare
    const float a = steps < 0.0f ? 0.0f : (steps > 100.0f ? 100.0f : steps);
    return (a < 20.0f ? a * a / 20.0f : a) / 100.0f;
}

float envelopeAttack(float step) { return envelopeStage(attackMs, step) / 0.8f; }      // ramp: 10 - 90 % is 0.8 of it
float envelopeDecay(float step) { return envelopeStage(decayMs, step) / 2.3026f; }     // time constant: -20 dB is 2.3 of them
float envelopeRelease(float step) { return envelopeStage(releaseMs, step) / 2.3026f; }

float envelopeSeconds(int value) {
    return 0.001f * std::pow(10000.0f, static_cast<float>(value) / 110.0f);
}


float lfoHertz(int value) {
    // the manual: 0 is a thirty-second cycle, 90 is 8 Hz (MIDI note 0), and from there the steps are
    // semitones up to 261 Hz (middle C) at 150 - which the unit bears out from 90 up. Below 90 it
    // is not evenly in octaves as the manual has it but much quicker through the middle, as the
    // vibrato on the unit measures (tools/compare lfo_hz + lfo_track.py, run 58): 0.9 Hz at 30
    // where the octaves gave 0.21, 2.4 at 50 for 0.71. Geometric between the measured points.
    const float v = static_cast<float>(value < 0 ? 0 : (value > 150 ? 150 : value));
    if (v >= 90.0f) return 8.1758f * std::exp2((v - 90.0f) / 12.0f);
    static constexpr float at[11] = {0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90};
    static constexpr float hz[11] = {1.0f / 30.0f, 0.08f, 0.13f, 0.40f, 0.90f, 1.52f, 2.38f, 3.45f, 4.40f, 5.88f, 8.1758f};
    int i = 0;
    while (i < 9 && v > at[i + 1]) i++;
    const float t = (v - at[i]) / (at[i + 1] - at[i]);
    return hz[i] * std::pow(hz[i + 1] / hz[i], t);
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
        case 24: p.vcaBase = unit(v, 100); break;   // VCA Level: the amplifier's floor - up, the voice drones
        case 25: p.vcaLevel = unit(v, 100); break;
        case 26: case 27: case 28: case 29: envelope(p.vcaEnv, number - 26, v); break;
        case 30: p.outputPan = v > 6 ? 6 : v; break;   // St1 St2 St3 mono rs3 rs2 rs1
        case 31: p.programVolume = unit(v, 100); break;
        case 32: p.feedback.semitone = static_cast<float>(v); break;
        case 33: p.feedback.amount = unit(v, 100); break;
        case 34: p.feedback.grunge = v != 0; break;
        case 35: p.delay.tap[0].timeSeconds = delaySeconds(v); p.delay.tap[0].syncSetting = v > 150 ? v : 0; break;
        case 36: p.delay.tap[0].level = unit(v, 100); break;
        case 37: p.delay.feedbackToDelay = unit(v, 100); break;
        // Feedback 2 returns to the filter at under half the level Feedback 1 writes back: with the
        // amplifier held open and one tap at 100, the unit's loop only just sustains at Feedback 1
        // 57 + Feedback 2 100 and not at all with Feedback 1 0 (tools/compare fb_open, run 29) -
        // so 0.57 + g x 1.0 ~ 1, g ~ 0.43 (at full scale the model's loop sustained at 57 + 43)
        case 38: p.delay.feedbackToFilter = unit(v, 100) * 0.43f; break;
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
            // on an oscillator's frequency a step is half a semitone, as on the hardware (steps 6
            // apart are 3 semitones apart, tools/compare/evo_trigger.py); the matrix reads pitch
            // in units of 49.1 semitones, and a step's value comes in as v / 100
            const bool pitch = r.destination >= ModDest::osc1Freq && r.destination <= ModDest::oscAllFreq;
            r.amount = pitch ? 50.0f / 49.1f : 1.0f;
            break;
        }
        case 60: p.noiseLevel = unit(v, 100); break;
        case 61: p.input.volume = unit(v, 100); break;
        case 62: p.input.mode = static_cast<InputMode>(v > 2 ? 0 : v); break;   // 3 (left audio, right control) not modelled
        case 63: p.input.hack = v; break;
        case 64: glide(p.osc[0], v); break;
        case 65: p.osc[0].sync = v != 0; break;
        case 68: glide(p.osc[1], v); break;
        case 69: p.slop = static_cast<float>(v); break;
        case 72: glide(p.osc[2], v); break;
        case 73: p.osc[2].fmAmount = fmDepth(v); break;
        case 75: ring(p.osc[2], v); break;
        case 76: glide(p.osc[3], v); break;
        case 77: p.osc[3].fmAmount = fmDepth(v); break;
        case 79: ring(p.osc[3], v); break;
        case 80: p.filter.poles = v ? FilterPoles::twentyFourDb : FilterPoles::twelveDb; break;
        case 81: p.filterEnv.velocity = unit(v, 100); break;
        case 83: p.filter.split = unit(v, 100); break;
        case 84: {   // o00 - o99 after the amplifier; i00 - i99 (100 - 199) on the external input only
            p.filter.highpassPlace = v >= 100 ? DistortionPlace::beforeFilter : DistortionPlace::afterAmplifier;
            // 0 is out of the way; then step s puts the four-pole corner (two Q 0.85 sections) on
            // note 38 + s, a semitone a step from D2 (fitted to the harmonics of a 131 Hz saw at
            // steps 1 - 20, tools/compare hp_fit.cpp, runs 86 - 87)
            const int s = v % 100;
            p.filter.highpassSemitone = s == 0 ? 0.0f : 38.0f + static_cast<float>(s);
            break;
        }
        case 89: p.vcaEnv.velocity = unit(v, 100); break;
        case 99: p.delay.tap[1].timeSeconds = delaySeconds(v); p.delay.tap[1].syncSetting = v > 150 ? v : 0; break;
        case 100: p.delay.tap[1].level = unit(v, 100); break;
        case 101: p.delay.tap[2].timeSeconds = delaySeconds(v); p.delay.tap[2].syncSetting = v > 150 ? v : 0; break;
        case 102: p.delay.tap[2].level = unit(v, 100); break;
        case 103:   // 0 - 99 after the amplifier, 100 - 199 on the input
            p.distortionPlace = v >= 100 ? DistortionPlace::beforeFilter : DistortionPlace::afterAmplifier;
            p.distortion = static_cast<float>(v % 100) / 99.0f;
            break;
        case 104: case 105: case 106: case 107: lfo(p.lfo[2], number - 104, v); break;
        case 108: case 109: case 110: case 111: lfo(p.lfo[3], number - 108, v); break;
        case 112: p.env3.delay = envelopeSeconds(v) - 0.001f; break;
        case 113: p.env3.velocity = unit(v, 100); break;
        case 70: p.bendRange = static_cast<float>(v); break;
        case 74: p.osc[2].shapeMod = v; break;
        case 78: p.osc[3].shapeMod = v; break;
        case 82: p.audioMod = unit(v, 100); break;
        case 88: p.filterEnv.linear = p.vcaEnv.linear = p.env3.linear = v != 0; break;
        case 66: p.tempo = v < 30 ? 30 : v; break;
        case 67: p.clockDivide = v; break;
        default: break;
    }
    // a synced LFO counts the program's steps: its rate follows the tempo and the clock divide
    if (number == 40 || number == 44 || number == 104 || number == 108 || number == 66 || number == 67)
        for (LfoPatch& l : p.lfo) syncLfo(l, p.tempo, p.clockDivide);
    // ... and so does a synced delay tap
    if (number == 35 || number == 99 || number == 101 || number == 66 || number == 67)
        for (DelayTap& t : p.delay.tap) syncDelay(t, p.tempo, p.clockDivide);
    // 114 - 127: the routes with a fixed source, an amount and a destination each
    if (number >= 114 && number <= 127) {
        static constexpr ModSource fixed[7] = {ModSource::externalPeak, ModSource::externalFollower, ModSource::velocity,
                                               ModSource::modWheel, ModSource::pressure, ModSource::breath, ModSource::foot};
        ModSlot& r = p.controllerRoute[(number - 114) / 2];
        r.source = fixed[(number - 114) / 2];
        if ((number - 114) % 2 == 0) r.amount = bipolar(v);
        else r.destination = destination(v);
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
