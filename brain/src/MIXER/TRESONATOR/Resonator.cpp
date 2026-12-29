#include "Resonator.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

/// @file Resonator.cpp
/// @brief The T-RESONATOR's filters, delays and modulation; see Resonator.hpp.

namespace tres {

namespace {

constexpr float pi = 3.14159265f;
constexpr float couplingHz = 12.0f;     ///< The capacitor in every feedback path.
constexpr float rail = 3.0f;            ///< Where the feedback amplifiers clip.
constexpr float resonance = 7.0f;       ///< FEEDBACK full right (a ladder whistles from 4).
constexpr float rumble = 2.5f;          ///< FEEDBACK full left (it swings from 1).
constexpr float mismatch = 0.12f;       ///< No pair is matched: its offset, which makes the whistle's
                                        ///< second harmonic the stronger, as in Jomox's recordings.
constexpr float cross = 2.5f;           ///< MIX full either way.
constexpr float fmOctaves = 5.0f;       ///< FM full, for each unit of the other filter's output.
constexpr float envOctaves = 5.0f;      ///< ENV AMT full.
constexpr float delayIn = 1.5f, delayBack = 1.2f;   ///< DELAY IN and DELAY FEEDBACK full.
constexpr float longest = 1.0f;         ///< The longest delay, seconds.

/// @brief What a transistor pair makes of a signal: straight in the middle, +-1 at the ends; as a
///        factor on it.
inline float bend(float x) { return 1.0f / std::sqrt(1.0f + x * x); }

/// @brief An amplifier clipping softly at @ref rail.
inline float clip(float x) { return x * bend(x * (1.0f / rail)); }

/// @brief 2^x, to a tenth of a percent.
inline float exp2Fast(float x)
{
    x = std::clamp(x, -60.0f, 60.0f);
    const float whole = std::floor(x);
    const float t = x - whole;
    const float part = 1.0f + t * (0.695556f + t * (0.226173f + t * 0.0781455f));
    std::uint32_t bits = static_cast<std::uint32_t>(static_cast<int>(whole) + 127) << 23;
    float power;
    std::memcpy(&power, &bits, sizeof power);
    return power * part;
}

float exponential(float low, float high, float t) { return low * std::pow(high / low, std::clamp(t, 0.0f, 1.0f)); }

// the reverb's delays, ms: no two with a common beat
constexpr std::array<float, 8> smallRoom = {11.3f, 13.9f, 16.7f, 19.1f, 23.3f, 27.1f, 31.7f, 36.7f};
constexpr std::array<float, 8> largeRoom = {29.3f, 37.1f, 43.7f, 53.3f, 61.1f, 71.9f, 83.3f, 97.1f};

}  // namespace

float gainDb(float value) { return 48.0f * (std::clamp(value, 0.0f, 1.0f) - 0.5f); }
float lfoHz(float value) { return exponential(0.15f, 22.0f, value); }
float cutoffHz(float value) { return exponential(20.0f, 18000.0f, value); }

float paraValue(int program, int which, float value, Unit& unit)
{
    unit = Unit::milliseconds;
    const bool first = which == 0;
    switch (program) {
    case chorus:
    case flanger:
        unit = first ? Unit::hertz : Unit::share;
        return first ? exponential(program == chorus ? 0.1f : 0.03f, program == chorus ? 8.0f : 4.0f, value) : std::clamp(value, 0.0f, 1.0f);
    case waveguide1: return exponential(0.6f, 30.0f, value);
    case waveguide2: return first ? exponential(0.6f, 30.0f, value) : exponential(0.3f, 15.0f, value);
    case delay1: return exponential(3.0f, 500.0f, value);
    case delay2: return first ? exponential(3.0f, 1000.0f, value) : exponential(0.6f, 60.0f, value);
    default:
        unit = first ? Unit::hertz : Unit::seconds;
        if (first) return exponential(20.0f, 2000.0f, value);
        return program == reverb1 ? exponential(0.2f, 5.0f, value) : exponential(0.6f, 20.0f, value);
    }
}

void Line::allocate(std::size_t samples)
{
    std::size_t size = 2;
    while (size < samples + 4) size *= 2;
    data.assign(size, 0.0f);
    mask = size - 1;
    at = 0;
}

void Line::clear() { std::fill(data.begin(), data.end(), 0.0f); }

void Ladder::tick(float x, float g, float k, float leak)
{
    // each stage y = s + g (t' y' - t y), t its pair's slope where the stage stands; the last one
    // comes out a straight line of what goes in, so the resonance's loop is solved, not delayed
    const float t0 = bend(x - k * (s[3] - low) + mismatch);
    const float t1 = bend(s[0] - mismatch), t2 = bend(s[1] + mismatch), t3 = bend(s[2] - mismatch), t4 = bend(s[3] + mismatch);
    const float a1 = 1.0f / (1.0f + g * t1), a2 = 1.0f / (1.0f + g * t2), a3 = 1.0f / (1.0f + g * t3), a4 = 1.0f / (1.0f + g * t4);
    const float p1 = a1 * g * t0, p2 = p1 * a2 * g * t1, p3 = p2 * a3 * g * t2, p4 = p3 * a4 * g * t3;
    const float q1 = a1 * s[0], q2 = a2 * (s[1] + g * t1 * q1), q3 = a3 * (s[2] + g * t2 * q2), q4 = a4 * (s[3] + g * t3 * q3);
    const float y4 = (p4 * (x + k * low) + q4) / (1.0f + k * p4);
    const float u = x - k * (y4 - low);
    const float y1 = p1 * u + q1, y2 = p2 * u + q2, y3 = p3 * u + q3;
    s[0] = 2.0f * y1 - s[0];
    s[1] = 2.0f * y2 - s[1];
    s[2] = 2.0f * y3 - s[2];
    s[3] = 2.0f * y4 - s[3];
    low += leak * (y4 - low);
    out = y4 - low;
}

void Resonator::prepare(float sampleRate)
{
    rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
    over = rate < 60000.0f ? 4 : 2;
    const auto samples = [this](float ms) { return static_cast<std::size_t>(ms * 0.001f * rate) + 8; };
    for (Line& l : lines) l.allocate(samples(longest * 1000.0f));
    for (Pipe& p : guides) p.line.allocate(samples(60.0f));
    for (std::size_t i = 0; i < tankLines.size(); ++i) tankLines[i].allocate(samples(largeRoom[i]));
    // a Butterworth of six poles under the sample rate's half
    const float w = 2.0f * pi * 18000.0f / (48000.0f * static_cast<float>(over)), c = std::cos(w);
    constexpr std::array<float, 3> q = {0.51763809f, 0.70710678f, 1.93185165f};
    for (std::size_t i = 0; i < decimate.size(); ++i) {
        const float alpha = std::sin(w) / (2.0f * q[i]), a0 = 1.0f + alpha;
        decimate[i] = {(1.0f - c) * 0.5f / a0, (1.0f - c) / a0, (1.0f - c) * 0.5f / a0, -2.0f * c / a0, (1.0f - alpha) / a0};
    }
    limiter.prepare(rate);
    reset();
}

void Resonator::reset()
{
    for (Line& l : lines) l.clear();
    for (Pipe& p : guides) p.line.clear(), p.damp = p.length = 0.0f;
    for (Line& l : tankLines) l.clear();
    tankLow = {};
    tankHigh = {};
    filters = {};
    lastIn = {};
    decimated = {};
    back = wet = lengths = {};
    sweep = depth = envelope = slow = phase = mod = level = 0.0f;
    hush = 0;
    seed = 1;
    programFade = 1.0f;
    limiter.reset();
    fresh = true;
    now = {};
}

/// @brief The LFO and the envelope on their one knob. Left of the middle the envelope opens and shuts
///        the LFO, which starts again at its top with every attack (so a slow one leaves the envelope
///        alone); right of it the LFO runs by itself.
void Resonator::modulation(float x, float intensity, float rateHz)
{
    const float peak = std::min(std::fabs(x), 1.5f);
    envelope += (peak - envelope) * (peak > envelope ? 1.0f / (0.002f * rate) : 1.0f / (0.15f * rate));
    slow += (envelope - slow) * (1.0f / (0.05f * rate));
    if (hush > 0) --hush;
    if (intensity < 0.0f && hush == 0 && envelope > 0.1f && envelope > 1.4f * slow) {
        phase = 0.0f;
        hush = static_cast<int>(0.03f * rate);
    }
    phase += rateHz / rate;
    if (phase >= 1.0f) phase -= 1.0f;
    const float wave = std::cos(2.0f * pi * phase);
    mod = intensity < 0.0f ? -intensity * std::min(envelope, 1.0f) * (0.5f + 0.5f * wave) : intensity * wave;
}

/// @brief One of the waveguides: a short delay back into itself through a little damping.
float Resonator::pipe(int index, float in, float length, float back_)
{
    Pipe& p = guides[static_cast<std::size_t>(index)];
    const float target = std::clamp(length * 0.001f * rate, 2.0f, 0.06f * rate);
    if (p.length == 0.0f) p.length = target;
    p.length += (target - p.length) * (1.0f / (0.01f * rate));
    const float y = p.line.read(p.length);
    p.damp += 0.6f * (y - p.damp);
    p.line.write(in + back_ * p.damp);
    return y;
}

/// @brief What each of the reverb's delays keeps at a pass, for the program's reverb time.
void Resonator::setDecay(float seconds)
{
    const bool own = program == reverb1 || program == reverb2;
    const auto& room = program == reverb2 ? largeRoom : smallRoom;
    for (std::size_t i = 0; i < decay.size(); ++i) decay[i] = exp2Fast(-9.9658f * room[i] * 0.001f / (own ? seconds : 1.8f));   // 60 dB down after so long
}

/// @brief Eight delays in a ring of mirrors, between a high-pass before and a low-pass in each.
void Resonator::reverb(float inL, float inR, float highPass, float lowPass, bool large, float& outL, float& outR)
{
    const float hp = std::min(2.0f * pi * highPass / rate, 1.0f), lp = std::min(2.0f * pi * lowPass / rate, 1.0f);
    tankHigh[0] += hp * (inL - tankHigh[0]);
    tankHigh[1] += hp * (inR - tankHigh[1]);
    const float in[2] = {inL - tankHigh[0], inR - tankHigh[1]};
    const auto& room = large ? largeRoom : smallRoom;
    std::array<float, tank> y;
    float sum = 0.0f;
    for (std::size_t i = 0; i < y.size(); ++i) {
        tankLow[i] += lp * (tankLines[i].read(room[i] * 0.001f * rate) - tankLow[i]);
        y[i] = tankLow[i] * decay[i];
        sum += y[i];
    }
    sum *= 0.25f;
    outL = outR = 0.0f;
    for (std::size_t i = 0; i < y.size(); ++i) {
        tankLines[i].write(in[i & 1] * 0.5f + y[i] - sum);
        (i & 1 ? outR : outL) += (i & 2 ? -0.7f : 0.7f) * y[i];
    }
}

/// @brief The digital half: both lines fed, the program's outputs into @ref wet.
void Resonator::delays(float inL, float inR, int which, float a, float b)
{
    const float ms = 0.001f * rate;
    float outL = 0.0f, outR = 0.0f;
    const auto glide = [&](int i, float to) {   // a moved time bends the pitch, as a clock would
        float& l = lengths[static_cast<std::size_t>(i)];
        if (l == 0.0f) l = to;
        l += (to - l) * (1.0f / (0.06f * rate));
        return std::max(l, 1.0f);
    };
    depth += (std::fabs(mod) - depth) * (1.0f / (0.02f * rate));
    switch (which) {
    case chorus: {
        sweep += a / rate;
        if (sweep >= 1.0f) sweep -= 1.0f;
        const float swing = (0.6f + 4.4f * depth) / (1.0f + 0.5f * a);   // the faster, the shallower
        const float l = lines[0].read((12.0f + swing * std::sin(2.0f * pi * sweep)) * ms), r = lines[1].read((14.0f + swing * std::cos(2.0f * pi * sweep)) * ms);
        float tailL, tailR;
        reverb(l, r, 120.0f, 6000.0f, false, tailL, tailR);
        outL = 0.6f * (inL + l) + b * tailL;
        outR = 0.6f * (inR + r) + b * tailR;
        lines[0].write(inL);
        lines[1].write(inR);
        break;
    }
    case flanger: {
        sweep += a / rate;
        if (sweep >= 1.0f) sweep -= 1.0f;
        const float swing = 0.6f + 2.6f * depth;
        const float l = lines[0].read((0.4f + swing * (1.0f + std::sin(2.0f * pi * sweep))) * ms);
        const float r = lines[1].read((0.4f + swing * (1.0f - std::sin(2.0f * pi * sweep))) * ms);
        float tailL, tailR;
        reverb(l, r, 120.0f, 6000.0f, false, tailL, tailR);
        outL = 0.6f * (inL + l) + b * tailL;
        outR = 0.6f * (inR + r) + b * tailR;
        lines[0].write(inL + 0.65f * l);
        lines[1].write(inR + 0.65f * r);
        break;
    }
    case waveguide1: {
        const float moved = 5.0f * exp2Fast(2.0f * mod);
        outL = 0.35f * (pipe(0, inL, a, 0.9f) + pipe(2, inL, moved, 0.9f));
        outR = 0.35f * (pipe(1, inR, b, 0.9f) + pipe(3, inR, 1.26f * moved, 0.9f));
        break;
    }
    case waveguide2: {
        const float bent = exp2Fast(0.12f * mod);
        constexpr std::array<float, 3> ratio = {1.0f, 2.0f / 3.0f, 0.5f};   // the pipe, its fifth, its octave
        for (int i = 0; i < 3; ++i) {
            const float by = ratio[static_cast<std::size_t>(i)] * bent;
            outL += 0.28f * pipe(2 * i, inL, a * by, 0.88f);
            outR += 0.28f * pipe(2 * i + 1, inR, b * by, 0.88f);
        }
        break;
    }
    case delay1:
    case delay2:
        outL = lines[0].read(glide(0, a * ms));
        outR = lines[1].read(glide(1, b * ms));
        lines[0].write(inL);
        lines[1].write(inR);
        break;
    default:
        reverb(inL, inR, a, std::min(7000.0f * exp2Fast(3.0f * mod), 0.45f * rate), which == reverb2, outL, outR);
        break;
    }
    wet = {outL * programFade, outR * programFade};
}

void Resonator::process(float* left, float* right, unsigned int frames, const float* values)
{
    now = {};
    for (unsigned int from = 0; from < frames; from += most) part(left + from, right + from, std::min(most, frames - from), values);
}

void Resonator::part(float* left, float* right, unsigned int frames, const float* values)
{
    const float onTo = values[pOn] > 0.5f ? 1.0f : 0.0f, fadeStep = 1.0f / (0.01f * rate);
    if (!fresh && on == 0.0f && onTo == 0.0f) return;   // bypassed: a wire
    if (fresh || on == 0.0f) {                          // switched in: everything starts empty
        const float was = fresh ? onTo : 0.0f;
        reset();
        on = was;
        std::copy(values, values + paramCount, v.begin());
        program = std::clamp(static_cast<int>(std::lround(values[pProgram])), 0, programCount - 1);
        fresh = false;
        if (on == 0.0f && onTo == 0.0f) return;
    }
    std::array<std::array<float, most>, 2> dryBlock;
    std::copy(left, left + frames, dryBlock[0].begin());
    std::copy(right, right + frames, dryBlock[1].begin());
    const int wanted = std::clamp(static_cast<int>(std::lround(values[pProgram])), 0, programCount - 1);
    std::array<float, paramCount> step;
    for (std::size_t i = 0; i < step.size(); ++i) step[i] = (values[i] - v[i]) / static_cast<float>(frames);

    const float high = rate * static_cast<float>(over);
    const float leak = 2.0f * pi * couplingHz / high;
    const float perHz = pi / high;
    const float fast = 1.0f / static_cast<float>(over);
    const float dbToExp = 0.16609640f;   // dB to octaves of gain
    const float rateHz = lfoHz(values[pLfoRate]);
    Unit unit;
    std::array<float, 2> para = {paraValue(program, 0, values[pPara1], unit), paraValue(program, 1, values[pPara2], unit)};
    setDecay(para[1]);

    float held = 1.0f;   // the compressor's gain
    for (unsigned int i = 0; i < frames; ++i) {
        for (std::size_t k = 0; k < step.size(); ++k) v[k] += step[k];
        const float dry[2] = {left[i], right[i]};
        const float gain = exp2Fast(gainDb(v[pGain]) * dbToExp);
        // a breath of noise, so that a filter set to whistle starts by itself
        seed = seed * 1664525u + 1013904223u;
        const float noise = static_cast<float>(static_cast<std::int32_t>(seed)) * 4.6566e-15f;
        const float in[2] = {clip(dry[0] * gain) + noise, clip(dry[1] * gain) - noise};
        const float peak = std::max(std::fabs(dry[0]), std::fabs(dry[1])) * gain;
        now.in = std::max(now.in, peak);
        modulation(peak, std::clamp(v[pIntensity], -1.0f, 1.0f), rateHz);
        now.up = std::max(now.up, mod);
        now.down = std::max(now.down, -mod);

        // the delays: what they make now hears the filters a sample ago
        if (program != wanted) {
            programFade -= fadeStep;
            if (programFade <= 0.0f) {
                programFade = 0.0f;
                program = wanted;
                para = {paraValue(program, 0, values[pPara1], unit), paraValue(program, 1, values[pPara2], unit)};
                setDecay(para[1]);
                for (Line& l : lines) l.clear();
                for (Pipe& p : guides) p.line.clear(), p.damp = p.length = 0.0f;
                for (Line& l : tankLines) l.clear();
                tankLow = {};
                tankHigh = {};
                lengths = {};
            }
        } else {
            programFade = std::min(programFade + fadeStep, 1.0f);
        }
        delays(clip(in[0] + delayBack * v[pDelayFb1] * back[0]), clip(in[1] + delayBack * v[pDelayFb2] * back[1]), program, para[0], para[1]);

        // the filters, several times as fast, each hearing the other
        const float to[2] = {in[0] + delayIn * v[pDelayIn1] * wet[0], in[1] + delayIn * v[pDelayIn2] * wet[1]};
        const float octave[2] = {4.321928f + 9.813781f * v[pCutoff1] + envOctaves * v[pEnv1] * mod,
                                 4.321928f + 9.813781f * v[pCutoff2] + envOctaves * v[pEnv2] * mod};
        const float fm[2] = {fmOctaves * v[pFm21] * v[pFm21], fmOctaves * v[pFm12] * v[pFm12]};
        const float mix[2] = {cross * v[pMix21], cross * v[pMix12]};
        const float fb[2] = {v[pFeedback1], v[pFeedback2]};
        std::array<float, 2> y{};
        for (int n = 1; n <= over; ++n) {
            const float t = fast * static_cast<float>(n);
            const float was[2] = {clip(filters[0].out), clip(filters[1].out)};
            for (std::size_t c = 0; c < 2; ++c) {
                const float other = was[1 - c];
                const float hz = std::clamp(exp2Fast(octave[c] + fm[c] * other), 8.0f, 20000.0f);
                const float w = hz * perHz;
                const float g = w * (1.0f + w * w * (1.0f / 3.0f));
                const float x = lastIn[c] + (to[c] - lastIn[c]) * t + mix[c] * other + (fb[c] < 0.0f ? -rumble * fb[c] * was[c] : 0.0f);
                filters[c].tick(x, g, fb[c] > 0.0f ? resonance * fb[c] : 0.0f, leak);
                float z = filters[c].out;
                for (std::size_t q = 0; q < decimate.size(); ++q) {
                    const Biquad& d = decimate[q];
                    auto& s = decimated[c][q];
                    const float o = d.b0 * z + s[0];
                    s[0] = d.b1 * z - d.a1 * o + s[1];
                    s[1] = d.b2 * z - d.a2 * o;
                    z = o;
                }
                y[c] = z;
            }
        }
        lastIn = {to[0], to[1]};
        back = y;

        // COMP: both sides alike, from a threshold that comes down as the knob goes up
        const float amount = std::clamp(v[pComp], 0.0f, 1.0f);
        const float loud = std::max(std::fabs(y[0]), std::fabs(y[1]));
        level += (loud - level) * (loud > level ? 1.0f / (0.004f * rate) : 1.0f / (0.12f * rate));
        const float threshold = exp2Fast(-4.0f * amount);
        held = 1.0f;
        if (amount > 0.0f && level > threshold) {
            const float ratio = 1.0f + 7.0f * amount;
            held = exp2Fast(-std::log2(level / threshold) * (1.0f - 1.0f / ratio));
        }
        now.reduction = std::min(now.reduction, held);
        const float made = held * exp2Fast(1.5f * amount + v[pLevel] * dbToExp);
        left[i] = dry[0] + (y[0] * made - dry[0]) * v[pMix];
        right[i] = dry[1] + (y[1] * made - dry[1]) * v[pMix];
    }
    std::copy(values, values + paramCount, v.begin());
    now.reduction = std::min(now.reduction, held * limiter.process(left, right, frames));
    for (unsigned int i = 0; i < frames; ++i) {
        on = std::clamp(on + (onTo > 0.5f ? fadeStep : -fadeStep), 0.0f, 1.0f);
        left[i] = dryBlock[0][i] + (left[i] - dryBlock[0][i]) * on;
        right[i] = dryBlock[1][i] + (right[i] - dryBlock[1][i]) * on;
    }
    for (Ladder& f : filters)   // should it ever leave the numbers, it starts again rather than stay silent
        if (!std::isfinite(f.out) || !std::isfinite(f.s[0])) {
            reset();
            std::fill(left, left + frames, 0.0f);
            std::fill(right, right + frames, 0.0f);
            return;
        }
}

}  // namespace tres
