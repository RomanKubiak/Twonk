#include "DrumSynth.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>

/// @file DrumSynth.cpp
/// @brief Drum voices: oscillators, FM, ring modulation, noise, filter and envelopes.

namespace {

constexpr float pi = 3.14159265358979f;
constexpr float phaseToUnit = 1.0f / 4294967296.0f;  ///< A 32-bit phase as a fraction of a cycle.
constexpr unsigned int controlFrames = 16;           ///< Frames between pitch and filter updates.
constexpr float silence = 1e-4f;                     ///< Where an envelope counts as finished.
constexpr float minAmpAttack = 0.0002f;              ///< Seconds; keeps the attack from clicking.
constexpr float declickSeconds = 0.001f;             ///< Decay constant of a cut-off voice's last value.
constexpr float clickHz = 2500.0f;                   ///< Pitch of the click transient.
constexpr float clickSeconds = 0.004f;               ///< Decay of the click transient, to -60 dB.
constexpr float maxDeviation = 4.0f;                 ///< Phase modulation depth at full amount, in cycles.
constexpr float maxFeedback = 0.5f;                  ///< Modulator feedback at full amount, in cycles.
constexpr float maxDriveGain = 24.0f;                ///< Extra gain into the saturator at full drive.
constexpr float outputGain = 0.8f;                   ///< Leaves room for several voices at once.
constexpr float digitalClockRatio = 16.0f;            ///< Digital noise is clocked this far above the pitch.
constexpr float minGapSeconds = 0.002f;              ///< Noise burst spacing at the bottom of its range.
constexpr float maxGapSeconds = 0.05f;               ///< Noise burst spacing at the top of its range.

enum Shape { shapeSine, shapeTriangle, shapeSaw, shapeSquare, shapePulse, shapeMetal };
constexpr int shapeModNoise = 4;  ///< The FM modulator's fifth option replaces the pulse with noise.
enum NoiseType { noiseWhite, noisePink, noiseDigital, noiseCrackle };
enum FilterType { filterOff, filterLow, filterHigh, filterBand };

/// Ratios of the six square waves of the metal shape: the clangorous cluster of analog hi-hats.
constexpr std::array<float, 6> metalRatios{1.0f, 1.4826f, 1.8f, 2.5456f, 2.63f, 3.8968f};

using Info = DrumSynth::ParamInfo;
using Curve = DrumSynth::Curve;

const std::vector<std::string> oscShapes{"SIN", "TRI", "SAW", "SQR", "PLS", "MTL"};
const std::vector<std::string> modShapes{"SIN", "TRI", "SAW", "SQR", "NOISE"};
const std::vector<std::string> ringShapes{"SIN", "TRI", "SAW", "SQR"};
const std::vector<std::string> noiseTypes{"WHITE", "PINK", "DIGI", "CRACK"};
const std::vector<std::string> filterTypes{"OFF", "LP", "HP", "BP"};

Info plainReal(const char* id, const char* label, float def)
{
    return Info{id, label, ParamKind::real, 0.0f, 1.0f, def, Curve::plain, 0.0f, 0.0f, {}};
}

Info curved(const char* id, const char* label, float def, Curve curve, float low, float high)
{
    return Info{id, label, ParamKind::real, 0.0f, 1.0f, def, curve, low, high, {}};
}

Info bipolar(const char* id, const char* label, Curve curve, float range)
{
    return Info{id, label, ParamKind::real, -1.0f, 1.0f, 0.0f, curve, 0.0f, range, {}};
}

Info choice(const char* id, const char* label, const std::vector<std::string>& options)
{
    return Info{id, label, ParamKind::option, 0.0f, static_cast<float>(options.size() - 1), 0.0f, Curve::plain, 0.0f, 0.0f, options};
}

/// @brief The parameters, in @ref DrumSynth::Param order.
const std::vector<Info>& paramTable()
{
    static const std::vector<Info> table{
        choice("osc.shape", "SHAPE", oscShapes),
        curved("osc.pitch", "PITCH", 0.25f, Curve::frequency, 20.0f, 20480.0f),
        plainReal("osc.level", "LEVEL", 1.0f),
        curved("osc.decay", "DECAY", 1.0f, Curve::openSeconds, 0.0f, 4.0f),
        bipolar("pitch.amount", "AMOUNT", Curve::semitones, 48.0f),
        curved("pitch.attack", "ATTACK", 0.0f, Curve::seconds, 0.0f, 1.0f),
        curved("pitch.decay", "DECAY", 0.3f, Curve::seconds, 0.0f, 2.0f),
        plainReal("pitch.sustain", "SUSTAIN", 0.0f),
        curved("pitch.release", "RELEASE", 0.2f, Curve::seconds, 0.0f, 2.0f),
        curved("amp.attack", "ATTACK", 0.0f, Curve::seconds, 0.0f, 1.0f),
        curved("amp.decay", "DECAY", 0.5f, Curve::seconds, 0.0f, 4.0f),
        plainReal("amp.sustain", "SUSTAIN", 0.0f),
        curved("amp.release", "RELEASE", 0.2f, Curve::seconds, 0.0f, 4.0f),
        choice("fm.shape", "SHAPE", modShapes),
        curved("fm.ratio", "RATIO", 0.5f, Curve::ratio, 0.25f, 16.0f),
        plainReal("fm.amount", "AMOUNT", 0.0f),
        curved("fm.decay", "DECAY", 0.4f, Curve::openSeconds, 0.0f, 2.0f),
        plainReal("fm.feedback", "FEEDBACK", 0.0f),
        choice("ring.shape", "SHAPE", ringShapes),
        curved("ring.ratio", "RATIO", 0.5f, Curve::ratio, 0.25f, 16.0f),
        plainReal("ring.amount", "AMOUNT", 0.0f),
        choice("noise.type", "TYPE", noiseTypes),
        plainReal("noise.level", "LEVEL", 0.0f),
        plainReal("noise.tone", "TONE", 0.5f),
        curved("noise.decay", "DECAY", 0.4f, Curve::openSeconds, 0.0f, 4.0f),
        Info{"noise.bursts", "BURSTS", ParamKind::integer, 1.0f, 8.0f, 1.0f, Curve::plain, 0.0f, 0.0f, {}},
        plainReal("noise.gap", "GAP", 0.2f),
        plainReal("click", "CLICK", 0.0f),
        choice("filter.type", "TYPE", filterTypes),
        curved("filter.cutoff", "CUTOFF", 1.0f, Curve::frequency, 20.0f, 20000.0f),
        plainReal("filter.reso", "RESO", 0.0f),
        bipolar("filter.env", "ENV", Curve::octaves, 7.0f),
        curved("filter.decay", "DECAY", 0.4f, Curve::seconds, 0.0f, 4.0f),
        plainReal("drive", "DRIVE", 0.0f),
    };
    return table;
}

/// @brief What @p value of parameter @p info controls, in Hz, seconds, a ratio, semitones or octaves.
float physicalValue(const Info& info, float value)
{
    switch (info.curve) {
    case Curve::frequency:
    case Curve::ratio:
        return info.low * std::pow(info.high / info.low, value);
    case Curve::seconds:
    case Curve::openSeconds:
        return value * value * value * info.high;
    case Curve::semitones:
    case Curve::octaves:
        return value * info.high;
    case Curve::plain:
        break;
    }
    return value;
}

/// @brief A one-pole coefficient that falls to -60 dB in @p seconds.
float decayCoefficient(float seconds, float rate)
{
    return seconds > 0.0f ? std::exp(-6.9077553f / (seconds * rate)) : 0.0f;
}

/// @brief As @ref decayCoefficient, for an @ref DrumSynth::Curve::openSeconds parameter.
float openCoefficient(const Info& info, float value, float rate)
{
    return value >= 0.995f ? 1.0f : decayCoefficient(physicalValue(info, value), rate);
}

/// @brief One period of a sine, with a guard point for the interpolation.
struct SineTable {
    static constexpr int bits = 10;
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

/// @brief One sample of a basic waveform at @p phase, @p dt being its increment per sample in cycles.
inline float waveAt(int shape, std::uint32_t phase, float dt)
{
    const float t = static_cast<float>(phase) * phaseToUnit;
    switch (shape) {
    case shapeTriangle:
        return t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
    case shapeSaw:
        return 2.0f * t - 1.0f - polyBlep(t, dt);
    case shapeSquare:
        return (t < 0.5f ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(wrap(t + 0.5f), dt);
    case shapePulse: {
        constexpr float width = 0.2f;
        // the +0.6 removes the DC of a 20 % pulse, the scale brings the peak back to 1
        return 0.625f * ((t < width ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(wrap(t + 1.0f - width), dt) + 0.6f);
    }
    default:
        return sineAt(phase);
    }
}

/// @brief A cycle count as the 32-bit phase offset it adds.
inline std::uint32_t cyclesToPhase(float cycles)
{
    return static_cast<std::uint32_t>(static_cast<std::int64_t>(cycles * 4294967296.0f));
}

/// @brief Attack (linear), decay and release (exponential); see @ref DrumSynth about the gate.
struct Adsr {
    enum class Stage { idle, attack, decay, sustain, release };
    Stage stage = Stage::idle;   ///< Where the envelope is.
    float value = 0.0f;          ///< Current output.
    float attackStep = 1.0f;     ///< Added per sample while attacking.
    float decayCoef = 0.0f;      ///< One-pole coefficient of the decay.
    float sustainLevel = 0.0f;   ///< Level the decay falls to.
    float releaseCoef = 0.0f;    ///< One-pole coefficient of the release.

    void start()
    {
        value = 0.0f;
        stage = Stage::attack;
    }

    inline float tick(bool gate)
    {
        switch (stage) {
        case Stage::idle:
            break;
        case Stage::attack:
            value += attackStep;
            if (value >= 1.0f) {
                value = 1.0f;
                stage = Stage::decay;
            }
            break;
        case Stage::decay:
            value = sustainLevel + (value - sustainLevel) * decayCoef;
            if (value - sustainLevel < silence) {
                value = sustainLevel;
                stage = sustainLevel > silence ? Stage::sustain : Stage::idle;
            }
            break;
        case Stage::sustain:
            if (!gate)
                stage = Stage::release;
            break;
        case Stage::release:
            value *= releaseCoef;
            if (value < silence) {
                value = 0.0f;
                stage = Stage::idle;
            }
            break;
        }
        return value;
    }
};

/// @brief One drum voice. Everything runs on the audio thread except writes to @ref params.
struct Voice {
    static constexpr std::size_t maxHitsPerBlock = 32;

    /// @brief A hit waiting for its frame in the current block.
    struct Queued {
        DrumSynth::Hit hit;
        unsigned int frame = 0;
    };

    std::array<std::atomic<float>, DrumSynth::paramCount> params;
    std::array<Queued, maxHitsPerBlock> queued;
    std::size_t queuedCount = 0;

    float rate = 48000.0f;
    DrumSynth::Hit current;
    std::uint32_t gate = 0;

    // set up by configure() from the parameters
    int shape = shapeSine, modShape = shapeSine, ringShapeValue = shapeSine, noiseKind = noiseWhite, filterKind = filterOff;
    float baseHz = 100.0f, oscGain = 1.0f, toneCoef = 1.0f, pitchSemitones = 0.0f;
    float modRatio = 1.0f, modAmount = 0.0f, modCoef = 1.0f, modFeedback = 0.0f;
    float ringFactor = 1.0f, ringMix = 0.0f;
    float noiseGain = 0.0f, noiseCoef = 1.0f, burstCoef = 1.0f, noiseLowCoef = 1.0f;
    bool noiseHighPass = false;
    int bursts = 1;
    std::uint32_t burstFrames = 1;
    float clickGain = 0.0f, clickCoef = 0.0f, clickInc = 0.0f;
    float cutoffHz = 20000.0f, damping = 2.0f, filterOctaves = 0.0f, filterCoef = 0.0f;
    float driveGain = 0.0f;
    float declickCoef = 0.0f;

    Adsr amp, pitch;
    float toneEnv = 0.0f, noiseEnv = 0.0f, modEnv = 0.0f, filterEnvValue = 0.0f, clickEnv = 0.0f;
    int burstsLeft = 0;
    std::uint32_t burstTimer = 0;

    std::uint32_t phase = 0, modPhase = 0, ringPhase = 0, clickPhase = 0, digitalPhase = 0;
    std::array<std::uint32_t, metalRatios.size()> metalPhases{};
    float modLast = 0.0f, modPrevious = 0.0f;
    float inc = 0.0f;  ///< Oscillator phase increment per sample, as 32-bit phase.

    std::uint32_t noiseState = 0x2F6E2B1Au;
    std::uint32_t digitalState = 0x7FFFu;
    float digitalValue = 1.0f;
    float pink0 = 0.0f, pink1 = 0.0f, pink2 = 0.0f;
    float noiseLow = 0.0f;
    float low1 = 0.0f, low2 = 0.0f;  ///< Filter integrators.
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;  ///< Filter coefficients.

    float last = 0.0f;     ///< Last output sample.
    float declick = 0.0f;  ///< Remainder of a cut-off sound, faded out under the new one.

    Voice()
    {
        const std::vector<Info>& table = paramTable();
        for (std::size_t p = 0; p < params.size(); ++p)
            params[p].store(table[p].def, std::memory_order_relaxed);
    }

    float param(int which) const { return params[static_cast<std::size_t>(which)].load(std::memory_order_relaxed); }
    int option(int which) const { return static_cast<int>(param(which) + 0.5f); }
    float physical(int which) const { return physicalValue(paramTable()[static_cast<std::size_t>(which)], param(which)); }

    /// @brief @p which plus the hit's decay offset, unless it is set to never decay.
    float decayValue(int which) const
    {
        const float value = param(which);
        return value >= 0.995f ? value : std::clamp(value + current.decay, 0.0f, 0.99f);
    }

    /// @brief Read the parameters: once a block while sounding, and on each hit.
    void configure()
    {
        using S = DrumSynth;
        const std::vector<Info>& table = paramTable();
        auto seconds = [&](int which, float value) { return physicalValue(table[static_cast<std::size_t>(which)], value); };
        auto open = [&](int which) { return openCoefficient(table[static_cast<std::size_t>(which)], decayValue(which), rate); };

        shape = option(S::oscShape);
        baseHz = physical(S::oscPitch);
        const float level = param(S::oscLevel);
        oscGain = level * level;
        toneCoef = open(S::oscDecay);

        pitchSemitones = physical(S::pitchAmount);
        pitch.attackStep = 1.0f / std::max(1.0f, physical(S::pitchAttack) * rate);
        pitch.decayCoef = decayCoefficient(physical(S::pitchDecay), rate);
        pitch.sustainLevel = param(S::pitchSustain);
        pitch.releaseCoef = decayCoefficient(physical(S::pitchRelease), rate);

        amp.attackStep = 1.0f / (std::max(minAmpAttack, physical(S::ampAttack)) * rate);
        amp.decayCoef = decayCoefficient(seconds(S::ampDecay, decayValue(S::ampDecay)), rate);
        amp.sustainLevel = param(S::ampSustain);
        amp.releaseCoef = decayCoefficient(physical(S::ampRelease), rate);

        modShape = option(S::fmShape);
        modRatio = physical(S::fmRatio);
        const float amount = param(S::fmAmount);
        modAmount = amount * amount * maxDeviation;
        modCoef = open(S::fmDecay);
        modFeedback = param(S::fmFeedback) * maxFeedback;

        ringShapeValue = option(S::ringShape);
        ringFactor = physical(S::ringRatio);
        ringMix = param(S::ringAmount);

        noiseKind = option(S::noiseType);
        const float noise = param(S::noiseLevel);
        noiseGain = noise * noise;
        noiseCoef = open(S::noiseDecay);
        bursts = std::clamp(option(S::noiseBursts), 1, 8);
        const float gapSeconds = minGapSeconds + param(S::noiseGap) * (maxGapSeconds - minGapSeconds);
        burstFrames = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(gapSeconds * rate));
        burstCoef = decayCoefficient(gapSeconds * 0.8f, rate);

        // the bottom half of the tone control darkens the noise, the top half thins it
        const float tone = param(S::noiseTone);
        noiseHighPass = tone > 0.5f;
        const float toneHz = noiseHighPass ? 20.0f * std::pow(2.0f, (tone - 0.5f) * 18.0f)
                                           : 200.0f * std::pow(2.0f, tone * 13.2f);
        noiseLowCoef = 1.0f - std::exp(-2.0f * pi * toneHz / rate);

        const float clickLevel = param(S::click);
        clickGain = clickLevel * clickLevel;
        clickCoef = decayCoefficient(clickSeconds, rate);
        clickInc = clickHz / rate * 4294967296.0f;

        filterKind = option(S::filterType);
        const float cutoff = std::clamp(param(S::filterCutoff) + current.cutoff, 0.0f, 1.0f);
        cutoffHz = physicalValue(table[S::filterCutoff], cutoff);
        const float reso = std::clamp(param(S::filterReso) + current.reso, 0.0f, 1.0f);
        damping = 2.0f - 1.94f * reso;
        filterOctaves = physical(S::filterEnv);
        filterCoef = decayCoefficient(physical(S::filterDecay), rate);

        const float driveAmount = param(S::drive);
        driveGain = driveAmount * driveAmount * maxDriveGain;
        declickCoef = std::exp(-1.0f / (declickSeconds * rate));
    }

    void start(const DrumSynth::Hit& hit)
    {
        current = hit;
        configure();
        declick = last;
        gate = hit.gate;
        amp.start();
        pitch.start();
        toneEnv = noiseEnv = modEnv = filterEnvValue = clickEnv = 1.0f;
        burstsLeft = bursts - 1;
        burstTimer = burstFrames;
        phase = modPhase = ringPhase = clickPhase = digitalPhase = 0;
        metalPhases.fill(0);
        modLast = modPrevious = 0.0f;
        pink0 = pink1 = pink2 = 0.0f;
        noiseLow = low1 = low2 = 0.0f;
        inc = phaseIncrement();
    }

    /// @brief The oscillator's phase increment now.
    float phaseIncrement() const
    {
        const float semitones = pitch.value * pitchSemitones + current.pitch;
        const float hz = std::min(baseHz * std::pow(2.0f, semitones / 12.0f), rate * 0.45f);
        return std::max(hz, 0.1f) / rate * 4294967296.0f;
    }

    void updateFilter()
    {
        const float octaves = filterEnvValue * filterOctaves;
        const float hz = std::clamp(octaves != 0.0f ? cutoffHz * std::pow(2.0f, octaves) : cutoffHz, 20.0f, rate * 0.45f);
        const float g = std::tan(pi * hz / rate);
        a1 = 1.0f / (1.0f + g * (g + damping));
        a2 = g * a1;
        a3 = g * a2;
    }

    inline float nextWhite()
    {
        noiseState ^= noiseState << 13;
        noiseState ^= noiseState >> 17;
        noiseState ^= noiseState << 5;
        return static_cast<float>(static_cast<std::int32_t>(noiseState)) * (1.0f / 2147483648.0f);
    }

    inline float nextNoise(std::uint32_t digitalInc)
    {
        switch (noiseKind) {
        case noisePink: {
            const float white = nextWhite();
            pink0 = 0.99765f * pink0 + white * 0.0990460f;
            pink1 = 0.96300f * pink1 + white * 0.2965164f;
            pink2 = 0.57000f * pink2 + white * 1.0526913f;
            return (pink0 + pink1 + pink2 + white * 0.1848f) * 0.25f;
        }
        case noiseDigital: {
            // a short 15-bit shift register, clocked from the oscillator pitch: tuned, metallic noise
            const std::uint32_t before = digitalPhase;
            digitalPhase += digitalInc;
            if (digitalPhase < before) {
                const std::uint32_t bit = (digitalState ^ (digitalState >> 6)) & 1u;
                digitalState = (digitalState >> 1) | (bit << 14);
                digitalValue = (digitalState & 1u) != 0 ? 1.0f : -1.0f;
            }
            return digitalValue;
        }
        case noiseCrackle: {
            const float white = nextWhite();
            return (noiseState & 0x3Fu) == 0u ? (white < 0.0f ? -1.0f : 1.0f) : 0.0f;
        }
        default:
            return nextWhite();
        }
    }

    bool sounding() const
    {
        return amp.stage != Adsr::Stage::idle || std::fabs(declick) > 1e-5f;
    }

    /// @brief Render @p frames samples into @p out.
    void process(float* out, unsigned int frames)
    {
        while (frames > 0) {
            const unsigned int chunk = std::min(frames, controlFrames);
            if (amp.stage == Adsr::Stage::idle) {
                for (unsigned int i = 0; i < chunk; ++i) {
                    out[i] = declick;
                    declick *= declickCoef;
                }
                last = 0.0f;
            } else {
                renderChunk(out, chunk);
            }
            out += chunk;
            frames -= chunk;
        }
    }

    void renderChunk(float* out, unsigned int chunk)
    {
        const float target = phaseIncrement();
        const float incStep = (target - inc) / static_cast<float>(chunk);
        if (filterKind != filterOff)
            updateFilter();
        const bool metal = shape == shapeMetal;
        const bool modulated = modAmount > 0.0f || modFeedback > 0.0f;
        const bool ringing = ringMix > 0.0f;
        const bool noisy = noiseGain > 0.0f;

        for (unsigned int i = 0; i < chunk; ++i) {
            inc += incStep;
            const std::uint32_t phaseStep = static_cast<std::uint32_t>(inc);
            const float dt = std::min(inc * phaseToUnit, 0.49f);
            const bool gateOn = gate > 0;
            if (gateOn)
                --gate;
            const float ampValue = amp.tick(gateOn);
            pitch.tick(gateOn);

            std::uint32_t offset = 0;
            if (modulated) {
                const float modDt = std::min(dt * modRatio, 0.49f);
                float modulator;
                if (modShape == shapeModNoise) {
                    modulator = nextWhite();
                } else {
                    const float fed = 0.5f * (modLast + modPrevious) * modFeedback;
                    modulator = waveAt(modShape, modPhase + cyclesToPhase(fed), modDt);
                }
                modPrevious = modLast;
                modLast = modulator;
                modPhase += static_cast<std::uint32_t>(modDt * 4294967296.0f);
                offset = cyclesToPhase(modulator * modAmount * modEnv);
                modEnv *= modCoef;
            }

            float tone;
            if (metal) {
                tone = 0.0f;
                for (std::size_t m = 0; m < metalPhases.size(); ++m) {
                    tone += static_cast<std::int32_t>(metalPhases[m] + offset) < 0 ? -1.0f : 1.0f;
                    metalPhases[m] += static_cast<std::uint32_t>(static_cast<float>(phaseStep) * metalRatios[m]);
                }
                tone *= 1.0f / static_cast<float>(metalPhases.size()) * 1.8f;
            } else {
                tone = waveAt(shape, phase + offset, dt);
            }
            phase += phaseStep;

            if (ringing) {
                const float ringDt = std::min(dt * ringFactor, 0.49f);
                const float ring = waveAt(ringShapeValue, ringPhase, ringDt);
                ringPhase += static_cast<std::uint32_t>(ringDt * 4294967296.0f);
                tone *= 1.0f - ringMix + ringMix * ring;
            }

            float x = tone * oscGain * toneEnv;
            toneEnv *= toneCoef;

            if (noisy) {
                const float raw = nextNoise(static_cast<std::uint32_t>(std::min(inc * digitalClockRatio, 4.29e9f)));
                noiseLow += noiseLowCoef * (raw - noiseLow);
                x += (noiseHighPass ? raw - noiseLow : noiseLow) * noiseGain * noiseEnv;
            }
            if (burstsLeft > 0) {
                noiseEnv *= burstCoef;
                if (--burstTimer == 0) {
                    noiseEnv = 1.0f;
                    burstTimer = burstFrames;
                    --burstsLeft;
                }
            } else {
                noiseEnv *= noiseCoef;
            }

            if (filterKind != filterOff) {
                const float v3 = x - low2;
                const float v1 = a1 * low1 + a2 * v3;
                const float v2 = low2 + a2 * low1 + a3 * v3;
                low1 = 2.0f * v1 - low1;
                low2 = 2.0f * v2 - low2;
                x = filterKind == filterLow ? v2 : filterKind == filterBand ? v1 : x - damping * v1 - v2;
            }
            filterEnvValue *= filterCoef;

            x *= ampValue;

            if (clickGain > 0.0f) {
                x += sineAt(clickPhase) * clickGain * clickEnv;
                clickPhase += static_cast<std::uint32_t>(clickInc);
                clickEnv *= clickCoef;
            }

            x *= current.level;
            if (driveGain > 0.0f) {
                const float pushed = std::clamp(x * (1.0f + driveGain), -3.0f, 3.0f);
                x = pushed * (27.0f + pushed * pushed) / (27.0f + 9.0f * pushed * pushed);
            }
            x *= outputGain;

            last = x;
            out[i] = x + declick;
            declick *= declickCoef;
        }
    }
};

}  // namespace

/// @brief The voices, their channel gains and meters.
struct DrumSynth::Impl {
    /// @brief One voice's channel gain.
    struct Mix {
        std::atomic<float> targetLeft{1.0f};   ///< Wanted left gain.
        std::atomic<float> targetRight{1.0f};  ///< Wanted right gain.
        float left = 1.0f;                     ///< Current left gain (audio thread).
        float right = 1.0f;                    ///< Current right gain (audio thread).
    };

