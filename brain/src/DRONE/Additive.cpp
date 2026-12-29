#include "Additive.hpp"

#include <algorithm>
#include <cmath>

/// @file Additive.cpp
/// @brief PARTIALS, rendered (Additive.hpp).

namespace {
constexpr float twoPi = 6.28318530718f;
typedef float v4 __attribute__((vector_size(16)));   // four partials at once (NEON, SSE)
inline v4 load4(const float* p) { v4 v; __builtin_memcpy(&v, p, sizeof v); return v; }
inline void store4(float* p, v4 v) { __builtin_memcpy(p, &v, sizeof v); }

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
}  // namespace

const Additive::Spec& Additive::spec(int k)
{
    static const Spec specs[knobCount] = {
        {"partials", "PARTIALS", 0.45f},   {"tilt", "TILT", 0.5f},           {"oddeven", "ODD/EVEN", 0.5f},
        {"stretch", "STRETCH", 0.5f},      {"combfreq", "COMB FREQ", 0.25f}, {"comb", "COMB", 0.0f},
        {"formant", "FORMANT", 0.45f},     {"formantdepth", "FORMANT AMT", 0.0f},
        {"damp", "DAMP", 0.3f},            {"bright", "ENV>BRIGHT", 0.4f},
        {"a", "ATTACK", 0.25f},            {"d", "DECAY", 0.5f},             {"s", "SUSTAIN", 0.7f},
        {"r", "RELEASE", 0.5f},
        {"shimmer", "SHIMMER", 0.2f},      {"shimrate", "SHIMMER RATE", 0.35f},
        {"vibrato", "VIBRATO", 0.0f},      {"vibrate", "VIB RATE", 0.45f},
        {"spread", "SPREAD", 0.5f},        {"feedback", "FEEDBACK", 0.0f},   {"volume", "VOLUME", 0.7f},
    };
    return specs[std::clamp(k, 0, knobCount - 1)];
}

void Additive::videoSpot(int n, float aspect, float turn, float& x, float& y)
{
    const float o = std::log2(static_cast<float>(std::max(1, n)));
    const float r = 0.06f + 0.076f * o, a = 6.2831853f * (o + turn);
    const float asp = aspect > 0.0f ? aspect : 1.0f;
    x = (0.5f * asp + r * std::sin(a)) / asp;
    y = 0.5f - r * std::cos(a);
}

float Additive::attackSeconds(float k) { return 0.001f * std::pow(5000.0f, clamp01(k)); }    // 1 ms .. 5 s
float Additive::decaySeconds(float k) { return 0.005f * std::pow(2000.0f, clamp01(k)); }     // 5 ms .. 10 s
float Additive::releaseSeconds(float k) { return 0.005f * std::pow(2000.0f, clamp01(k)); }   // 5 ms .. 10 s
float Additive::shimmerHz(float k) { return 0.05f * std::pow(160.0f, clamp01(k)); }          // 0.05 .. 8 Hz
float Additive::vibratoHz(float k) { return 0.2f * std::pow(50.0f, clamp01(k)); }            // 0.2 .. 10 Hz
float Additive::powHalf(float k) { return std::exp2(clamp01(k) * 5.5f); }
int Additive::partialCount() const { return std::clamp(static_cast<int>(std::lround(8.0f + get(partials) * 120.0f)), 8, maxPartials); }

Additive::Additive()
{
    for (int k = 0; k < knobCount; ++k) knobs[static_cast<std::size_t>(k)].store(spec(k).def);
    for (auto& e : external) e.store(1.0f);
    for (int n = 0; n < maxPartials; ++n) logN[static_cast<std::size_t>(n)] = std::log(static_cast<float>(n + 1));
}

void Additive::prepare(unsigned int sampleRate)
{
    rate = sampleRate > 0 ? static_cast<float>(sampleRate) : 48000.0f;
    for (Voice& v : voices) { v = Voice{}; }
}

float Additive::random()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed) / 2147483648.0f - 1.0f;
}

void Additive::push(KeyEvent e)
{
    const unsigned t = keyTail.load(std::memory_order_relaxed);
    if (t - keyHead.load(std::memory_order_acquire) >= keys.size()) return;
    keys[t % keys.size()] = e;
    keyTail.store(t + 1, std::memory_order_release);
}

void Additive::noteOn(int note, int velocity)
{
    if (velocity <= 0) { noteOff(note); return; }
    push({1, static_cast<std::uint8_t>(std::clamp(note, 0, 127)), static_cast<std::uint8_t>(std::clamp(velocity, 1, 127))});
}
void Additive::noteOff(int note) { push({0, static_cast<std::uint8_t>(std::clamp(note, 0, 127)), 0}); }
void Additive::allNotesOff() { push({2, 0, 0}); }

