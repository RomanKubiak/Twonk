#include "ArcadeSynth.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file ArcadeSynth.cpp
/// @brief The game's sounds: their factory settings and their synth (ArcadeSynth.hpp).

namespace arcade {

namespace {

constexpr float twoPi = 6.28318530718f;

const char* const soundKeys[soundCount] = {"launch", "blast", "incoming", "split", "city", "wave", "bonus", "empty", "over"};
const char* const soundNames[soundCount] = {"LAUNCH", "BLAST", "INCOMING", "SPLIT", "CITY LOST", "WAVE", "BONUS", "EMPTY", "GAME OVER"};
const char* const controlKeys[controlCount] = {"wave", "pitch", "sweep", "time", "attack", "decay", "noise", "tone", "crush", "warble", "repeat", "level"};
const char* const controlNames[controlCount] = {"WAVE", "PITCH", "SWEEP", "TIME", "ATTACK", "DECAY", "NOISE", "TONE", "CRUSH", "WARBLE", "REPEAT", "LEVEL"};
const char* const waveNames[waveCount] = {"SINE", "SQUARE", "SAW", "TRIANGLE", "NOISE"};

// the factory sounds:   wave   pitch  sweep  time   attack decay  noise  tone   crush  warble repeat level
const Values factory[soundCount] = {
    {0.25f, 0.84f, 0.19f, 0.56f, 0.00f, 0.54f, 0.05f, 0.86f, 0.20f, 0.00f, 0.00f, 0.55f},   // launch: a zap falling away
    {1.00f, 0.70f, 0.08f, 0.81f, 0.10f, 0.83f, 0.30f, 0.63f, 0.35f, 0.15f, 0.00f, 0.80f},   // blast: pitched noise sinking
    {0.00f, 0.79f, 0.38f, 0.86f, 0.41f, 0.81f, 0.00f, 0.81f, 0.00f, 0.25f, 0.00f, 0.18f},   // incoming: a falling whistle
    {0.75f, 0.61f, 0.75f, 0.39f, 0.00f, 0.50f, 0.10f, 0.89f, 0.30f, 0.00f, 0.13f, 0.45f},   // split: a chirp, twice
    {1.00f, 0.41f, 0.25f, 0.89f, 0.13f, 0.92f, 0.50f, 0.53f, 0.55f, 0.40f, 0.00f, 0.90f},   // city lost: a long crunch
    {0.25f, 0.58f, 0.63f, 0.50f, 0.18f, 0.80f, 0.00f, 0.77f, 0.15f, 0.10f, 0.63f, 0.45f},   // wave: the siren's whoop
    {0.25f, 0.75f, 0.57f, 0.28f, 0.00f, 0.35f, 0.00f, 0.91f, 0.10f, 0.00f, 0.00f, 0.40f},   // bonus: a blip
    {0.25f, 0.33f, 0.38f, 0.22f, 0.00f, 0.27f, 0.40f, 0.67f, 0.60f, 0.00f, 0.00f, 0.40f},   // empty: a click
    {0.50f, 0.27f, 0.25f, 1.00f, 0.58f, 1.00f, 0.20f, 0.49f, 0.40f, 0.60f, 0.93f, 0.70f},   // game over: a sinking drone
};

float logMap(float v, float lo, float hi) { return lo * std::pow(hi / lo, std::clamp(v, 0.0f, 1.0f)); }

}  // namespace

const char* soundKey(Sound s) { return soundKeys[std::clamp(static_cast<int>(s), 0, soundCount - 1)]; }
const char* soundName(Sound s) { return soundNames[std::clamp(static_cast<int>(s), 0, soundCount - 1)]; }
const char* controlKey(int c) { return controlKeys[std::clamp(c, 0, controlCount - 1)]; }
const char* controlName(int c) { return controlNames[std::clamp(c, 0, controlCount - 1)]; }
const char* waveName(int w) { return waveNames[std::clamp(w, 0, waveCount - 1)]; }
const Values& defaults(Sound s) { return factory[std::clamp(static_cast<int>(s), 0, soundCount - 1)]; }

int waveOf(float v) { return std::clamp(static_cast<int>(std::lround(v * (waveCount - 1))), 0, waveCount - 1); }
float pitchHz(float v) { return logMap(v, 30.0f, 4000.0f); }
float sweepSemitones(float v) { return (std::clamp(v, 0.0f, 1.0f) - 0.5f) * 96.0f; }
float sweepSeconds(float v) { return logMap(v, 0.005f, 3.0f); }
float attackSeconds(float v) { return 0.3f * v * v; }
float decaySeconds(float v) { return logMap(v, 0.01f, 4.0f); }
float toneHz(float v) { return logMap(v, 100.0f, 16000.0f); }
float repeatSeconds(float v) { return v < 0.02f ? 0.0f : logMap(v, 0.02f, 0.5f); }

std::string text(int c, float v)
{
    char s[32];
    const auto time = [&s](float seconds) {
        if (seconds <= 0.0f) std::snprintf(s, sizeof s, "OFF");
        else if (seconds < 1.0f) std::snprintf(s, sizeof s, "%.0f ms", static_cast<double>(seconds * 1000.0f));
        else std::snprintf(s, sizeof s, "%.2f s", static_cast<double>(seconds));
    };
    switch (c) {
    case cWave: return waveName(waveOf(v));
    case cPitch: std::snprintf(s, sizeof s, "%.0f Hz", static_cast<double>(pitchHz(v))); break;
    case cSweep: std::snprintf(s, sizeof s, "%+.0f st", static_cast<double>(sweepSemitones(v))); break;
    case cTime: time(sweepSeconds(v)); break;
    case cAttack: time(attackSeconds(v)); break;
    case cDecay: time(decaySeconds(v)); break;
    case cTone: {
        const float hz = toneHz(v);
        if (hz >= 1000.0f) std::snprintf(s, sizeof s, "%.1f kHz", static_cast<double>(hz / 1000.0f));
        else std::snprintf(s, sizeof s, "%.0f Hz", static_cast<double>(hz));
        break;
    }
    case cRepeat: time(repeatSeconds(v)); break;
    default: std::snprintf(s, sizeof s, "%.0f %%", static_cast<double>(v * 100.0f)); break;
    }
    return s;
}

void Synth::setSampleRate(float r)
{
    rate = r > 1000.0f ? r : 48000.0f;
    for (Voice& v : voice) v.on = false;
}

bool Synth::play(const Hit& hit)
{
    const unsigned h = head.load(std::memory_order_relaxed);
    if (h - tail.load(std::memory_order_acquire) >= queueSize) return false;
    queue[h % queueSize] = hit;
    head.store(h + 1, std::memory_order_release);
    return true;
}

float Synth::white()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed) * (2.0f / 4294967296.0f) - 1.0f;
}

