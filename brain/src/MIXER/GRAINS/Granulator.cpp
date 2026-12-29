#include "Granulator.hpp"

#include <algorithm>
#include <cmath>

/// @file Granulator.cpp
/// @brief The GRAINS insert's granulator; see Granulator.hpp. After Boris (GPL v3).

namespace grains {

namespace {

constexpr float pi = 3.14159265f;
constexpr double one = 4294967296.0;   ///< A frame, in a grain's reading position.

}  // namespace

float lengthMs(float value) { return 20.0f * std::pow(100.0f, std::clamp(value, 0.0f, 1.0f)); }

float grainsPerSecond(float density, float ms) { return (41.4268f * std::exp(-0.001f * ms) - 0.60651f) * std::clamp(density, 0.04f, 1.0f); }

double beatsPerGrain(int note, int rhythm)
{
    constexpr double whole[3] = {4.0, 6.0, 8.0 / 3.0};
    return whole[std::clamp(rhythm, 0, 2)] / static_cast<double>(1 << (6 - std::clamp(note, 0, 6)));
}

float envelope(float shape, float x)
{
    // three shapes, their peaks at 8, 50 and 92 %; between two, the peak moves and the sides blend
    constexpr float peaks[3] = {0.075f, 0.5f, 0.925f};
    const float s = std::clamp(shape, 0.0f, 2.0f);
    const int low = s < 1.0f ? 0 : 1;
    const float t = s - static_cast<float>(low);
    const float peak = peaks[low] + (peaks[low + 1] - peaks[low]) * t;
    const float bell = low == 0 ? t : 1.0f - t;   // how much of the middle shape
    if (x <= 0.0f || x >= 1.0f) return 0.0f;
    if (x < peak) {
        const float u = x / peak;
        return u + (std::sin(0.5f * pi * u) - u) * bell;
    }
    const float u = (x - peak) / (1.0f - peak);
    return (1.0f - u) + (0.5f + 0.5f * std::cos(pi * u) - (1.0f - u)) * bell;
}

void Granulator::prepare(float sampleRate)
{
    rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
    // the history, and past it the longest grain played backwards and the run-on after FREEZE
    const std::size_t need = static_cast<std::size_t>(rate * (history + 2.0f * 2.0f)) + 4096;
    std::size_t size = 1024;
    while (size < need) size *= 2;
    past.assign(2 * size, 0.0f);
    mask = static_cast<std::uint32_t>(size - 1);
    startedCount = 0;
    reset();
}

void Granulator::reset()
{
    std::fill(past.begin(), past.end(), 0.0f);
    write = frozenAt = runOn = 0;
    frozen = false;
    grains = {};
    phase = 0.0f;
    lastStep = -1.0;
    seed = 1;
    back = {};
    backAt = 0;
    dcIn = dcOut = {};
    ahead = {};
    aheadAt = 0;
    gain = hold = 1.0f;
    held = 0;
    fresh = true;
}

int Granulator::active() const
{
    return static_cast<int>(std::count_if(grains.begin(), grains.end(), [](const Grain& g) { return g.on; }));
}

float Granulator::random()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed >> 8) / 16777216.0f;
}

/// @brief Start a grain @p wait frames into the block, with the values and its own dice.
void Granulator::launch(const float* v, unsigned int wait)
{
    if (random() >= v[pChance]) return;
    const auto free = std::find_if(grains.begin(), grains.end(), [](const Grain& g) { return !g.on; });
    if (free == grains.end()) return;
    Grain& g = *free;
    // how much of the past it plays, and how fast
    const float most = lengthMs(v[pLength]) * 0.001f * rate;
    const float length = std::max(most * (1.0f - random() * std::clamp(v[pLengthRandom], 0.0f, 1.0f)), 0.001f * rate);
    const float speed = std::exp2(std::clamp(v[pPitch], -24.0f, 24.0f) / 12.0f + random() * std::clamp(v[pPitchRandom], 0.0f, 1.0f));
    const bool backwards = random() < v[pReverse];
    const float drift = std::clamp(v[pDrift], 0.0f, 1.0f);
    float behind = (std::clamp(v[pPosition], 0.0f, 1.0f) + random() * drift * drift) * history * rate;
    // a grain never overtakes the writing: a fast one starts as far back as it gains on it, and a
    // frozen one ends where the sound froze
    const float least = backwards ? 2.0f : 2.0f + (frozen ? length : std::max(length * (1.0f - 1.0f / speed), 0.0f));
    behind = std::clamp(behind, least, history * rate);

    g.on = true;
    g.wait = wait;
    g.behind = behind;
    g.step = static_cast<std::int64_t>(static_cast<double>(backwards ? -speed : speed) * one);
    g.phase = 0.0f;
    g.phaseStep = speed / length;
    const float volume = 1.0f - random() * std::clamp(v[pVolumeRandom], 0.0f, 1.0f);
    const float pan = (2.0f * random() - 1.0f) * std::clamp(v[pPan], 0.0f, 1.0f);
    g.left = 0.71f * volume * std::min(1.0f, 1.0f - pan);
    g.right = 0.71f * volume * std::min(1.0f, 1.0f + pan);
    ++startedCount;
}