void Additive::start(int note, int velocity)
{
    // the same note again takes its own voice; else a free one, else the oldest releasing, else the oldest
    Voice* pick = nullptr;
    for (Voice& v : voices) if (v.note == note && v.stage != idle) pick = &v;
    if (!pick) for (Voice& v : voices) if (v.stage == idle) { pick = &v; break; }
    if (!pick) for (Voice& v : voices) if (!v.gate && (!pick || v.started < pick->started)) pick = &v;
    if (!pick) for (Voice& v : voices) if (!pick || v.started < pick->started) pick = &v;
    const bool fresh = pick->stage == idle;
    pick->note = note;
    pick->velocity = static_cast<float>(velocity) / 127.0f;
    pick->gate = true;
    pick->stage = attackStage;
    pick->age = 0.0f;
    pick->started = ++noteCounter;
    if (fresh) {   // the partials' phases spread, so a chord of them does not start as one click
        pick->amp.fill(0.0f);
        for (int n = 0; n < maxPartials; ++n) {
            const float ph = random() * 3.14159265f;
            pick->c[static_cast<std::size_t>(n)] = std::cos(ph);
            pick->s[static_cast<std::size_t>(n)] = std::sin(ph);
        }
    }
    pick->tunedF0 = -1.0f;   // its rotations worked out again for the new pitch
}

void Additive::stop(int note)
{
    for (Voice& v : voices)
        if (v.note == note && v.gate) { v.gate = false; v.stage = releaseStage; }
}