void Synth::start(const Hit& h)
{
    // a free voice, else the oldest
    Voice* v = &voice[0];
    for (Voice& c : voice) {
        if (!c.on) { v = &c; break; }
        if (c.age < v->age) v = &c;
    }
    const Values& k = h.values;
    *v = Voice{};
    v->on = true;
    v->age = ++age;
    v->wave = waveOf(k[cWave]);
    v->f0 = pitchHz(k[cPitch]) * std::clamp(h.pitch, 0.05f, 20.0f);
    v->semis = sweepSemitones(k[cSweep]);
    v->sweepT = sweepSeconds(k[cTime]);
    v->attack = attackSeconds(k[cAttack]);
    v->decay = decaySeconds(k[cDecay]);
    v->noiseMix = std::clamp(k[cNoise], 0.0f, 1.0f);
    v->lp = 1.0f - std::exp(-twoPi * std::min(toneHz(k[cTone]), rate * 0.45f) / rate);
    v->crush = std::clamp(k[cCrush], 0.0f, 1.0f);
    v->hold = 1 + static_cast<int>(v->crush * v->crush * 31.0f);
    v->levels = std::pow(2.0f, 12.0f - 10.0f * v->crush);
    v->warble = std::clamp(k[cWarble], 0.0f, 1.0f);
    v->repeat = repeatSeconds(k[cRepeat]);
    const float level = std::clamp(k[cLevel], 0.0f, 1.0f);
    v->gain = level * level * 1.8f * std::clamp(h.gain, 0.0f, 4.0f);
    const float pan = std::clamp(h.pan, -1.0f, 1.0f);
    v->gl = std::cos((pan + 1.0f) * 0.25f * 3.14159265f) * 1.41421356f;
    v->gr = std::sin((pan + 1.0f) * 0.25f * 3.14159265f) * 1.41421356f;
}

