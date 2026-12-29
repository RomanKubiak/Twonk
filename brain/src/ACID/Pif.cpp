#include "Pif.hpp"

#include <string>
#include <vector>

/// @file Pif.cpp
/// @brief The PIF as it was measured (Pif.hpp).

using namespace soviet;

namespace {
const Pif::Spec panelSpecs[Pif::sqKnobs] = {
    {"vibrato", "VIBRATO", 2, 0.0f}, {"low", "M-1", 2, 0.0f}, {"mid", "1-2", 2, 1.0f}, {"high", "2-3", 2, 0.0f},
    {"volume", "VOLUME", 0, 0.6f},   {"tone", "TONE", 0, 0.7f}, {"noise", "NOISE", 2, 0.0f},
};

// Measured from a sample pack of one PIF (its line takes; its condenser takes for the speaker).
constexpr float vibratoHz = 3.6f;
constexpr float highTime = 0.797e-3f, recovery = 0.125e-3f;   // the oscillator's fixed half, and what shortens it
constexpr float topLevel = 0.55f, leak = 0.006f;              // the 2-3's level, what the other registers leak
constexpr float noiseLevel = 0.075f;                          // its hum and hiss, with NOISE on
constexpr float startTime = 0.045f;                           // a note's level settles in this
// The output's coupling, for a square of step 1: up it runs down by itself, down it recovers
constexpr float fallRate = 132.0f, upTime = 2.78e-3f, downTime = 1.70e-3f, upMost = 0.64f, downMost = 0.46f;
// Each key's cents off: the pack is retuned, but its mains hum was retuned with it, by as much
// (keys 1, 4 and 5 could not be read: between their neighbours)
constexpr float keyCents[Pif::keyCount] = {-25, -20, -16, -11, -11, -11, -11.5f, -9, -7.5f, -7, -5, -1.5f,
                                           -1, -6, -3, -1, -1, 4, 2, 7.5f, 8, 7, 13.5f, 12};
/// How far the vibrato takes a key either way, in cents: 4.4 at the lowest to 12.3 at the highest.
float vibratoCents(int key) { const float k = static_cast<float>(key); return 4.44f * std::exp(0.0481f * k - 0.00017f * k * k); }
/// How much of a cycle at @p hz the oscillator is up: one half has a fixed time, the key sets the other.
float dutyAt(float hz)
{
    const float period = 1.0f / hz;
    float up = highTime;
    for (int k = 0; k < 4; ++k) up = highTime * (1.0f - std::exp(-(period - up) / recovery));
    return std::clamp(up / period, 0.1f, 0.9f);
}

/// What the sequencer's pages can go to past OFF and PITCH: its switches and knobs.
const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> v;
        for (int c = 0; c < Pif::sqKnobs; ++c) v.push_back(c);
        return v;
    }();
    return list;
}

}  // namespace

int Pif::sqDestCount() { return 2 + static_cast<int>(destKnobs().size()); }
int Pif::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    const std::size_t k = static_cast<std::size_t>(d - 2);
    return k >= destKnobs().size() ? -1 : destKnobs()[k] < 0 ? -3 : destKnobs()[k];
}

const Pif::Spec& Pif::spec(int c)
{
    // the panel's, then the step sequencer's, named once
    struct Table {
        std::array<Spec, controlCount> specs{};
        std::array<std::string, controlCount> keys, names;
        Table()
        {
            for (int k = 0; k < sqKnobs; ++k) specs[static_cast<std::size_t>(k)] = panelSpecs[k];
            const auto at = [](int control) { return static_cast<float>(std::find(destKnobs().begin(), destKnobs().end(), control) - destKnobs().begin() + 2); };
            const float destDef[StepSeq::pages] = {1.0f, at(tone), 0.0f};
            const float amountDef[StepSeq::pages] = {1.0f, 0.75f, 1.0f};
            for (int o = 0; o < StepSeq::count; ++o) {
                const std::size_t i = static_cast<std::size_t>(sqKnobs + o);
                int positions = 0;
                float def = 0.0f;
                StepSeq::describe(o, keys[i], names[i], positions, def, sqDestCount(), destDef, amountDef);
                specs[i] = {keys[i].c_str(), names[i].c_str(), positions, def};
            }
        }
    };
    static const Table table;
    return table.specs[static_cast<std::size_t>(std::clamp(c, 0, controlCount - 1))];
}

