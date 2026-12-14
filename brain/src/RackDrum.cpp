#include "RackDrum.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

/// @file RackDrum.cpp
/// @brief The ATTACK model: a Waldorf RackAttack sound (see RackDrum.hpp).

namespace {

constexpr float pi = 3.14159265358979f;
constexpr float twoPow32 = 4294967296.0f;
constexpr float phaseToUnit = 1.0f / twoPow32;
constexpr unsigned int controlFrames = 16;     ///< Frames between updates of the modulations.
constexpr float pitchModSemitones = 48.0f;     ///< PITCH MOD at 100 %.
constexpr float cutoffModSteps = 127.0f;       ///< CUTOFF MOD at 100 %: the whole range.
constexpr float maxFmCycles = 8.0f;            ///< FM at 100 %: the manual's "phase overflows by a factor of 8".
constexpr float maxDriveDb = 60.0f;            ///< DRIVE at 127.
constexpr float outputGain = 0.8f;             ///< Leaves room for several voices at once.
constexpr float declickSeconds = 0.001f;       ///< Fade of a cut-off sound under the new one.
constexpr float silence = 1e-4f;

/// Ratios of the square waves of the sample shapes: the clangorous cluster of analog hi-hats.
constexpr std::array<float, 6> metalRatios{1.0f, 1.4826f, 1.8f, 2.5456f, 2.63f, 3.8968f};
constexpr float metalHz = 330.0f;  ///< The cluster's lowest square at the sample's own pitch (90).

/// Each sample shape: how long it rings at its own pitch, its high pass and its share of noise.
struct SampleShape {
    float seconds;
    float highPassHz;
    float noise;
};
constexpr SampleShape hatClosedSample{0.11f, 6500.0f, 0.45f};
constexpr SampleShape hatOpenSample{0.75f, 6000.0f, 0.45f};
constexpr SampleShape crashSample{2.4f, 3500.0f, 0.7f};

/// LFO sync settings 2..24 in beats: 8, 4, 2 and 1 bars, then each note value dotted, straight and
/// as a triplet, longest first.
constexpr std::array<float, RackDrum::syncCount - 2> syncTable{
    32.0f, 16.0f, 8.0f, 4.0f,
    3.0f, 8.0f / 3.0f, 2.0f,
    1.5f, 4.0f / 3.0f, 1.0f,
    0.75f, 2.0f / 3.0f, 0.5f,
    0.375f, 1.0f / 3.0f, 0.25f,
    0.1875f, 1.0f / 6.0f, 0.125f,
    0.09375f, 1.0f / 12.0f, 0.0625f,
    1.0f / 24.0f,
};

/// @brief One period of a sine, with a guard point for the interpolation.
struct SineTable {
    static constexpr int bits = 11;
    std::array<float, (1 << bits) + 1> values{};
    SineTable()
    {
        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = std::sin(2.0f * pi * static_cast<float>(i) / static_cast<float>(1 << bits));
    }
};
const SineTable sineTable;

inline float sineAt(std::uint32_t phase)
{
    constexpr int shift = 32 - SineTable::bits;
    const std::size_t index = phase >> shift;
    const float fraction = static_cast<float>(phase & ((1u << shift) - 1u)) * (1.0f / static_cast<float>(1u << shift));
    return sineTable.values[index] + fraction * (sineTable.values[index + 1] - sineTable.values[index]);
}

/// @brief The correction that takes the alias out of a step in a waveform.
inline float polyBlep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

inline float wrap(float t)
{
    return t >= 1.0f ? t - 1.0f : t;
}

/// @brief A soft clip: nearly straight below 1, flat at 1 from 3 up.
inline float saturate(float x)
{
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

/// @brief A bipolar setting (64 = 0) as -1..1.
inline float bipolar(int value)
{
    return std::clamp(static_cast<float>(value - 64) / 63.0f, -1.0f, 1.0f);
}

inline std::uint32_t cyclesToPhase(float cycles)
{
    return static_cast<std::uint32_t>(static_cast<std::int64_t>(cycles * twoPow32));
}

inline float onePole(float hz, float rate)
{
    return 1.0f - std::exp(-2.0f * pi * std::min(hz, rate * 0.45f) / rate);
}

/// @brief The decay curves, from 1 at @p progress 1 to 0 at 0, morphed by @p shape 0..1.
inline float curve(float progress, float expo, float inverse, float shape)
{
    const float e = (expo - 0.001f) * (1.0f / 0.999f);
    const float i = (1.0f - inverse) * (1.0f / 0.999f);
    if (shape < 1.0f / 3.0f) {
        const float m = shape * 3.0f;
        return e + (progress - e) * m;
    }
    if (shape < 2.0f / 3.0f) {
        const float m = (shape - 1.0f / 3.0f) * 3.0f;
        return progress + (i - progress) * m;
    }
    const float m = (shape - 2.0f / 3.0f) * 3.0f;
    const float cosine = progress * progress * (3.0f - 2.0f * progress);
    return i + (cosine - i) * m;
}

}  // namespace

// --- the scales --------------------------------------------------------------

float RackDrum::pitchHz(float pitch, float fine)
{
    const float note = -120.0f + 2.0f * pitch + fine / 64.0f;  // C-11 is MIDI note -120
    return 440.0f * std::exp2((note - 69.0f) / 12.0f);
}

float RackDrum::attackSeconds(float value)
{
    return value <= 0.0f ? 0.0f : 0.0015f * std::exp2(value / 12.0f);
}

float RackDrum::decaySeconds(float value)
{
    // the manual's TR-909 side stick: "Envelope 2 Decay to 45ms" is the factory sound's 32
    return 0.045f * std::exp2((value - 32.0f) / 10.0f);
}

float RackDrum::cutoffHz(float value)
{
    return 440.0f * std::exp2((value - 64.0f) / 12.0f);
}

float RackDrum::crackHz(float value)
{
    return std::pow(5000.0f, std::clamp(value, 0.0f, 127.0f) / 127.0f);
}

float RackDrum::lfoHz(float value)
{
    return 0.04f * std::exp2(std::clamp(value, 0.0f, 127.0f) / 11.0f);
}

float RackDrum::syncBeats(int sync)
{
    return syncTable[static_cast<std::size_t>(std::clamp(sync - 2, 0, static_cast<int>(syncTable.size()) - 1))];
}

float RackDrum::fmCycles(float value)
{
    const float x = std::clamp(value, 0.0f, 127.0f) / 127.0f;
    return maxFmCycles * x * x * x;
}

void RackDrum::valueText(Display display, float value, char* out, std::size_t size)
{
    const double v = static_cast<double>(value);
    auto hz = [&](float f) {
        if (f >= 1000.0f)
            std::snprintf(out, size, "%.1fk", static_cast<double>(f) / 1000.0);
        else if (f >= 100.0f)
            std::snprintf(out, size, "%.0fHz", static_cast<double>(f));
        else if (f >= 1.0f)
            std::snprintf(out, size, "%.1fHz", static_cast<double>(f));
        else
            std::snprintf(out, size, "%.3fHz", static_cast<double>(f));
    };
    auto seconds = [&](float t) {
        if (t >= 1.0f)
            std::snprintf(out, size, "%.2fs", static_cast<double>(t));
        else
            std::snprintf(out, size, "%.0fms", static_cast<double>(t) * 1000.0);
    };
    switch (display) {
    case Display::bipolar:
        std::snprintf(out, size, "%+.0f%%", static_cast<double>(bipolar(static_cast<int>(value + 0.5f))) * 100.0);
        return;
    case Display::percent:
        std::snprintf(out, size, "%.0f%%", v / 127.0 * 100.0);
        return;
    case Display::pitch:
        hz(pitchHz(value, 0.0f));
        return;
    case Display::fine:
        std::snprintf(out, size, "+%.0fc", v * 200.0 / 128.0);
        return;
    case Display::attack:
        if (value <= 0.0f) {
            std::snprintf(out, size, "0ms");
            return;
        }
        seconds(attackSeconds(value));
        return;
    case Display::release:
        if (value <= 0.0f) {
            std::snprintf(out, size, "OFF");  // the device's "ignored": no release
            return;
        }
        seconds(decaySeconds(value));
        return;
    case Display::time:
        seconds(decaySeconds(value));
        return;
    case Display::fm:
        std::snprintf(out, size, "%.2f%%", static_cast<double>(fmCycles(value) / maxFmCycles) * 100.0);
        return;
    case Display::cutoff:
        hz(cutoffHz(value));
        return;
    case Display::keytrack:
        std::snprintf(out, size, "%+.0f%%", (v - 64.0) * 100.0 / 32.0);
        return;
    case Display::drive:
        std::snprintf(out, size, "%.0fdB", v * maxDriveDb / 127.0);
        return;
    case Display::crackSpeed:
        hz(crackHz(value));
        return;
    case Display::crackLength:
        if (value >= static_cast<float>(crackInfinite) - 0.5f)
            std::snprintf(out, size, "INF");
        else
            std::snprintf(out, size, "%.0f", std::max(1.0, v));
        return;
    case Display::lfoSpeed:
        hz(lfoHz(value));
        return;
    case Display::pan:
        if (value < 63.5f)
            std::snprintf(out, size, "L%.0f", 64.0 - v);
        else if (value > 64.5f)
            std::snprintf(out, size, "R%.0f", v - 64.0);
        else
            std::snprintf(out, size, "C");
        return;
    case Display::semitones:
        std::snprintf(out, size, "%+.0fst", v);
        return;
    case Display::number:
        break;
    }
    std::snprintf(out, size, "%.0f", v);
}

// --- the envelopes -----------------------------------------------------------

void RackDrum::Envelope::start(float sampleRate)
{
    value = 0.0f;
    stage = Stage::attack;
    if (attackStep >= 1.0f) {  // no attack: at the top on the hit's first frame
        value = 1.0f;
        fall(sustain, decaySeconds, sampleRate);
        stage = Stage::decay;
    }
}

void RackDrum::Envelope::fall(float target, float seconds, float sampleRate)
{
    from = value;
    to = target;
    progress = 1.0f;
    step = 1.0f / std::max(1.0f, seconds * sampleRate);
    expo = 1.0f;
    expoStep = std::pow(10.0f, -3.0f * step);
    inverse = 0.001f;
    inverseStep = std::pow(10.0f, 3.0f * step);
}

float RackDrum::Envelope::tick(bool gateOn, float sampleRate)
{
    if (!gateOn && (stage == Stage::decay || stage == Stage::sustain)) {   // an attack always finishes
        // the key is up: the release, or with none set ("ignored") the envelope runs on - but a held
        // sustain is let go at the decay's pace rather than ring until the next hit
        const float seconds = releaseSeconds > 0.0f ? releaseSeconds : (stage == Stage::sustain ? decaySeconds : 0.0f);
        if (seconds > 0.0f) {
            fall(0.0f, seconds, sampleRate);
            stage = Stage::release;
        }
    }
    switch (stage) {
    case Stage::idle:
        break;
    case Stage::attack:
        value += attackStep;
        if (value >= 1.0f) {
            value = 1.0f;
            fall(sustain, decaySeconds, sampleRate);
            stage = Stage::decay;
        }
        break;
    case Stage::decay:
    case Stage::release:
        progress -= step;
        expo *= expoStep;
        inverse *= inverseStep;
        if (progress <= 0.0f) {
            value = to;
            stage = stage == Stage::decay && to > silence ? Stage::sustain : Stage::idle;
            if (stage == Stage::idle)
                value = 0.0f;
        } else {
            value = to + (from - to) * curve(progress, expo, inverse, shape);
        }
        break;
    case Stage::sustain:
        value = sustain;
        break;
    }
    return value;
}

// --- the voice ---------------------------------------------------------------

RackDrum::RackDrum()
{
    setSampleRate(48000);
}

void RackDrum::setSampleRate(unsigned int sampleRate)
{
    if (sampleRate == 0)
        return;
    rate = static_cast<float>(sampleRate);
    declickCoef = std::exp(-1.0f / (declickSeconds * rate));
}

float RackDrum::white()
{
    noiseState ^= noiseState << 13;
    noiseState ^= noiseState >> 17;
    noiseState ^= noiseState << 5;
    return static_cast<float>(static_cast<std::int32_t>(noiseState)) * (1.0f / 2147483648.0f);
}

float RackDrum::control(int which) const
{
    switch (which) {
    case velocity:
        return current.level;
    case keytrack:
        return std::clamp(current.pitch / 64.0f, -1.0f, 1.0f);
    default:
        return 0.0f;  // no wheel, pressure, breath or foot controller here
    }
}

float RackDrum::source(int which) const
{
    switch (which) {
    case env1:
        return env[0].value;
    case env2:
        return env[1].value;
    case lfo1:
        return lfo[0].value;
    default:
        return lfo[1].value;
    }
}

void RackDrum::update(const Settings& settings)
{
    s = settings;
    configure();
}

void RackDrum::configure()
{
    for (int e = 0; e < 2; ++e) {
        const Env& from = s.env[e];
        Envelope& to = env[e];
        const float decayOffset = current.decay * 32.0f;
        const float attack = attackSeconds(static_cast<float>(from.attack));
        to.attackStep = attack > 0.0f ? 1.0f / (attack * rate) : 1.0f;
        to.decaySeconds = decaySeconds(std::clamp(static_cast<float>(from.decay) + decayOffset, 0.0f, 127.0f));
        to.sustain = static_cast<float>(std::clamp(from.sustain, 0, 127)) / 127.0f;
        to.releaseSeconds = from.release <= 0 ? 0.0f
                                              : decaySeconds(std::clamp(static_cast<float>(from.release) + decayOffset, 0.0f, 127.0f));
        to.shape = static_cast<float>(std::clamp(from.shape, 0, 127)) / 127.0f;
    }
    level1 = static_cast<float>(s.mix1) / 127.0f;
    ringLevel = static_cast<float>(s.ring) / 127.0f;
    crackMix = static_cast<float>(s.crackMix) / 127.0f;
    crackInc = crackHz(static_cast<float>(s.crackSpeed)) / rate;
    driveGain = s.drive > 0 ? std::pow(10.0f, static_cast<float>(s.drive) * maxDriveDb / 127.0f / 20.0f) : 0.0f;
    volGain = static_cast<float>(s.volume) / 127.0f;
    for (int o = 0; o < 2; ++o)
        polarity[o] = s.osc[o].start == peakDown ? -1.0f : 1.0f;
}

void RackDrum::hit(const Settings& settings, const Hit& h)
{
    s = settings;
    current = h;
    configure();
    declick = last;
    lastLeft = panLeft;
    lastRight = panRight;
    gate = h.gate;
    active = true;
    env[0].start(rate);
    env[1].start(rate);

    for (int o = 0; o < 2; ++o) {
        const Osc& osc = s.osc[o];
        switch (osc.start) {
        case peakUp:
        case peakDown:
            phase[o] = osc.shape == sine ? 0x40000000u : osc.shape == triangle ? 0x80000000u : 0u;
            break;
        case zero:
            phase[o] = osc.shape == triangle ? 0x40000000u : osc.shape == saw ? 0x80000000u : 0u;
            break;
        default:
            break;  // free running
        }
        lastPhase[o] = phase[o];
        held[o] = white();
        for (std::uint32_t& m : metal[o])
            m = osc.start == freeRunning ? m : 0u;
        metalHigh[o] = 0.0f;
        metalLevel[o] = 1.0f;
        inc[o] = 0.0f;
    }

    crackPhase = 0.0f;
    crackLeft = s.crackLength >= crackInfinite ? -1 : std::max(1, s.crackLength);
    low1 = low2 = 0.0f;
    holdPhase = 1.0f;
    if (s.reso >= 114)
        low1 = 0.2f;  // a self-oscillating filter starts by itself

    for (int l = 0; l < 2; ++l) {
        LfoState& state = lfo[l];
        const Lfo& set = s.lfo[l];
        state.done = false;
        if (set.sync >= 1)
            state.phase = 0.0f;  // KEY and the tempo syncs start at the wave's top
        if (set.speed == 0 || set.sync >= 1) {
            state.held = white();  // S&H at speed 0: a new value on every note
            state.target = white();
        }
    }
    controlUpdate(1);
}

bool RackDrum::sounding() const
{
    return active || std::fabs(declick) > 1e-5f;
}

void RackDrum::tickLfos(unsigned int frames)
{
    for (int l = 0; l < 2; ++l) {
        LfoState& state = lfo[l];
        const Lfo& set = s.lfo[l];
        float speed = static_cast<float>(set.speed);
        if (l == 1)
            speed += bipolar(s.lfo2Mod) * control(s.lfo2Control) * 64.0f;
        const float hz = set.sync >= 2 ? tempo / 60.0f / syncBeats(set.sync) : lfoHz(speed);
        if (!state.done) {
            state.phase += hz * static_cast<float>(frames) / rate;
            if (state.phase >= 1.0f) {
                state.phase -= std::floor(state.phase);
                state.held = state.target;
                state.target = white();
                if (l == 0 && s.lfo1OneShot) {
                    state.done = true;
                    state.phase = 0.9999f;
                }
            }
        }
        const float t = state.phase;
        switch (set.shape) {
        case lfoTriangle:
            state.value = t < 0.5f ? 1.0f - 4.0f * t : 4.0f * t - 3.0f;
            break;
        case lfoSquare:
            state.value = t < 0.5f ? 1.0f : -1.0f;
            break;
        case lfoSaw:
            state.value = 1.0f - 2.0f * t;
            break;
        case lfoRandom:
            state.value = state.held + (state.target - state.held) * t;
            break;
        case lfoSampleHold:
            state.value = state.held;
            break;
        default:
            state.value = sineAt(cyclesToPhase(t + 0.25f));
            break;
        }
    }
}

void RackDrum::controlUpdate(unsigned int frames)
{
    tickLfos(frames);
    const float pitchOffset = static_cast<float>(s.transpose) + current.pitch;
    for (int o = 0; o < 2; ++o) {
        const Osc& osc = s.osc[o];
        const float amount = bipolar(osc.pitchMod) + bipolar(osc.pitchCtl) * control(osc.pitchControl);
        const float note = -120.0f + 2.0f * static_cast<float>(osc.pitch) + static_cast<float>(osc.fine) / 64.0f +
                           pitchOffset + amount * pitchModSemitones * source(osc.pitchSource);
        const float relative = note - 60.0f;  // from the sample shapes' own pitch (90 = C4)
        if (osc.shape == noise) {
            // the noise is coloured by its pitch: above C4 thinned (blue), below darkened (pink)
            noiseHigh[o] = relative > 0.0f;
            noiseCoef[o] = noiseHigh[o] ? onePole(30.0f * std::exp2(relative * 0.108f), rate)
                                        : onePole(18000.0f * std::exp2(relative * 0.075f), rate);
        } else if (osc.shape >= hatClosed) {
            const SampleShape& sample = osc.shape == hatClosed ? hatClosedSample : osc.shape == hatOpen ? hatOpenSample : crashSample;
            const float speed = std::exp2(relative / 12.0f);
            noiseCoef[o] = onePole(sample.highPassHz * speed, rate);
            metalCoef[o] = std::exp(-6.9077553f / (sample.seconds / std::max(speed, 0.05f) * rate));
            inc[o] = std::min(metalHz * speed, rate * 0.2f) / rate * twoPow32;
            continue;
        }
        const float hz = std::clamp(440.0f * std::exp2((note - 69.0f) / 12.0f), 0.001f, rate * 0.45f);
        inc[o] = hz / rate * twoPow32;
    }

    const float fmAmount = static_cast<float>(s.fm) + (bipolar(s.fmMod) + bipolar(s.fmCtl) * control(s.fmControl)) * 127.0f * source(s.fmSource);
    fmDepth = fmCycles(fmAmount);

    const float osc2Amount = bipolar(s.osc2Mod) + bipolar(s.osc2Ctl) * control(s.osc2Control);
    level2 = std::clamp(static_cast<float>(s.mix2) / 127.0f + osc2Amount * source(s.osc2Source), 0.0f, 1.0f);

    // the filter
    float cut = static_cast<float>(s.cutoff) + current.cutoff * 64.0f +
                static_cast<float>(s.keytrack - 64) / 32.0f * pitchOffset;
    for (int m = 0; m < 2; ++m)
        cut += (bipolar(s.cutMod[m]) + bipolar(s.cutCtl[m]) * control(s.cutControl[m])) * cutoffModSteps * source(s.cutSource[m]);
    const float reso = std::clamp(static_cast<float>(s.reso) + current.reso * 64.0f, 0.0f, 127.0f);
    if (s.filterType == shelf || s.filterType == bell) {
        damping = s.filterType == shelf ? 1.4142f : 1.0f;
        const float db = s.filterType == shelf ? std::fabs(reso - 64.0f) / 64.0f * 12.0f : (reso - 64.0f) / 63.0f * 12.0f;
        boost = std::pow(10.0f, db / 20.0f);
    } else {
        // up to 113 a resonance, from 114 a filter that rings on by itself (held by the saturation)
        damping = reso < 114.0f ? std::max(0.01f, 2.0f * (1.0f - reso / 114.0f)) : -0.004f * (reso - 113.0f);
    }
    if (s.filterType == sampleRate) {
        holdInc = std::min(1.0f, cutoffHz(cut) * 2.0f / rate);
    } else if (s.filterType != bypass) {
        const float hz = std::clamp(cutoffHz(cut), 10.0f, rate * 0.45f);
        const float g = std::tan(pi * hz / rate);
        filterG = g;
        a1 = 1.0f / (1.0f + g * (g + damping));
        a2 = g * a1;
        a3 = g * a2;
    }

    // the amplifier's modulation over envelope 2, and the pan
    const float volAmount = bipolar(s.volMod);
    float unipolar = source(s.volSource);
    if (s.volSource == lfo1 || s.volSource == lfo2)
        unipolar = 0.5f + 0.5f * unipolar;
    volMod = volAmount >= 0.0f ? 1.0f - volAmount * (1.0f - unipolar) : 1.0f + volAmount * unipolar;
    const float pan = std::clamp(bipolar(s.pan) + (bipolar(s.panMod) + bipolar(s.panCtl) * control(s.panControl)) * source(s.panSource), -1.0f, 1.0f);
    panLeft = std::min(1.0f, 1.0f - pan);
    panRight = std::min(1.0f, 1.0f + pan);
}

float RackDrum::oscillator(int o, std::uint32_t offset, float dt)
{
    const int shape = s.osc[o].shape;
    const std::uint32_t at = phase[o] + offset;
    const float t = static_cast<float>(at) * phaseToUnit;
    switch (shape) {
    case triangle:
        return polarity[o] * (t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t);
    case sine:
        return polarity[o] * sineAt(at);
    case square:
        return polarity[o] * ((t < 0.5f ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(wrap(t + 0.5f), dt));
    case saw:
        return polarity[o] * (1.0f - 2.0f * t + polyBlep(t, dt));
    case sampleHold: {
        if (at < lastPhase[o])
            held[o] = white();
        lastPhase[o] = at;
        return polarity[o] * held[o];
    }
    case noise: {
        const float raw = white();
        noiseLow[o] += noiseCoef[o] * (raw - noiseLow[o]);
        return noiseHigh[o] ? raw - noiseLow[o] : noiseLow[o];
    }
    default: {
        // a hi-hat or crash: six squares and noise, high passed, ringing out by themselves
        const SampleShape& sample = shape == hatClosed ? hatClosedSample : shape == hatOpen ? hatOpenSample : crashSample;
        float squares = 0.0f;
        const std::uint32_t step = static_cast<std::uint32_t>(inc[o]);
        for (std::size_t m = 0; m < metalRatios.size(); ++m) {
            squares += static_cast<std::int32_t>(metal[o][m] + offset) < 0 ? -1.0f : 1.0f;
            metal[o][m] += static_cast<std::uint32_t>(static_cast<float>(step) * metalRatios[m]);
        }
        const float x = squares * (1.0f / 6.0f) * (1.0f - sample.noise) + white() * sample.noise;
        metalHigh[o] += noiseCoef[o] * (x - metalHigh[o]);
        const float out = (x - metalHigh[o]) * metalLevel[o] * 2.0f;
        metalLevel[o] *= metalCoef[o];
        return out;
    }
    }
}

void RackDrum::process(float* left, float* right, unsigned int frames)
{
    while (frames > 0) {
        const unsigned int chunk = std::min(frames, controlFrames);
        if (!active) {
            for (unsigned int i = 0; i < chunk; ++i) {
                left[i] += declick * lastLeft;
                right[i] += declick * lastRight;
                declick *= declickCoef;
            }
            last = 0.0f;
        } else {
            const float start[2] = {inc[0], inc[1]};
            const float fromLeft = panLeft, fromRight = panRight;
            controlUpdate(chunk);
            const float incStep[2] = {(inc[0] - start[0]) / static_cast<float>(chunk), (inc[1] - start[1]) / static_cast<float>(chunk)};
            float stepInc[2] = {start[0], start[1]};
            const float leftStep = (panLeft - fromLeft) / static_cast<float>(chunk);
            const float rightStep = (panRight - fromRight) / static_cast<float>(chunk);
            float gainLeft = fromLeft, gainRight = fromRight;
            const bool filtered = s.filterType != bypass && s.filterType != sampleRate;
            for (unsigned int i = 0; i < chunk; ++i) {
                const bool gateOn = gate > 0;
                if (gateOn)
                    --gate;
                env[0].tick(gateOn, rate);
                const float amp = env[1].tick(gateOn, rate);

                stepInc[0] += incStep[0];
                stepInc[1] += incStep[1];
                const float dt1 = std::min(stepInc[0] * phaseToUnit, 0.49f);
                const float dt2 = std::min(stepInc[1] * phaseToUnit, 0.49f);

                const float o2 = oscillator(1, 0u, dt2);
                phase[1] += static_cast<std::uint32_t>(stepInc[1]);
                const float o1 = oscillator(0, fmDepth > 0.0f ? cyclesToPhase(o2 * fmDepth) : 0u, dt1);
                phase[0] += static_cast<std::uint32_t>(stepInc[0]);

                // the mixer saturates above 100 %
                float x = saturate(o1 * level1 + o2 * level2 + o1 * o2 * ringLevel);

                if (crackMix > 0.0f && crackLeft != 0) {
                    x *= 1.0f - crackMix * crackPhase;  // a falling saw: full at each cycle's start
                    crackPhase += crackInc;
                    if (crackPhase >= 1.0f) {
                        crackPhase -= 1.0f;
                        if (crackLeft > 0)
                            --crackLeft;
                    }
                }

                if (filtered) {
                    if (damping < 0.0f) {
                        // ringing on by itself: the damping grows with the swing, which holds it steady
                        const float k = damping + 0.5f * low1 * low1;
                        a1 = 1.0f / (1.0f + filterG * (filterG + k));
                        a2 = filterG * a1;
                        a3 = filterG * a2;
                    }
                    const float v3 = x - low2;
                    float v1 = a1 * low1 + a2 * v3;
                    const float v2 = low2 + a2 * low1 + a3 * v3;
                    low1 = 2.0f * v1 - low1;
                    low2 = 2.0f * v2 - low2;
                    switch (s.filterType) {
                    case lowPass: x = v2; break;
                    case bandPass: x = v1; break;
                    case highPass: x = x - damping * v1 - v2; break;
                    case notch: x = x - damping * v1; break;
                    case shelf:
                        // below 64 a high shelf, above it a low shelf, up to 12 dB
                        x = s.reso + current.reso * 64.0f < 64.0f ? x + (boost - 1.0f) * (x - damping * v1 - v2) : x + (boost - 1.0f) * v2;
                        break;
                    case bell: x = x + (boost - 1.0f) * damping * v1; break;
                    default: break;
                    }
                } else if (s.filterType == sampleRate) {
                    holdPhase += holdInc;
                    if (holdPhase >= 1.0f) {
                        holdPhase -= 1.0f;
                        holdValue = x;
                    }
                    x = holdValue;
                }

                if (driveGain > 0.0f)
                    x = saturate(x * driveGain);
                x *= amp * volMod * volGain * current.level * outputGain;

                last = x;
                gainLeft += leftStep;
                gainRight += rightStep;
                left[i] += x * gainLeft + declick * lastLeft;
                right[i] += x * gainRight + declick * lastRight;
                declick *= declickCoef;
            }
            if (env[1].stage == Envelope::Stage::idle) {
                active = false;
                declick = 0.0f;
                last = 0.0f;
            }
        }
        left += chunk;
        right += chunk;
        frames -= chunk;
    }
}
