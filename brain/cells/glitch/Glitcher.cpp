#include "Glitcher.hpp"

#include <algorithm>
#include <cmath>

/// @file Glitcher.cpp
/// @brief The GLITCH insert's sequencer and effects; see Glitcher.hpp.

namespace glitch {

namespace {

constexpr double pi = 3.14159265358979;
constexpr float historySeconds = 10.0f;  ///< At least; a power of two of frames is kept.
constexpr double padSteps = 4.0;       ///< A held pad's block: what STOP, SWEEP and SHAPE take as its length, steps.

int choice(float value, int count) { return std::clamp(static_cast<int>(std::lround(value)), 0, count - 1); }
float unit(float value) { return std::clamp(value, 0.0f, 1.0f); }

/// @brief The next number of a 32-bit generator.
std::uint32_t roll(std::uint32_t& dice)
{
    dice ^= dice << 13;
    dice ^= dice >> 17;
    dice ^= dice << 5;
    return dice;
}

/// @brief The dice of the block that begins at step @p block: the same each time the song passes there.
std::uint32_t diceOf(int seed, std::int64_t block)
{
    std::uint64_t x = static_cast<std::uint64_t>(block) * 0x9E3779B97F4A7C15ull + static_cast<std::uint64_t>(seed) * 0xD1B54A32D192ED03ull + 1;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    const std::uint32_t dice = static_cast<std::uint32_t>(x ^ (x >> 31));
    return dice ? dice : 1u;
}

}  // namespace

double sizeSteps(int index)
{
    constexpr double size[sizes] = {4.0, 2.0, 1.0, 1.0 / 2, 1.0 / 3, 1.0 / 4, 1.0 / 6, 1.0 / 8};
    return size[std::clamp(index, 0, sizes - 1)];
}

double stepBeats(int index)
{
    constexpr double beats[4] = {0.125, 0.25, 1.0 / 3, 0.5};
    return beats[std::clamp(index, 0, 3)];
}

float ringHz(float value) { return 20.0f * std::pow(250.0f, unit(value)); }

void unpack(float value, int* four)
{
    int left = static_cast<int>(std::lround(std::clamp(value, 0.0f, valueTop)));
    for (int i = 0; i < stepsPerValue; ++i, left /= codes) four[i] = left % codes;
}

void written(float value, char* text)
{
    int four[stepsPerValue];
    unpack(value, four);
    for (int i = 0; i < stepsPerValue; ++i) text[i] = ".123456789R.abcdefghir"[four[i]];
    text[stepsPerValue] = '\0';
}

void Glitcher::prepare(float sampleRate)
{
    rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
    std::uint64_t size = 1024;
    while (size < static_cast<std::uint64_t>(rate * historySeconds)) size *= 2;
    past.assign(2 * size, 0.0f);
    mask = size - 1;
    for (Voice& voice : voices) voice.crusher.prepare(rate);
    reset();
}

void Glitcher::reset()
{
    std::fill(past.begin(), past.end(), 0.0f);
    write = mask + 1;   // the silence before it can be read
    for (Voice& voice : voices) voice.effect = through, voice.block = -1;
    current = 0;
    fade = 0;
    lastStep = INT64_MIN;
    at = 0;
    held = 0;
    fresh = true;
}

/// @brief The history at frame @p pos, never past the newest.
std::array<float, 2> Glitcher::read(double pos) const
{
    pos = std::clamp(pos, static_cast<double>(write - mask), static_cast<double>(write - 1));
    const std::uint64_t i = static_cast<std::uint64_t>(pos);
    const float t = static_cast<float>(pos - static_cast<double>(i));
    const float* a = &past[2 * (i & mask)];
    if (t == 0.0f) return {a[0], a[1]};
    const float* b = &past[2 * ((i + 1) & mask)];
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t};
}