bool Synth::render(float* left, float* right, int frames)
{
    if (hush.exchange(false, std::memory_order_acq_rel)) {
        for (Voice& v : voice) v.on = false;
        tail.store(head.load(std::memory_order_acquire), std::memory_order_release);
    }
    for (unsigned t = tail.load(std::memory_order_relaxed), h = head.load(std::memory_order_acquire); t != h; ++t) {
        start(queue[t % queueSize]);
        tail.store(t + 1, std::memory_order_release);
    }
    std::fill(left, left + frames, 0.0f);
    std::fill(right, right + frames, 0.0f);
    const float dt = 1.0f / rate;
    int on = 0;
    for (Voice& v : voice) {
        if (!v.on) continue;
        ++on;
        const float end = v.attack + v.decay;
        for (int i = 0; i < frames; ++i) {
            // the envelope: up over ATTACK, then down 60 dB over DECAY
            const float env = v.t < v.attack ? v.t / v.attack : std::exp(-6.9f * (v.t - v.attack) / v.decay);
            // the pitch: SWEEP over TIME, again each REPEAT; WARBLE a fast vibrato on it
            const float local = v.repeat > 0.0f ? std::fmod(v.t, v.repeat) : v.t;
            const float k = std::min(1.0f, local / v.sweepT);
            float f = v.f0 * std::exp2(v.semis * k / 12.0f) * (1.0f + v.warble * 0.08f * std::sin(twoPi * 9.0f * v.t));
            f = std::clamp(f, 1.0f, rate * 0.45f);
            const double before = v.phase;
            v.phase += f * dt;
            if (v.phase >= 1.0) v.phase -= std::floor(v.phase);
            const float p = static_cast<float>(v.phase);
            float x;
            switch (v.wave) {
            case sine: x = std::sin(twoPi * p); break;
            case square: x = p < 0.5f ? 0.7f : -0.7f; break;
            case saw: x = 1.4f * p - 0.7f; break;
            case triangle: x = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; break;
            default:   // pitched noise: a new value each half cycle
                if (v.phase < before || (before < 0.5 && v.phase >= 0.5)) v.noiseHeld = white();
                x = v.noiseHeld * 0.8f;
                break;
            }
            x += (white() * 0.8f - x) * v.noiseMix;
            // TONE: two poles
            v.lp1 += (x - v.lp1) * v.lp;
            v.lp2 += (v.lp1 - v.lp2) * v.lp;
            float y = v.lp2;
            // CRUSH: held samples, fewer levels
            if (v.crush > 0.0f) {
                if (--v.holdLeft <= 0) {
                    v.held = std::round(y * v.levels) / v.levels;
                    v.holdLeft = v.hold;
                }
                y = v.held;
            }
            y *= env * v.gain;
            left[i] += y * v.gl;
            right[i] += y * v.gr;
            v.t += dt;
            if (v.t >= end) {
                v.on = false;
                break;
            }
        }
    }
    active.store(on, std::memory_order_relaxed);
    if (on == 0) return false;
    for (int i = 0; i < frames; ++i) {   // many at once: rounded off, not clipped
        left[i] = std::tanh(left[i]);
        right[i] = std::tanh(right[i]);
    }
    return true;
}

}  // namespace arcade