bool Additive::render(float* left, float* right, unsigned int frames)
{
    for (unsigned h = keyHead.load(std::memory_order_relaxed); h != keyTail.load(std::memory_order_acquire); ++h) {
        const KeyEvent e = keys[h % keys.size()];
        keyHead.store(h + 1, std::memory_order_release);
        if (e.kind == 1) { if (on.load(std::memory_order_relaxed)) start(e.note, e.velocity); }
        else if (e.kind == 0) stop(e.note);
        else for (Voice& v : voices) if (v.gate) { v.gate = false; v.stage = releaseStage; }
    }
    const bool powered = on.load(std::memory_order_relaxed);
    bool any = false;
    for (const Voice& v : voices) any |= v.stage != idle;
    if (!any && levelSmooth < 1e-5f) {
        soundingShown.store(0, std::memory_order_relaxed);
        if (f0Shown.load(std::memory_order_relaxed) != 0.0f) {
            f0Shown.store(0.0f, std::memory_order_relaxed);
            for (auto& s : shown) s.store(0.0f, std::memory_order_relaxed);
        }
        return false;
    }

    // --- what holds for the whole buffer -----------------------------------------------------------
    const int count = partialCount();
    const float tiltK = get(tilt) * 2.0f, brightK = get(bright) * 1.5f;
    const float oe = (get(oddEven) - 0.5f) * 2.0f;   // -1 only odd .. +1 only even
    const float oddGain = oe > 0.0f ? 1.0f - oe : 1.0f, evenGain = oe < 0.0f ? 1.0f + oe : 1.0f;
    const float combPeriod = 0.02f + get(combFreq) * 0.48f, combDepth = get(comb);
    const float formantF = formantHz(get(formant)), formantAmt = get(formantDepth);
    const float dampK = get(damp) * get(damp) * 30.0f;
    const float shimDepth = get(shimmer), shimHz = shimmerHz(get(shimmerRate));
    const float vibDepth = get(vibrato) * get(vibrato) * 1.0f, vibHz = vibratoHz(get(vibratoRate));   // up to a semitone
    const float spreadK = get(spread);
    const float fbAmt = get(feedback);
    const float vol = get(volume);
    const float level = powered ? vol * vol : 0.0f;
    const float aCoef = 1.0f - std::exp(-1.6f / (attackSeconds(get(attack)) * rate));
    const float dCoef = 1.0f - std::exp(-2.3f / (decaySeconds(get(decay)) * rate));
    const float rCoef = 1.0f - std::exp(-2.3f / (releaseSeconds(get(release)) * rate));
    const float sus = get(sustain);
    // the stretch: B so the top partial moves stretchCents (negative: squeezed)
    {
        const float cents = stretchCents(get(stretch));
        const float topN = static_cast<float>(maxPartials);
        const float b = (std::exp2(std::fabs(cents) / 600.0f) - 1.0f) / (topN * topN);
        for (int n = 0; n < maxPartials; ++n) {
            const float nn = static_cast<float>(n + 1);
            const float s = std::sqrt(1.0f + b * nn * nn);
            ratio[static_cast<std::size_t>(n)] = cents >= 0.0f ? nn * s : nn / s;
            // odd partials one way, even the other (the fundamental in the middle)
            const float pan = n == 0 ? 0.0f : ((n & 1) ? 1.0f : -1.0f) * spreadK * std::min(1.0f, 0.3f + 0.1f * static_cast<float>(n));
            panL[static_cast<std::size_t>(n)] = std::sqrt(0.5f * (1.0f - pan));
            panR[static_cast<std::size_t>(n)] = std::sqrt(0.5f * (1.0f + pan));
        }
    }
    const float nyqFrom = rate * 0.42f, nyqTo = rate * 0.49f;
    const bool harmonic = std::fabs(stretchCents(get(stretch))) < 0.5f;   // whole-number ratios: the rotations by recurrence
    const float stretchKey = get(stretch);
    std::array<float, maxPartials> peak{};
    std::array<float, maxPartials> combGain{};
    for (int n = 0; n < count; ++n) combGain[static_cast<std::size_t>(n)] = 1.0f - combDepth * 0.5f * (1.0f - std::cos(twoPi * static_cast<float>(n) * combPeriod));
    const int groups = (count + 3) / 4;
    int sounding = 0;
    float lastF0 = 0.0f;
    std::uint64_t newest = 0;

    for (unsigned int b0 = 0; b0 < frames; b0 += block) {
        const unsigned int n0 = std::min<unsigned int>(block, frames - b0);
        const float blockSec = static_cast<float>(n0) / rate;
        // the shimmer's walk and the vibrato, once a block
        shimClock += blockSec * shimHz;
        if (shimClock >= 1.0f) {
            shimClock -= std::floor(shimClock);
            for (float& t : shimTo) t = random();
        }
        const float shimStep = std::min(1.0f, blockSec * shimHz * 3.0f);
        for (int n = 0; n < count; ++n) shim[static_cast<std::size_t>(n)] += (shimTo[static_cast<std::size_t>(n)] - shim[static_cast<std::size_t>(n)]) * shimStep;
        vibPhase += static_cast<double>(blockSec * vibHz);
        if (vibPhase >= 1.0) vibPhase -= 1.0;
        const float vib = std::sin(twoPi * static_cast<float>(vibPhase)) * vibDepth;
        v4 accL[block], accR[block];
        for (unsigned int i = 0; i < n0; ++i) { accL[i] = v4{0, 0, 0, 0}; accR[i] = v4{0, 0, 0, 0}; }

        for (Voice& v : voices) {
            if (v.stage == idle) continue;
            // the envelope, run over the block (its value at the end sets the levels)
            for (unsigned int i = 0; i < n0; ++i) {
                switch (v.stage) {
                case attackStage: v.env += (1.2f - v.env) * aCoef; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = decayStage; } break;
                case decayStage: v.env += (sus - v.env) * dCoef; if (std::fabs(v.env - sus) < 1e-4f) v.stage = sustainStage; break;
                case sustainStage: v.env += (sus - v.env) * dCoef; break;
                case releaseStage: v.env -= v.env * rCoef; if (v.env < 1e-5f) { v.env = 0.0f; v.stage = idle; } break;
                case idle: break;
                }
            }
            v.age += blockSec;
            const float f0 = 440.0f * std::exp2((static_cast<float>(v.note) - 69.0f + vib) / 12.0f);
            if (v.started > newest) { newest = v.started; lastF0 = f0; }
            // the rotations, when the pitch (or the stretch) moved
            if (f0 != v.tunedF0 || stretchKey != v.tunedStretch) {
                v.tunedF0 = f0;
                v.tunedStretch = stretchKey;
                if (harmonic) {   // partial n+1 = the fundamental's rotation n+1 times over
                    const float w = twoPi * f0 / rate;
                    const float c1 = std::cos(w), s1 = std::sin(w);
                    float c = c1, s = s1;
                    for (int n = 0; n < count; ++n) {
                        v.rc[static_cast<std::size_t>(n)] = c;
                        v.rs[static_cast<std::size_t>(n)] = s;
                        const float nc = c * c1 - s * s1;
                        s = c * s1 + s * c1;
                        c = nc;
                    }
                } else {
                    for (int n = 0; n < count; ++n) {
                        const float w = twoPi * std::min(0.49f, f0 * ratio[static_cast<std::size_t>(n)] / rate);
                        v.rc[static_cast<std::size_t>(n)] = std::cos(w);
                        v.rs[static_cast<std::size_t>(n)] = std::sin(w);
                    }
                }
            }
            // the spectrum's levels for this voice
            const float tiltNow = std::max(0.0f, tiltK - brightK * v.env * (0.5f + 0.5f * v.velocity));
            alignas(16) std::array<float, maxPartials> target{};
            float power = 0.0f;
            const float dampQ = dampK > 0.0f ? std::exp(-v.age * dampK / 32.0f) : 1.0f;
            float dampN = 1.0f;
            for (int n = 0; n < count; ++n) {
                const std::size_t k = static_cast<std::size_t>(n);
                const float f = f0 * ratio[k];
                if (f >= nyqTo) break;
                float a = n == 0 ? 1.0f : std::exp(-tiltNow * logN[k]);
                if (n > 0) a *= (n & 1) ? evenGain : oddGain;   // n = 1 is the 2nd partial (even)
                a *= combGain[k];
                if (formantAmt > 0.0f) {
                    const float d = std::log2(f / formantF) / 0.4f;
                    a *= (1.0f - formantAmt) + formantAmt * 3.0f * std::exp(-0.5f * d * d);
                }
                power += a * a;   // the loudness is set before the movement (it stays steady)
                if (shimDepth > 0.0f) a *= 1.0f - shimDepth * 0.5f * (1.0f + shim[k]);
                if (fbAmt > 0.0f) a *= 1.0f - fbAmt + fbAmt * external[k].load(std::memory_order_relaxed);
                a *= dampN;   // partial n: dampQ^n
                dampN *= dampQ;
                if (f > nyqFrom) a *= 0.5f * (1.0f + std::cos(3.14159265f * (f - nyqFrom) / (nyqTo - nyqFrom)));
                target[k] = a;
                peak[k] = std::max(peak[k], a * v.env);
            }
            const float norm = 0.35f / std::sqrt(power + 1e-9f) * v.env * (0.4f + 0.6f * v.velocity);
            // the partials, four at a time, ramped from where they were to here over the block
            const float invN = 1.0f / static_cast<float>(n0);
            for (int g = 0; g < groups; ++g) {
                const std::size_t k = static_cast<std::size_t>(g * 4);
                const v4 to = load4(&target[k]) * norm;
                v4 a = load4(&v.amp[k]);
                if (to[0] + to[1] + to[2] + to[3] + a[0] + a[1] + a[2] + a[3] < 4e-6f) { store4(&v.amp[k], v4{0, 0, 0, 0}); continue; }
                const v4 d = (to - a) * invN;
                v4 c = load4(&v.c[k]), s = load4(&v.s[k]);
                const v4 rc = load4(&v.rc[k]), rs = load4(&v.rs[k]);
                const v4 gl = load4(&panL[k]), gr = load4(&panR[k]);
                for (unsigned int i = 0; i < n0; ++i) {
                    a += d;
                    const v4 o = s * a;
                    accL[i] += o * gl;
                    accR[i] += o * gr;
                    const v4 nc = c * rc - s * rs;
                    s = c * rs + s * rc;
                    c = nc;
                }
                // back onto the circle (the recursion drifts a little)
                const v4 fix = 1.5f - 0.5f * (c * c + s * s);
                store4(&v.c[k], c * fix);
                store4(&v.s[k], s * fix);
                store4(&v.amp[k], to);
            }
            for (int n = groups * 4; n < maxPartials; ++n) v.amp[static_cast<std::size_t>(n)] = 0.0f;
        }
        for (unsigned int i = 0; i < n0; ++i) {
            left[b0 + i] = accL[i][0] + accL[i][1] + accL[i][2] + accL[i][3];
            right[b0 + i] = accR[i][0] + accR[i][1] + accR[i][2] + accR[i][3];
        }
    }
    // the volume, smoothed, and a soft ceiling
    for (unsigned int i = 0; i < frames; ++i) {
        levelSmooth += (level - levelSmooth) * 0.002f;
        left[i] = std::tanh(left[i] * levelSmooth * 1.4f);
        right[i] = std::tanh(right[i] * levelSmooth * 1.4f);
    }
    for (const Voice& v : voices) sounding += v.stage != idle;
    for (int n = 0; n < maxPartials; ++n) shown[static_cast<std::size_t>(n)].store(std::min(1.0f, peak[static_cast<std::size_t>(n)]), std::memory_order_relaxed);
    f0Shown.store(lastF0, std::memory_order_relaxed);
    soundingShown.store(sounding, std::memory_order_relaxed);
    return true;
}