/// @brief What a head hears, and one frame on.
std::array<float, 2> Glitcher::play(Head& h) const
{
    std::array<float, 2> out = read(h.pos);
    out[0] *= h.gain, out[1] *= h.gain;
    h.pos += h.speed;
    if (h.fade > 0) {
        const std::array<float, 2> old = read(h.oldPos);
        const float share = static_cast<float>(h.fade) / static_cast<float>(h.fadeLength);
        for (std::size_t c = 0; c < 2; ++c) out[c] += (old[c] * h.oldGain - out[c]) * share;
        h.oldPos += h.oldSpeed;
        --h.fade;
    }
    return out;
}

void Glitcher::jump(Head& h, double pos, double speed, float gain, int length)
{
    h.oldPos = h.pos, h.oldSpeed = h.speed, h.oldGain = h.gain;
    h.pos = pos, h.speed = speed, h.gain = gain;
    h.fade = h.fadeLength = std::max(length, 1);
}

/// @brief SMOOTH in frames: 0.5 to 20 ms.
double Glitcher::edge(const float* v) const
{
    const float smooth = unit(v[pSmooth]);
    return static_cast<double>((0.0005f + 0.0195f * smooth * smooth) * rate);
}

/// @brief Begin a block of @p effect, @p frames long; what sounds is crossfaded out of.
void Glitcher::change(int effect, std::int64_t block, double frames, double stepFrames, std::uint32_t dice, const float* v)
{
    if (voices[current].effect == through && effect == through) {
        voices[current].block = block;
        return;
    }
    current ^= 1u;
    Voice& voice = voices[current];
    voice.effect = effect;
    voice.block = block;
    voice.start = static_cast<double>(write);
    voice.age = 0;
    voice.length = std::max(frames, 1.0);
    voice.stepFrames = std::max(stepFrames, 32.0);
    voice.dice = dice;
    voice.head = Head{};
    voice.head.pos = voice.start;   // the input as it comes
    voice.next = 0;
    voice.count = 0;
    voice.phase = 0;
    voice.gate = 1;
    const auto slice = [&](int p) { return std::max(sizeSteps(choice(v[p], sizes)) * voice.stepFrames, 48.0); };
    switch (effect) {
    case retrigger: voice.slice = slice(pRepeat); break;
    case shuffle: voice.slice = slice(pSlice); break;
    case reverse: voice.slice = slice(pBack); break;
    case gate: voice.slice = slice(pGate); break;
    case crush: voice.crusher.reset(); break;
    case echo: {
        voice.slice = slice(pTime);
        const float back = 0.95f * unit(v[pFeedback]);
        float tap = 0.8f, power = 1.0f;
        for (voice.echoCount = 0; voice.echoCount < taps && tap > 0.01f; tap *= back) {
            if (voice.slice * (voice.echoCount + 1) > 0.9 * static_cast<double>(mask)) break;
            voice.echoes[static_cast<std::size_t>(voice.echoCount++)] = tap;
            power += tap * tap;
        }
        voice.echoScale = 1.0f / std::sqrt(power);
        break;
    }
    case stretch:
        voice.hop = std::max(0.0005 * static_cast<double>(std::clamp(v[pGrain], 10.0f, 200.0f) * rate), 16.0);
        voice.grain = {voice.start - voice.hop, voice.start};   // the first two: the input as it comes
        voice.next = voice.hop;
        break;
    default: break;
    }
    fade = fadeLength = std::max(static_cast<int>(std::min(edge(v), 0.5 * voice.stepFrames)), 1);
}