const char* Pif::positionName(int c, int p)
{
    if (c >= sqDest && c < sqDest + StepSeq::pages) {
        const int d = sqDestControl(p);
        return d == -1 ? "OFF" : d == -2 ? "PITCH" : d == -3 ? "PITCH 2" : spec(d).name;
    }
    if (c >= sqKnobs) return StepSeq::positionName(c - sqKnobs, p);
    return p > 0 ? "ON" : "OFF";
}

int Pif::keyOf(int note)
{
    int k = note - lowKey;
    while (k < 0) k += 12;
    while (k >= keyCount) k -= 12;
    return k;
}

float Pif::keyHz(int key) { return 440.0f * std::exp2(static_cast<float>(lowKey + 12 + std::clamp(key, 0, keyCount - 1) - 69) / 12.0f); }

Pif::Pif()
{
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
    for (int k = 0; k < keyCount; ++k) keyTuned[static_cast<std::size_t>(k)] = keyHz(k) * std::exp2(keyCents[k] / 1200.0f);
}

void Pif::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    decimator.prepare(rate, over);
    // the speaker: nothing much under 400 Hz, down again from 10 kHz
    speakerLow = Biquad::highpass(390.0f, 0.8f, rate);
    speakerHigh = Biquad::lowpass(11000.0f, 0.75f, rate);
    cyclePhase = coupled = mixWas = tonePole = couple = coupleIn = 0.0f;
    start1 = start2 = 0.0f;
    sounding = false;
    quiet = 1e9f;
}

