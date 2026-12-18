#include "WeirdDrums.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr double pi = 3.14159265358979323846;

/// @brief A control's 0 to 1 across a straight range.
float span(float value, float low, float high)
{
    return low + std::min(std::max(value, 0.0f), 1.0f) * (high - low);
}

/// @brief ... and one of @p count choices.
int choice(float value, int count)
{
    return std::min(std::max(static_cast<int>(value * static_cast<float>(count)), 0), count - 1);
}

float fromDecibels(float db) { return std::pow(10.0f, db * 0.05f); }

/// @brief Upstream maps a value from one range onto another (juce::jmap).
float remap(float value, float fromLow, float fromHigh, float toLow, float toHigh)
{
    if (fromHigh - fromLow == 0.0f) return toLow;
    return toLow + (value - fromLow) * (toHigh - toLow) / (fromHigh - fromLow);
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// what the controls are

const WeirdDrums::Spec& WeirdDrums::spec(int c)
{
    // The defaults are a kick, so a track that has only just picked this model makes a usable sound
    // rather than silence: a low sine swept down, a touch of noise, and a little drive.
    static const Spec all[controlCount] = {
        {"osc.attack",   "ATT",    0, 0.000f},
        {"osc.decay",    "DEC",    0, 0.250f},
        {"osc.freq",     "FREQ",   0, 0.002f},
        {"osc.wave",     "WAVE",   3, 0.000f},
        {"pitch.amount", "P ENV",  0, 0.150f},
        {"pitch.rate",   "P RATE", 0, 0.050f},
        {"lfo.amount",   "LFO",    0, 0.000f},
        {"lfo.rate",     "L RATE", 0, 0.000f},
        {"noise.type",   "TYPE",   3, 0.000f},
        {"noise.cutoff", "CUT",    0, 0.500f},
        {"noise.reso",   "RESO",   0, 0.200f},
        {"noise.attack", "N ATT",  0, 0.000f},
        {"noise.decay",  "N DEC",  0, 0.020f},
        {"mix",          "MIX",    0, 0.200f},
        {"distort",      "DRIVE",  0, 0.100f},
        {"level",        "LEVEL",  0, 0.900f},
    };
    return all[(c >= 0 && c < controlCount) ? c : 0];
}

// ---------------------------------------------------------------------------------------------
// the envelope

void WeirdDrums::Envelope::setTimes(float attack, float decay)
{
    if (attack == attackSeconds && decay == decaySeconds) return;
    attackSeconds = attack;
    decaySeconds = decay;
    recalculate();
}

void WeirdDrums::Envelope::recalculate()
{
    attackSamples = static_cast<std::size_t>(static_cast<double>(attackSeconds) * sr);
    decaySamples = static_cast<std::size_t>(static_cast<double>(decaySeconds) * sr);
    // upstream's own multiplier: the first terms of an exponential rather than the exponential
    const auto step = [](double from, double to, std::size_t length) {
        if (length == 0) return 0.0;
        return 1.0 + (std::log(to) - std::log(from)) / static_cast<double>(length);
    };
    attackStep = step(floorValue, 1.0, attackSamples);
    decayStep = step(1.0, floorValue, decaySamples);
}

void WeirdDrums::Envelope::reset()
{
    value = floorValue;
    tail = 0.0;
    at = 0;
    state = idle;
}

void WeirdDrums::Envelope::noteOn()
{
    value = floorValue;
    tail = 0.0;
    at = 0;
    if (attackStep > 0.0 && attackSamples > 0) state = attacking;
    else if (decayStep > 0.0) state = decaying;
    else state = idle;
}

void WeirdDrums::Envelope::noteOff()
{
    if (state == idle) return;
    if (tail == 0.0) tail = 1.0;
    state = tailingOff;
}

double WeirdDrums::Envelope::next()
{
    switch (state) {
    case idle:
        return 0.0;
    case attacking:
        value *= attackStep;
        if (++at >= attackSamples) {
            value = 1.0;
            at = 0;
            state = decaying;
        }
        break;
    case decaying:
        value *= decayStep;
        if (++at >= decaySamples) reset();
        break;
    case tailingOff:
        value *= tail;
        tail *= 0.99;
        at = 0;
        if (tail <= 0.005) reset();
        break;
    }
    return value;
}

// ---------------------------------------------------------------------------------------------
// the filter

void WeirdDrums::StateVariable::set(float cutoffHz, float resonance)
{
    const float nyquist = static_cast<float>(sr) * 0.5f;
    const float cutoff = std::min(std::max(cutoffHz, 20.0f), nyquist * 0.99f);
    g = 2.0f * std::sin(static_cast<float>(pi) * cutoff / static_cast<float>(sr));
    damping = 1.0f / std::max(0.5f, resonance);
}

float WeirdDrums::StateVariable::process(float in, int type)
{
    // Chamberlin's two-pole: one state each for low and band, and high is what is left over.
    const float high = in - low - damping * band;
    band += g * high;
    low += g * band;
    if (!std::isfinite(low) || !std::isfinite(band)) reset();
    switch (type) {
    case bandPass: return band;
    case highPass: return high;
    case lowPass:
    default: return low;
    }
}

// ---------------------------------------------------------------------------------------------
// the voice

void WeirdDrums::prepare(unsigned int sampleRate)
{
    rate = sampleRate > 0 ? static_cast<double>(sampleRate) : 44100.0;
    ampEnvelope.setSampleRate(rate);
    noiseEnvelope.setSampleRate(rate);
    pitchEnvelope.setSampleRate(rate);
    noiseFilter.setSampleRate(rate);
    noiseFilter.reset();
    oscPhase = lfoPhase = 0.0;
    voiceOn = false;
    note = -1;
}

void WeirdDrums::set(int index, float value)
{
    if (index < 0 || index >= static_cast<int>(controlCount)) return;
    controls[index] = value;
}

void WeirdDrums::noteOn(std::uint8_t which, std::uint8_t howHard)
{
    if (!on.load(std::memory_order_relaxed)) return;
    note = which;
    velocity = static_cast<float>(howHard) / 127.0f;

    // the times are taken as the note starts, as upstream does in setPerNoteParams
    ampEnvelope.setTimes(span(controls[oscAttack], 0.0001f, 1.0f), span(controls[oscDecay], 0.0001f, 2.0f));
    noiseEnvelope.setTimes(span(controls[noiseAttack], 0.0001f, 1.0f), span(controls[noiseDecay], 0.0001f, 2.0f));
    // the pitch envelope sweeps on the way in and is over quickly: one rate serves both halves
    const float sweep = span(controls[pitchEnvRate], 0.001f, 1.0f);
    pitchEnvelope.setTimes(sweep, sweep);

    oscPhase = 0.0;   // from the top, so a hit does not click
    noiseFilter.reset();
    ampEnvelope.noteOn();
    noiseEnvelope.noteOn();
    pitchEnvelope.noteOn();
    voiceOn = true;
}

void WeirdDrums::noteOff(std::uint8_t which)
{
    if (note != which) return;
    ampEnvelope.noteOff();
    noiseEnvelope.noteOff();
    pitchEnvelope.noteOff();
    note = -1;
}

void WeirdDrums::allNotesOff()
{
    ampEnvelope.reset();
    noiseEnvelope.reset();
    pitchEnvelope.reset();
    noiseFilter.reset();
    voiceOn = false;
    note = -1;
}

bool WeirdDrums::render(float* left, float* right, unsigned int frames)
{
    if (!voiceOn || !left || !right) return false;

    const int wave = choice(controls[oscWave], 3);
    const int filter = choice(controls[filterType], 3);
    const float baseFreq = span(controls[oscFreq], 20.0f, 20000.0f);
    const float envAmount = std::min(std::max(controls[pitchEnvAmount], 0.0f), 1.0f);
    const float lfoAmount = std::min(std::max(controls[pitchLfoAmount], 0.0f), 1.0f);
    const float lfoRate = span(controls[pitchLfoRate], 0.1f, 80.0f);
    const float wet = std::min(std::max(controls[mix], 0.0f), 1.0f);
    const float preGain = fromDecibels(span(controls[distort], 0.0f, 40.0f));
    const float outGain = fromDecibels(span(controls[level], -60.0f, 6.0f));

    noiseFilter.set(span(controls[filterCutoff], 20.0f, 18000.0f), span(controls[filterResonance], 1.0f, 5.0f));

    bool heard = false;
    for (unsigned int i = 0; i < frames; ++i) {
        if (!ampEnvelope.active() && !noiseEnvelope.active()) {
            left[i] = right[i] = 0.0f;
            continue;
        }

        // the oscillator, swept
        const auto amp = static_cast<float>(ampEnvelope.next()) * velocity;
        const float lfo = std::sin(static_cast<float>(lfoPhase));
        lfoPhase += 2.0 * pi * static_cast<double>(lfoRate) / rate;
        if (lfoPhase >= 2.0 * pi) lfoPhase -= 2.0 * pi;

        // upstream's own expression, the stray 1/1200 included: it is a cent of detune that the
        // instrument has always had, and taking it out would not be the same instrument
        const float wobbled = baseFreq * std::pow(2.0f, 1.0f / 1200.0f + lfo * lfoAmount);
        const float top = std::min(std::max(wobbled + 1000.0f * envAmount, 0.0f), 20000.0f);
        const auto sweepEnv = static_cast<float>(pitchEnvelope.next());
        const float freq = remap(sweepEnv, 0.0f, 1.0f, wobbled, top);

        oscPhase += 2.0 * pi * static_cast<double>(freq) / rate;
        if (oscPhase >= 2.0 * pi) oscPhase -= 2.0 * pi;

        // Upstream reads these from a wavetable of 128 points for the sine and 512 for the others;
        // they are worked out here instead, which is the same shape without the table's steps.
        float oscOut = 0.0f;
        switch (wave) {
        case saw: oscOut = remap(static_cast<float>(oscPhase), 0.0f, 2.0f * static_cast<float>(pi), -1.0f, 1.0f); break;
        case square: oscOut = std::sin(static_cast<float>(oscPhase)) > 0.0f ? 1.0f : -1.0f; break;
        case sine:
        default: oscOut = std::sin(static_cast<float>(oscPhase)); break;
        }
        oscOut *= amp;

        // the noise, filtered, under its own envelope
        noiseSeed = noiseSeed * 1664525u + 1013904223u;
        const float white = static_cast<float>(noiseSeed >> 8) / 8388608.0f - 1.0f;   // -1 .. 1
        const auto noiseAmp = static_cast<float>(noiseEnvelope.next()) * velocity;
        const float noiseOut = noiseFilter.process(white * 0.5f * noiseAmp, filter);

        // mixed, driven, and out
        const float mixed = oscOut * (1.0f - wet) + noiseOut * wet;
        const float out = std::tanh(mixed * preGain) * outGain;
        left[i] = right[i] = out;
        if (out != 0.0f) heard = true;
    }

    if (!ampEnvelope.active() && !noiseEnvelope.active()) voiceOn = false;
    return heard;
}