/// @brief A step begins: go on with its block, or begin it.
void Glitcher::onStep(const float* v, std::int64_t absolute, double stepFrames)
{
    const int length = std::clamp(static_cast<int>(std::lround(v[pLength])), 1, steps);
    const int index = static_cast<int>(((absolute % length) + length) % length);
    at = index;
    if (held != through) return;
    if (!running) {
        change(through, absolute, 1, stepFrames, 1, v);
        return;
    }
    int code[steps];
    const int first = pSteps + choice(v[pPattern], patterns) * valuesPerPattern;
    for (int i = 0; i < valuesPerPattern; ++i) unpack(v[first + i], code + i * stepsPerValue);
    const auto effectAt = [&](int i) { return code[i] % cut; };
    const auto begins = [&](int i) { return i == 0 || code[i] >= cut || effectAt(i) != effectAt(i - 1); };
    int from = index, to = index + 1;
    while (!begins(from)) --from;
    while (to < length && !begins(to)) ++to;
    const std::int64_t block = absolute - (index - from);

    std::uint32_t dice = diceOf(static_cast<int>(std::lround(v[pSeed])), block);
    int effect = effectAt(index);
    const bool fires = static_cast<float>(roll(dice) >> 8) / 16777216.0f < v[pAmount];
    const int drawn = 1 + static_cast<int>(roll(dice) % static_cast<std::uint32_t>(random - 1));
    if (effect == random) effect = drawn;
    if (!fires) effect = through;
    if (voices[current].block == block && voices[current].effect == effect) return;   // under way
    change(effect, block, (to - index) * stepFrames, stepFrames, dice, v);
}