bool Pif::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    if (panic.exchange(false, std::memory_order_acq_rel)) { held.fill(0); seq.keysUp(); }
    // the step sequencer: its switches and buttons, what its pages add
    // the keys that go down and up in this block, first: recorded, it lets them have the voice
    keys.peek([this](const KeyQueue::Event& k) { seq.key(k.on, k.note); });
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], rate);
    const bool driving = powered && seq.driving();
    modOff.fill(0.0f);
    seq.addTo(modOff.data(), destKnobs());
    const auto get = [this](int c) { return this->get(c) + modOff[static_cast<std::size_t>(c)]; };
    KeyQueue::Event e;
    while (keys.pop(e)) {
        if (!driving) held[e.note] = e.on;
        else if (e.on) seq.keyShift(std::clamp(static_cast<int>(e.note) - 48, -36, 36));   // it transposes it
    }
    if (!powered || driving) held.fill(0);
    int key = -1;
    for (int n = 0; n < 128; ++n)
        if (held[static_cast<std::size_t>(n)]) key = std::max(key, keyOf(n));   // the highest key has the oscillator
    bool keyed = key >= 0;
    gateLed.store(keyed, std::memory_order_relaxed);
    if (keyed) {
        keyNow = key;
        quiet = 0.0f;
    }
    // off, or long silent: nothing to do
    const bool noisy = powered && get(noise) >= 0.5f;
    if (!keyed && !driving && !noisy && setNoise.silent() && quiet > 1.0f) {
        seq.end();
        return false;
    }

    const bool vib = get(vibrato) >= 0.5f, r1 = get(regLow) >= 0.5f, r2 = get(regMid) >= 0.5f, r3 = get(regHigh) >= 0.5f;
    const float volK = std::clamp(get(volume), 0.0f, 1.0f), vol = volK * volK;
    const float fs = rate * static_cast<float>(over), dt = 1.0f / fs;
    const float gTone = 1.0f - std::exp(-2.0f * pi * toneHz(get(tone)) / fs);
    const float aCouple = std::exp(-2.0f * pi * 20.0f / rate);
    const float kStart = std::exp(-1.0f / (startTime * rate));
    const float kUp = dt / upTime, kDown = dt / downTime, fall = fallRate * dt;
    const bool any = r1 || r2 || r3;   // a register off still leaks a little into the others
    const float m1 = r1 ? 1.0f : any ? leak : 0.0f, m2 = r2 ? 1.0f : any ? leak : 0.0f, m3 = r3 ? topLevel : any ? leak : 0.0f;

    for (unsigned int i = 0; i < frames; ++i) {
        seq.sample(i);
        if (driving) {   // the sequencer's finger on a key
            const bool was = keyed;
            keyed = seq.gate();
            if (keyed) {
                keyNow = keyOf(lowKey + static_cast<int>(std::lround(seq.semis())));
                quiet = 0.0f;
            }
            if (keyed != was) gateLed.store(keyed, std::memory_order_relaxed);
        }
        if (keyed && !sounding) {   // it starts as it stopped: from where its dividers were left, loud or soft
            cyclePhase = 1.0f;
            start1 = div1 ? -0.57f : 0.15f;
            start2 = div2 ? -0.57f : 0.15f;
        }
        sounding = keyed;
        start1 *= kStart;
        start2 *= kStart;
        lfoPhase += vibratoHz / rate;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
        if (keyNow != tunedKey || vib || vibWas) {   // the pitch
            tunedKey = keyNow;
            vibWas = vib;
            hzNow = keyTuned[static_cast<std::size_t>(keyNow)];
            if (vib) hzNow *= 1.0f + vibratoCents(keyNow) * 5.7762e-4f * std::sin(2.0f * pi * lfoPhase);
            dutyNow = dutyAt(hzNow);
        }
        const float inc = keyed ? hzNow * dt : 0.0f;
        volNow += (vol - volNow) * 0.004f;
        float y = 0.0f;
        for (int s = 0; s < over; ++s) {
            // the oscillator, up for dutyNow of its cycle; its edges and its dividers' where in the sample they are
            float was1 = div1 ? 0.5f : -0.5f, was2 = div2 ? 0.5f : -0.5f, after = 0.0f;
            if (keyed) {
                const float from = cyclePhase;
                cyclePhase += inc;
                if (cyclePhase >= 1.0f) {
                    cyclePhase = std::min(cyclePhase - 1.0f, inc);
                    after = cyclePhase / inc;
                    div1 = !div1;
                    if (div1) div2 = !div2;
                    top = from < dutyNow ? 0.5f : after - 0.5f;
                } else if (from < dutyNow && cyclePhase >= dutyNow) {
                    top = (dutyNow - from) / inc - 0.5f;
                } else {
                    top = cyclePhase < dutyNow ? 0.5f : -0.5f;
                }
            }
            was1 += ((div1 ? 0.5f : -0.5f) - was1) * after;
            was2 += ((div2 ? 0.5f : -0.5f) - was2) * after;
            // its registers, through the coupling
            const float mix = was2 * m1 * (1.0f + start2) + was1 * m2 * (1.0f + start1) + top * m3;
            coupled += mix - mixWas;
            mixWas = mix;
            if (coupled > 0.0f) coupled = std::max(0.0f, coupled - fall - coupled * kUp);
            else coupled -= coupled * kDown;
            const float out = coupled > 0.0f ? upMost * softTanh(coupled / upMost) : downMost * softTanh(coupled / downMost);
            tonePole += (out - tonePole) * gTone;
            y = decimator.run(powerAmp(tonePole * volNow * 3.0f));
        }
        // the output capacitor, then the speaker
        couple = aCouple * (couple + y - coupleIn);
        coupleIn = y;
        const float cone = speakerHigh.run(speakerLow.run(couple + noiseLevel * setNoise.run(noisy, rate)));
        const float o = 0.16f * cone;
        left[i] = o;
        right[i] = o;
    }
    if (!keyed) quiet += static_cast<float>(frames) / rate;
    seq.end();
    return true;
}