/// @brief The grains that start in these frames: DENSITY's clock, or the transport's grid.
void Granulator::schedule(const float* v, unsigned int frames, double beat, double beatsPerFrame)
{
    const bool muted = v[pMute] > 0.5f;
    const float jitter = std::clamp(v[pJitter], 0.0f, 1.0f);
    if (v[pSync] < 0.5f) {
        lastStep = -1.0;
        if (muted) return;
        const float step = grainsPerSecond(v[pDensity], lengthMs(v[pLength])) / rate;
        for (unsigned int i = 0; i < frames; ++i) {
            phase += step;
            if (phase < 1.0f) continue;
            phase -= 1.0f;
            launch(v, i + static_cast<unsigned int>(random() * jitter / step));
        }
        return;
    }
    const double every = beatsPerGrain(static_cast<int>(std::lround(v[pNote])), static_cast<int>(std::lround(v[pRhythm])));
    const float apart = beatsPerFrame > 0.0 ? static_cast<float>(every / beatsPerFrame) : 0.0f;
    for (unsigned int i = 0; i < frames; ++i) {
        const double at = std::floor((beat + beatsPerFrame * i) / every + 1e-9);
        if (at == lastStep) continue;
        lastStep = at;
        if (!muted) launch(v, i + static_cast<unsigned int>(random() * jitter * apart));
    }
}

/// @brief Add the grains' sound for the frames just written.
void Granulator::render(float* left, float* right, unsigned int frames)
{
    const std::uint32_t first = write - frames;   // the frame being written at the chunk's first
    for (Grain& g : grains) {
        if (!g.on) continue;
        if (g.wait >= frames) {
            g.wait -= frames;
            continue;
        }
        unsigned int i = g.wait;
        if (g.phase == 0.0f) {   // it starts here: so far behind what is written now, or was when it froze
            const double from = static_cast<double>(frozen ? frozenAt : first + i) + one - static_cast<double>(g.behind);
            const double whole = std::floor(from);
            g.at = (static_cast<std::uint64_t>(whole) << 32) | static_cast<std::uint32_t>((from - whole) * one);
        }
        g.wait = 0;
        for (; i < frames; ++i) {
            g.phase += g.phaseStep;
            if (g.phase >= 1.0f) {
                g.on = false;
                break;
            }
            const float x = g.phase * static_cast<float>(tableSize);
            const int k = static_cast<int>(x);
            const std::size_t e = static_cast<std::size_t>(k);
            const float env = table[e] + (table[e + 1] - table[e]) * (x - static_cast<float>(k));
            const std::uint32_t whole = static_cast<std::uint32_t>(g.at >> 32);
            const float t = static_cast<float>(static_cast<std::uint32_t>(g.at)) * 2.3283064e-10f;
            const float* a = &past[2 * static_cast<std::size_t>(whole & mask)];
            const float* b = &past[2 * static_cast<std::size_t>((whole + 1) & mask)];
            left[i] += (a[0] + (b[0] - a[0]) * t) * env * g.left;
            right[i] += (a[1] + (b[1] - a[1]) * t) * env * g.right;
            g.at += static_cast<std::uint64_t>(g.step);
        }
    }
}