void Glitcher::render(Voice& voice, const float* inL, const float* inR, float* outL, float* outR, unsigned int frames, const float* v)
{
    std::copy(inL, inL + frames, outL);
    std::copy(inR, inR + frames, outR);
    if (voice.effect == through) return;
    const int sliceFade = static_cast<int>(std::min(edge(v), 0.25 * voice.slice));
    const double first = static_cast<double>(write - frames);   // the frame of the chunk's first sample
    const auto put = [&](unsigned int i, const std::array<float, 2>& s) { outL[i] = s[0], outR[i] = s[1]; };
    const auto ageAt = [&](unsigned int i) { return static_cast<double>(voice.age + static_cast<std::int64_t>(i)); };

    switch (voice.effect) {
    case tapeStop: {
        const double stop = voice.length * static_cast<double>(0.1f + 0.9f * unit(v[pStop])), spin = voice.length * static_cast<double>(unit(v[pSpin]));
        for (unsigned int i = 0; i < frames; ++i) {
            const double t = ageAt(i);
            double speed = std::max(1.0 - t / stop, 0.0);
            if (spin > 1.0) speed = std::max(speed, std::min(1.0 - (voice.length - t) / spin, 1.0));
            std::array<float, 2> s = read(voice.head.pos);
            voice.head.pos += speed;
            const float loud = static_cast<float>(std::min(speed * 5.0, 1.0));   // a still tape is silent
            s[0] *= loud, s[1] *= loud;
            put(i, s);
        }
        break;
    }
    case ring: {
        const double hz = static_cast<double>(ringHz(v[pFreq])), octaves = 3.0 * static_cast<double>(std::clamp(v[pSweep], -1.0f, 1.0f));
        const double along = std::min(ageAt(0) / voice.length, 1.0);
        const double pace = std::min(hz * std::exp2(octaves * along) / static_cast<double>(rate), 0.4);
        for (unsigned int i = 0; i < frames; ++i) {
            const float carrier = static_cast<float>(std::sin(2.0 * pi * voice.phase));
            voice.phase += pace;
            voice.phase -= std::floor(voice.phase);
            outL[i] *= carrier, outR[i] *= carrier;
        }
        break;
    }
    case retrigger:
        for (unsigned int i = 0; i < frames; ++i) {
            if (ageAt(i) >= voice.next + voice.slice) {   // again from the top, quieter, at another speed
                voice.next += voice.slice;
                ++voice.count;
                const double speed = std::clamp(std::exp2(static_cast<double>(v[pPitch]) * voice.count / 12.0), 0.25, 4.0);
                jump(voice.head, voice.start, speed, std::pow(1.0f - unit(v[pDecay]), static_cast<float>(voice.count)), sliceFade);
            } else if (voice.count > 0 && voice.head.pos >= voice.start + voice.slice) {   // sped up, it comes round sooner
                jump(voice.head, voice.head.pos - voice.slice, voice.head.speed, voice.head.gain, sliceFade);
            }
            put(i, play(voice.head));
        }
        break;
    case shuffle:
        for (unsigned int i = 0; i < frames; ++i) {
            if (ageAt(i) >= voice.next) {
                voice.next += voice.slice;
                const int reach = std::max(static_cast<int>(std::lround(v[pReach])), 1);
                const int most = std::clamp(static_cast<int>(0.9 * static_cast<double>(mask) / voice.slice), 1, reach);
                const int back = 1 + static_cast<int>(roll(voice.dice) % static_cast<std::uint32_t>(most));
                jump(voice.head, first + i - std::round(back * voice.slice), 1.0, 1.0f, voice.count++ ? sliceFade : 1);
            }
            put(i, play(voice.head));
        }
        break;
    case reverse:
        for (unsigned int i = 0; i < frames; ++i) {
            if (ageAt(i) >= voice.next) {
                voice.next += voice.slice;
                jump(voice.head, first + i, -static_cast<double>(std::clamp(v[pSpeed], 0.25f, 4.0f)), 1.0f, voice.count++ ? sliceFade : 1);
            }
            put(i, play(voice.head));
        }
        break;
    case crush: {
        float a[alien::paramCount] = {};
        a[alien::rate] = unit(v[pRate]);
        a[alien::mode] = static_cast<float>(choice(v[pMode], alien::modeCount)) / static_cast<float>(alien::modeCount - 1);
        a[alien::depth] = (std::clamp(v[pBits], 1.0f, 12.0f) - 1.0f) / 11.0f;
        a[alien::cutoff] = 1.0f;
        a[alien::output] = 24.0f / 36.0f;   // 0 dB
        a[alien::mix] = 1.0f;
        voice.crusher.process(outL, outR, frames, a, 0.0, 0.0, false);
        break;
    }
    case gate: {
        const double open = voice.slice * static_cast<double>(std::clamp(v[pWidth], 0.05f, 1.0f));
        const float most = 1.0f / static_cast<float>(std::clamp(edge(v), 24.0, std::max(0.25 * voice.slice, 24.0)));
        for (unsigned int i = 0; i < frames; ++i) {
            const float want = std::fmod(ageAt(i), voice.slice) < open ? 1.0f : 0.0f;
            voice.gate += std::clamp(want - voice.gate, -most, most);
            outL[i] *= voice.gate, outR[i] *= voice.gate;
        }
        break;
    }
    case echo:
        for (int k = 0; k < voice.echoCount; ++k) {
            const double back = std::round(voice.slice * (k + 1));
            const float tap = voice.echoes[static_cast<std::size_t>(k)];
            for (unsigned int i = 0; i < frames; ++i) {
                const std::array<float, 2> s = read(first + i - back);
                outL[i] += s[0] * tap, outR[i] += s[1] * tap;
            }
        }
        for (unsigned int i = 0; i < frames; ++i) outL[i] *= voice.echoScale, outR[i] *= voice.echoScale;
        break;
    case stretch: {
        const double amount = static_cast<double>(std::clamp(v[pStretch], 1.0f, 8.0f));
        for (unsigned int i = 0; i < frames; ++i) {
            const double t = ageAt(i);
            if (t >= voice.next) {   // the older grain has faded out: the newer takes its place
                voice.grain = {voice.grain[1], voice.start + voice.next / amount};
                voice.next += voice.hop;
            }
            const double u = t - (voice.next - voice.hop);   // frames into the newer grain
            const float share = 0.5f - 0.5f * static_cast<float>(std::cos(pi * u / voice.hop));
            const std::array<float, 2> older = read(voice.grain[0] + voice.hop + u), newer = read(voice.grain[1] + u);
            put(i, {older[0] + (newer[0] - older[0]) * share, older[1] + (newer[1] - older[1]) * share});
        }
        break;
    }
    default: break;
    }

    // SHAPE: to the left the block fades out, to the right it swells
    const float shape = std::clamp(v[pShape], -1.0f, 1.0f), depth = std::fabs(shape);
    if (depth > 0.0f)
        for (unsigned int i = 0; i < frames; ++i) {
            const float t = static_cast<float>(std::min(ageAt(i) / voice.length, 1.0));
            const float loud = 1.0f - depth * (shape < 0.0f ? t : 1.0f - t);
            outL[i] *= loud, outR[i] *= loud;
        }
    voice.age += frames;
}