    static constexpr std::size_t scratchFrames = 8192;
    std::array<Voice, voiceCount> voices;
    std::array<Mix, voiceCount> mix;
    std::array<LevelMeter, voiceCount> meters;
    std::vector<float> mono = std::vector<float>(scratchFrames);
    std::vector<float> left = std::vector<float>(scratchFrames);
    std::vector<float> right = std::vector<float>(scratchFrames);
};

DrumSynth::DrumSynth() : impl(std::make_unique<Impl>()) {}

DrumSynth::~DrumSynth() = default;

const DrumSynth::ParamInfo& DrumSynth::info(int param)
{
    return paramTable()[static_cast<std::size_t>(std::clamp(param, 0, paramCount - 1))];
}

float DrumSynth::valueFor(int param, float physical)
{
    const ParamInfo& p = info(param);
    switch (p.curve) {
    case Curve::frequency:
    case Curve::ratio:
        return std::clamp(std::log(physical / p.low) / std::log(p.high / p.low), 0.0f, 1.0f);
    case Curve::seconds:
    case Curve::openSeconds:
        return std::clamp(std::cbrt(physical / p.high), 0.0f, 1.0f);
    case Curve::semitones:
    case Curve::octaves:
        return std::clamp(physical / p.high, -1.0f, 1.0f);
    case Curve::plain:
        break;
    }
    return physical;
}

void DrumSynth::valueText(int param, float value, char* out, std::size_t size)
{
    const ParamInfo& p = info(param);
    const float x = physicalValue(p, value);
    const double shown = static_cast<double>(x);
    switch (p.curve) {
    case Curve::frequency:
        if (x >= 1000.0f)
            std::snprintf(out, size, "%.1fk", shown / 1000.0);
        else
            std::snprintf(out, size, "%.0fHz", shown);
        return;
    case Curve::ratio:
        std::snprintf(out, size, "x%.2f", shown);
        return;
    case Curve::openSeconds:
        if (value >= 0.995f) {
            std::snprintf(out, size, "OPEN");
            return;
        }
        [[fallthrough]];
    case Curve::seconds:
        if (x >= 1.0f)
            std::snprintf(out, size, "%.2fs", shown);
        else
            std::snprintf(out, size, "%.0fms", shown * 1000.0);
        return;
    case Curve::semitones:
        std::snprintf(out, size, "%+.0fst", shown);
        return;
    case Curve::octaves:
        std::snprintf(out, size, "%+.1foc", shown);
        return;
    case Curve::plain:
        break;
    }
    if (p.kind == ParamKind::real)
        std::snprintf(out, size, "%.0f%%", (value - p.min) / (p.max - p.min) * 100.0);
    else
        std::snprintf(out, size, "%.0f", static_cast<double>(value));
}

void DrumSynth::setSampleRate(unsigned int rate)
{
    if (rate == 0)
        return;
    for (Voice& voice : impl->voices)
        voice.rate = static_cast<float>(rate);
    for (LevelMeter& meter : impl->meters)
        meter.setSampleRate(rate);
}

void DrumSynth::setParam(int voice, int param, float value)
{
    if (voice >= 0 && voice < voiceCount && param >= 0 && param < paramCount)
        impl->voices[static_cast<std::size_t>(voice)].params[static_cast<std::size_t>(param)].store(value, std::memory_order_relaxed);
}

void DrumSynth::hit(int voice, const Hit& hit, unsigned int frame)
{
    if (voice < 0 || voice >= voiceCount)
        return;
    Voice& v = impl->voices[static_cast<std::size_t>(voice)];
    if (v.queuedCount < v.queued.size())
        v.queued[v.queuedCount++] = Voice::Queued{hit, frame};
}

void DrumSynth::setMix(int voice, float gainLeft, float gainRight)
{
    if (voice < 0 || voice >= voiceCount)
        return;
    impl->mix[static_cast<std::size_t>(voice)].targetLeft.store(gainLeft, std::memory_order_relaxed);
    impl->mix[static_cast<std::size_t>(voice)].targetRight.store(gainRight, std::memory_order_relaxed);
}

LevelMeter::Reading DrumSynth::level(int voice) const
{
    return voice >= 0 && voice < voiceCount ? impl->meters[static_cast<std::size_t>(voice)].read() : LevelMeter::Reading{};
}

void DrumSynth::render(float* output, unsigned int frameCount, unsigned int channels)
{
    if (frameCount == 0)
        return;
    if (impl->mono.size() < frameCount) {
        impl->mono.resize(frameCount);
        impl->left.resize(frameCount);
        impl->right.resize(frameCount);
    }

    for (std::size_t index = 0; index < impl->voices.size(); ++index) {
        Voice& voice = impl->voices[index];
        float* mono = impl->mono.data();

        if (voice.queuedCount > 0 || voice.sounding()) {
            voice.configure();
            unsigned int position = 0;
            for (std::size_t h = 0; h < voice.queuedCount; ++h) {
                const unsigned int frame = std::min(voice.queued[h].frame, frameCount);
                if (frame > position) {
                    voice.process(mono + position, frame - position);
                    position = frame;
                }
                voice.start(voice.queued[h].hit);
            }
            voice.queuedCount = 0;
            voice.process(mono + position, frameCount - position);
        } else {
            std::fill(mono, mono + frameCount, 0.0f);
        }

        // the channel fader, ramped across the block so a moving fader does not click
        Impl::Mix& mix = impl->mix[index];
        const float targetLeft = mix.targetLeft.load(std::memory_order_relaxed);
        const float targetRight = mix.targetRight.load(std::memory_order_relaxed);
        const float stepLeft = (targetLeft - mix.left) / static_cast<float>(frameCount);
        const float stepRight = (targetRight - mix.right) / static_cast<float>(frameCount);
        for (unsigned int frame = 0; frame < frameCount; ++frame) {
            mix.left += stepLeft;
            mix.right += stepRight;
            impl->left[frame] = mono[frame] * mix.left;
            impl->right[frame] = mono[frame] * mix.right;
        }
        mix.left = targetLeft;
        mix.right = targetRight;
        impl->meters[index].process(impl->left.data(), impl->right.data(), frameCount, 1);

        for (unsigned int frame = 0; frame < frameCount; ++frame) {
            float* out = output + static_cast<std::size_t>(frame) * channels;
            out[0] += impl->left[frame];
            if (channels > 1)
                out[1] += impl->right[frame];
        }
    }
}