/// @brief Hold the grains under full scale: many in step add up. The gain is down before a peak comes
///        out (@ref lookahead) and back up in a tenth of a second.
void Granulator::limit(float* left, float* right, unsigned int frames)
{
    const float up = 1.0f - std::exp(-1.0f / (0.1f * rate));
    const float down = 1.0f - std::exp(-5.0f / static_cast<float>(lookahead));
    for (unsigned int i = 0; i < frames; ++i) {
        const float peak = std::max(std::fabs(left[i]), std::fabs(right[i]));
        const float want = peak > 0.98f ? 0.98f / peak : 1.0f;
        float& l = ahead[0][aheadAt];
        float& r = ahead[1][aheadAt];
        if (want < hold) hold = want, held = lookahead;
        else if (held > 0) --held;
        else hold += (want - hold) * up;
        gain += (hold - gain) * (hold < gain ? down : up);
        const float outL = std::clamp(l * gain, -1.0f, 1.0f), outR = std::clamp(r * gain, -1.0f, 1.0f);
        l = left[i];
        r = right[i];
        left[i] = outL;
        right[i] = outR;
        aheadAt = aheadAt + 1 == lookahead ? 0 : aheadAt + 1;
    }
}

void Granulator::process(float* left, float* right, unsigned int frames, const float* v, double beat, double beatsPerFrame)
{
    if (past.empty() || frames == 0) return;
    if (v[pShape] != tableShape) {
        tableShape = v[pShape];
        for (int i = 0; i <= tableSize; ++i) table[static_cast<std::size_t>(i)] = envelope(tableShape, static_cast<float>(i) / tableSize);
    }
    const bool freeze = v[pFreeze] > 0.5f;
    if (freeze && !frozen) {   // grains under way may still read up to a grain's length past here
        frozenAt = write;
        runOn = static_cast<std::uint32_t>(2.0f * rate);
    }
    frozen = freeze;

    const std::array<float, 4> to = {std::clamp(v[pGain], 0.0f, 1.5f), std::clamp(v[pFeedback], 0.0f, 1.0f) * maxFeedback,
                                     std::clamp(v[pLevel], 0.0f, 1.5f), std::clamp(v[pMix], 0.0f, 1.0f)};
    if (fresh) smooth = to;
    fresh = false;
    std::array<float, 4> step{};
    for (std::size_t k = 0; k < 4; ++k) step[k] = (to[k] - smooth[k]) / static_cast<float>(frames);

    for (unsigned int done = 0; done < frames;) {
        const unsigned int n = std::min(frames - done, chunk);
        float* l = left + done;
        float* r = right + done;
        std::array<float, chunk> wetL{}, wetR{};
        if (!frozen || runOn > 0) {
            for (unsigned int i = 0; i < n; ++i, ++write) {
                const float in = smooth[0] + step[0] * static_cast<float>(i), again = smooth[1] + step[1] * static_cast<float>(i);
                float* put = &past[2 * static_cast<std::size_t>(write & mask)];
                put[0] = l[i] * in + back[0][(backAt + i) % chunk] * again;
                put[1] = r[i] * in + back[1][(backAt + i) % chunk] * again;
            }
            if (frozen) runOn -= std::min(runOn, static_cast<std::uint32_t>(n));
        }
        schedule(v, n, beat + beatsPerFrame * done, beatsPerFrame);
        render(wetL.data(), wetR.data(), n);
        limit(wetL.data(), wetR.data(), n);
        for (unsigned int i = 0; i < n; ++i) {
            const float wet[2] = {wetL[i], wetR[i]};
            for (std::size_t c = 0; c < 2; ++c) {   // no DC round the feedback
                dcOut[c] = wet[c] - dcIn[c] + 0.9997f * dcOut[c];
                dcIn[c] = wet[c];
                back[c][(backAt + i) % chunk] = dcOut[c];
            }
            const float level = smooth[2] + step[2] * static_cast<float>(i), mix = smooth[3] + step[3] * static_cast<float>(i);
            l[i] += (wetL[i] * level - l[i]) * mix;
            r[i] += (wetR[i] * level - r[i]) * mix;
        }
        backAt = (backAt + n) % chunk;
        for (std::size_t k = 0; k < 4; ++k) smooth[k] += step[k] * static_cast<float>(n);
        done += n;
    }
    smooth = to;
}

}  // namespace grains