void Glitcher::process(float* left, float* right, unsigned int frames, const float* v, double beat, double beatsPerFrame)
{
    if (past.empty() || frames == 0) return;
    const double every = stepBeats(choice(v[pStep], 4));
    const double stepFrames = beatsPerFrame > 0.0 ? every / beatsPerFrame : 0.25 * static_cast<double>(rate);
    const float mixTo = unit(v[pMix]), levelTo = std::pow(10.0f, std::clamp(v[pLevel], -24.0f, 12.0f) / 20.0f);
    if (fresh) mix = mixTo, level = levelTo;
    fresh = false;
    const float mixStep = (mixTo - mix) / static_cast<float>(frames), levelStep = (levelTo - level) / static_cast<float>(frames);

    // a pad held or let go, SEQ switched: at once, not at the next step
    const int pad = choice(v[pHold], random);
    const bool run = v[pRun] > 0.5f;
    if (pad != held) {
        held = pad;
        if (pad != through) change(pad, -1, padSteps * stepFrames, stepFrames, diceOf(static_cast<int>(std::lround(v[pSeed])), static_cast<std::int64_t>(write)), v);
        else lastStep = INT64_MIN;
    }
    if (run != running) running = run, lastStep = INT64_MIN;

    for (unsigned int done = 0; done < frames;) {
        const double now = (beat + beatsPerFrame * done) / every;
        const std::int64_t absolute = static_cast<std::int64_t>(std::floor(now + 1e-7));
        if (absolute != lastStep) {
            lastStep = absolute;
            onStep(v, absolute, stepFrames);
        }
        unsigned int n = std::min(frames - done, chunk);
        if (beatsPerFrame > 0.0) {   // no further than the next step
            const double ahead = std::ceil((static_cast<double>(absolute + 1) - now - 1e-7) * stepFrames);
            n = std::min(n, static_cast<unsigned int>(std::clamp(ahead, 1.0, static_cast<double>(chunk))));
        }
        if (fade > 0) n = std::min(n, static_cast<unsigned int>(fade));
        float* l = left + done;
        float* r = right + done;
        for (unsigned int i = 0; i < n; ++i, ++write) {
            float* to = &past[2 * (write & mask)];
            to[0] = l[i], to[1] = r[i];
        }
        if (voices[current].effect != through || fade > 0) {
            float wetL[chunk], wetR[chunk], oldL[chunk], oldR[chunk];
            const auto play_ = [&](Voice& voice, float* a, float* b) {   // LEVEL is the effects' alone
                render(voice, l, r, a, b, n, v);
                if (voice.effect == through) return;
                for (unsigned int i = 0; i < n; ++i) {
                    const float g = level + levelStep * static_cast<float>(done + i);
                    a[i] *= g, b[i] *= g;
                }
            };
            play_(voices[current], wetL, wetR);
            if (fade > 0) {
                play_(voices[current ^ 1u], oldL, oldR);
                for (unsigned int i = 0; i < n; ++i) {
                    const float share = static_cast<float>(fade - static_cast<int>(i)) / static_cast<float>(fadeLength);
                    wetL[i] += (oldL[i] - wetL[i]) * share;
                    wetR[i] += (oldR[i] - wetR[i]) * share;
                }
                fade -= static_cast<int>(n);
            }
            for (unsigned int i = 0; i < n; ++i) {
                const float m = mix + mixStep * static_cast<float>(done + i);
                l[i] += (wetL[i] - l[i]) * m;
                r[i] += (wetR[i] - r[i]) * m;
            }
        }
        done += n;
    }
    mix = mixTo;
    level = levelTo;
}

}  // namespace glitch
