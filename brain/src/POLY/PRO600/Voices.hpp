#pragma once

/// @file Voices.hpp
/// @brief Six voices of the Pro-One's board, wired as a Prophet-600: every voice is p1::Board's circuit (the same
///        equations and parts, ProOneCircuit.hpp), four computed at once. What an instrument has once is here once: the
///        LFO and the way back down from the high rate. See scripture/brain/cells/pro600.md.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "Lanes.hpp"
#include "ACID/PROONE/ProOneBoard.hpp"
#include "ACID/PROONE/ProOneCircuit.hpp"

namespace p6 {

/// @brief The panel: knobs 0..1 unless it says something else.
struct Sound {
    enum Shape { triangle, square, saw, sampleHold };
    float polyEnv = 0.0f, polyB = 0.0f;
    bool polyFreq = false, polyPw = false, polyFilter = false;
    float lfoRate = 0.6f, lfoAmount = 0.0f;      ///< the amount with the wheel in it
    int lfoShape = triangle;
    bool lfoFreq = false, lfoPw = false, lfoFilter = false;
    float aSemis = 0.0f, aPw = 0.62f;            ///< semitones
    bool aSaw = true, aTri = false, aPulse = false, aSync = false;
    float bSemis = 0.0f, bPw = 0.62f;            ///< semitones, FINE in it
    bool bSaw = true, bTri = false, bPulse = false;
    bool bLow = false, bKeys = true;             ///< the Pro-One's LO FREQ and KYBD
    float mix = 0.5f, noise = 0.0f;              ///< 0 all A, 1 all B
    float cutoff = 0.6f, resonance = 0.0f, envAmount = 0.4f, track = 0.5f;   ///< track: octaves an octave
    float fAttack = 0.0f, fDecay = 0.5f, fSustain = 0.3f, fRelease = 0.3f;
    float aAttack = 0.0f, aDecay = 0.5f, aSustain = 1.0f, aRelease = 0.3f;
    float glide = 0.0f, tune = 0.0f;             ///< tune: octaves, the bend in it
    float velFilter = 0.0f, velAmp = 0.0f;
    float spread = 0.0f, width = 0.0f;           ///< how far the voices are from each other: their parts, and in stereo
    float volume = 1.0f;
};

/// @brief CUTOFF's knob: ten and a half octaves up from 16 Hz, evenly (the 600's processor sets it; the Pro-One's pot is
///        done by 7).
inline float cutoffHz(float knob) { return 16.0f * std::exp2(10.5f * knob); }

class Voices {
public:
    static constexpr int count = 6, groups = 2, chunk = 8, over = p1::Board::oversample;
    static constexpr float knobAtFull = 0.55f;   ///< The Pro-One's MIXER knob an oscillator is at with MIXER all its way: just before the VCA rounds it off.

    Voices() { prepare(48000.0f); }

    void prepare(float sampleRate)
    {
        fs = sampleRate > 8000.0f ? sampleRate : 48000.0f;
        fsOver = fs * static_cast<float>(over);
        const double beta = 7.857;   // the Board's own filter: a windowed sinc (Kaiser, 80 dB) across half the rate
        const auto bessel = [](double x) {
            double s = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k) term *= (x / (2.0 * k)) * (x / (2.0 * k)), s += term;
            return s;
        };
        double total = 0.0;
        for (int i = 0; i < taps; ++i) {
            const double t = i - 0.5 * (taps - 1), x = t / over, sinc = std::fabs(x) < 1e-9 ? 1.0 : std::sin(M_PI * x) / (M_PI * x);
            const double r = 2.0 * i / (taps - 1) - 1.0, w = bessel(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / bessel(beta);
            fir[i] = static_cast<float>(sinc * w), total += sinc * w;
        }
        for (float& x : fir) x = static_cast<float>(x / total);
        std::uint32_t seed = 0x9E3779B9u;
        const auto next = [&] { return seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5, seed; };
        for (int g = 0; g < groups; ++g) {
            group[g] = Group{};
            for (int l = 0; l < lanes; ++l) {
                for (F& t : group[g].tolerance) {
                    float s = 0.0f;
                    for (int k = 0; k < 6; ++k) s += static_cast<float>(next() >> 8) / 16777216.0f;
                    t[l] = std::clamp((s - 3.0f) * 1.41421f, -2.0f, 2.0f);
                }
                group[g].a[l] = next(), group[g].b[l] = next(), group[g].rng[l] = next() | 1u;
            }
        }
        reset();
    }
    /// @brief Quiet at once; the oscillators run on.
    void reset()
    {
        for (Group& g : group) {
            g.gate = g.trigger = g.attacking = g.filtAttacking = I{};
            g.filt = g.amp = g.ampWas = F{};
        }
        std::fill(std::begin(line), std::end(line), 0.0f);
        lineAt = 0, lfoPhase = 0.0f, fresh = true;
    }

    void start(int voice, int note, float velocity)
    {
        Group& g = group[voice / lanes];
        const int l = voice % lanes;
        g.goal[l] = static_cast<float>(note - p1::Micro::midiOfCode0) / 12.0f;
        if (!pitched[static_cast<std::size_t>(voice)]) g.volts[l] = g.goal[l], pitched[static_cast<std::size_t>(voice)] = true;
        g.gate[l] = g.trigger[l] = -1;
        g.velocity[l] = velocity;
    }
    /// @brief Another note without its envelopes starting again.
    void move(int voice, float note) { group[voice / lanes].goal[voice % lanes] = (note - static_cast<float>(p1::Micro::midiOfCode0)) / 12.0f; }
    void stop(int voice) { group[voice / lanes].gate[voice % lanes] = 0; }
    /// @brief Octaves this voice alone is off by (UNISON's).
    void detune(int voice, float octaves) { group[voice / lanes].apart[voice % lanes] = octaves; }
    bool gated(int voice) const { return group[voice / lanes].gate[voice % lanes] != 0; }
    float envelope(int voice, bool amp = true) const { return (amp ? group[voice / lanes].amp : group[voice / lanes].filt)[voice % lanes] / 5.0f; }
    float lfo() const { return lfoSeen; }
    bool silent() const
    {
        for (const Group& g : group)
            if (!g.quiet()) return false;
        return true;
    }

    /// @brief The six, added up, on two sides; 1.0 is one VCA flat out.
    void run(const Sound& s, float* left, float* right, int frames)
    {
        settle(s, frames);
        for (int at = 0; at < frames; at += chunk) {
            const int n = std::min(chunk, frames - at);
            if (fresh) live = target;
            else
                for (std::size_t i = 0; i < sizeof live / sizeof(float); ++i) reinterpret_cast<float*>(&live)[i] += (reinterpret_cast<const float*>(&target)[i] - reinterpret_cast<const float*>(&live)[i]) * smooth;
            fresh = false;
            lfoRun(s, n);
            float sideL[chunk * over] = {}, sideR[chunk * over] = {};
            for (Group& g : group) voices(g, n, sideL, sideR);
            for (int i = 0; i < n; ++i) {
                for (int k = 0; k < over; ++k) {
                    const int j = i * over + k;
                    line[lineAt] = line[lineAt + taps] = sideL[j];
                    line[lineAt + 2 * taps] = line[lineAt + 3 * taps] = sideR[j];
                    if (++lineAt >= taps) lineAt = 0;
                }
                F l{}, r{};
                for (int t = 0; t < taps; t += lanes) {
                    F c, x, y;
                    std::memcpy(&c, fir + t, sizeof c), std::memcpy(&x, line + lineAt + t, sizeof x), std::memcpy(&y, line + lineAt + 2 * taps + t, sizeof y);
                    l += c * x, r += c * y;
                }
                left[at + i] = sum(l) * live.volume, right[at + i] = sum(r) * live.volume;
            }
        }
    }

private:
    static constexpr int taps = 24 * over;
    static constexpr float turn = 4294967296.0f;   ///< One cycle of a phase.
    enum Tolerance { tTuneA, tTuneB, tCutoff, tEnvAmount, tFilterTimes, tAmpTimes, tWidth, tolerances };

    /// @brief What glides to where the knobs are, a chunk at a time.
    struct Live {
        float aBase, bBase, aPw, bPw, mixA, mixB, noise, polyEnv, polyB, lfo, cut, cutEnv, track, loop, volume, pad;
    };
    struct Group {
        U a{}, b{};                              // the oscillators' phases
        I aHigh{}, bHigh{};
        F aHold{}, bHold{}, bOut{};
        F s1{}, s2{}, s3{}, s4{}, y4{}, hp{};
        F noiseLp{}, preHp1{}, preHp2{};
        F filt{}, amp{}, ampWas{};
        I gate{}, trigger{}, attacking{}, filtAttacking{};
        F volts{}, goal{}, apart{}, velocity{};
        F driftA{}, driftB{};
        F tolerance[tolerances]{};
        F offA{}, offB{}, offCut{}, offPw{}, envScale{};   // what SPREAD makes of them
        F panL{}, panR{};
        F fa{}, fd{}, fr{}, aa{}, ad{}, ar{};
        U rng{1, 2, 3, 4};
        bool quiet() const
        {
            for (int l = 0; l < lanes; ++l)
                if (gate[l] || amp[l] >= 0.06f) return false;   // p1::Board's own mark: under it nothing opens the VCA
            return true;
        }
    };

    /// @brief The knobs as the circuits' figures.
    void settle(const Sound& s, int frames)
    {
        using namespace p1;
        Panel p;
        p.modEnv = s.polyEnv, p.modOscB = s.polyB, p.modLfo = 1.0f;
        p.routeEnv = p.routeOscB = Panel::direct, p.routeLfo = Panel::wheel;
        p.aSaw = s.aSaw, p.aPulse = s.aPulse, p.aPw = s.aPw;
        p.bSaw = s.bSaw, p.bTri = s.bTri, p.bPulse = s.bPulse, p.bPw = s.bPw;
        p.lfoFreq = s.lfoRate, p.lfoTri = s.lfoShape == Sound::triangle, p.lfoPulse = s.lfoShape == Sound::square, p.lfoSaw = s.lfoShape == Sound::saw;
        p.mixA = knobAtFull * std::min(1.0f, 2.0f - 2.0f * s.mix), p.mixB = knobAtFull * std::min(1.0f, 2.0f * s.mix);
        p.resonance = s.resonance, p.filterEnv = s.envAmount;
        p.fAttack = s.fAttack, p.fDecay = s.fDecay, p.fSustain = s.fSustain, p.fRelease = s.fRelease;
        p.aAttack = s.aAttack, p.aDecay = s.aDecay, p.aSustain = s.aSustain, p.aRelease = s.aRelease;
        p.glide = s.glide;
        d = derived(p, fs);
        aTri = s.aTri ? 0.625f * circuit::sawVolts : 0.0f;
        sync = s.aSync, bKeys = s.bKeys;
        polyFreq = s.polyFreq ? 1.0f : 0.0f, polyPw = s.polyPw ? 1.0f : 0.0f, polyFilter = s.polyFilter ? 1.0f : 0.0f;
        lfoFreq = s.lfoFreq ? 1.0f : 0.0f, lfoPw = s.lfoPw ? 1.0f : 0.0f, lfoFilter = s.lfoFilter ? 1.0f : 0.0f;
        velFilter = s.velFilter, velAmp = s.velAmp;
        const float base = 1.0f + s.tune - circuit::tuneVolts;
        target.aBase = base + s.aSemis / 12.0f;
        target.bBase = base + s.bSemis / 12.0f - (s.bLow ? 5.4f : 0.0f);   // LO FREQ at 0: R141 to -15 V
        target.aPw = d.aPw, target.bPw = d.bPw;
        target.mixA = d.mixA, target.mixB = d.mixB, target.noise = 0.022f * s.noise;
        target.polyEnv = d.dirEnv, target.polyB = d.dirB;
        const float amount = std::clamp(s.lfoAmount, 0.0f, 1.0f);
        target.lfo = d.whLfo * amount * amount * amount;
        target.cut = -std::log2(cutoffHz(s.cutoff) / circuit::poleHz) * circuit::octaveVolts;
        target.cutEnv = d.cutEnv, target.track = s.track * circuit::octaveVolts;
        target.loop = d.resonance, target.volume = s.volume, target.pad = 0.0f;
        smooth = 1.0f - std::exp(-static_cast<float>(chunk) / (0.003f * fs));
        hpCoef = 1.0f - std::exp(-2.0f * circuit::pi * 1.064f / fsOver);
        pre1 = 1.0f - std::exp(-2.0f * circuit::pi * 15.9f / fsOver), pre2 = 1.0f - std::exp(-2.0f * circuit::pi * 30.8f / fsOver);
        preLp = 1.0f - std::exp(-2.0f * circuit::pi * 15900.0f / fsOver);

        static constexpr float places[count] = {-1.0f, 0.6f, -0.2f, 0.2f, -0.6f, 1.0f};
        const float pull = std::min(1.0f, static_cast<float>(frames) / fs / 12.0f), kick = 0.0008f * std::sqrt(2.0f * pull);
        for (int i = 0; i < groups; ++i) {
            Group& g = group[i];
            const auto times = [&](float k, Tolerance t) {   // a slower or a faster chip: the coefficient with its time stretched
                F r;
                for (int l = 0; l < lanes; ++l) r[l] = 1.0f - std::pow(1.0f - k, 1.0f + 0.2f * s.spread * g.tolerance[t][l]);
                return r;
            };
            g.fa = times(d.fa, tFilterTimes), g.fd = times(d.fd, tFilterTimes), g.fr = times(d.fr, tFilterTimes);
            g.aa = times(d.aa, tAmpTimes), g.ad = times(d.ad, tAmpTimes), g.ar = times(d.ar, tAmpTimes);
            for (int l = 0; l < lanes; ++l) {
                const int voice = i * lanes + l;
                const float place = voice < count ? places[voice] * s.width : 0.0f;
                g.panL[l] = voice < count ? std::sqrt(1.0f - place) : 0.0f, g.panR[l] = voice < count ? std::sqrt(1.0f + place) : 0.0f;
                if (std::fabs(g.filt[l]) < 1e-9f) g.filt[l] = 0.0f;   // no denormals
                if (std::fabs(g.amp[l]) < 1e-9f) g.amp[l] = 0.0f;
            }
            if (s.spread > 0.0f) {   // the chips' slow wander, as the Board's
                g.driftA += -g.driftA * pull + kick * gauss(g.rng);
                g.driftB += -g.driftB * pull + kick * gauss(g.rng);
            } else g.driftA = g.driftB = F{};
            g.offA = g.driftA + g.apart + g.tolerance[tTuneA] * (s.spread * 0.008f);
            g.offB = g.driftB + g.apart + g.tolerance[tTuneB] * (s.spread * 0.008f);
            g.offCut = g.tolerance[tCutoff] * (s.spread * 0.25f * circuit::octaveVolts);
            g.envScale = 1.0f + g.tolerance[tEnvAmount] * (s.spread * 0.1f);
            g.offPw = g.tolerance[tWidth] * (s.spread * 0.12f);
        }
    }
    static U draw(U& r) { return r ^= r << 13, r ^= r >> 17, r ^= r << 5, r; }
    static F uniform(U& r) { return whole(reinterpret_cast<I>(draw(r) >> 8)) * (1.0f / 16777216.0f); }
    static F gauss(U& r) { return (uniform(r) + uniform(r) + uniform(r) + uniform(r) - 2.0f) * 1.7320508f; }

    /// @brief U106, once for all: its volts for the frames to come.
    void lfoRun(const Sound& s, int n)
    {
        using namespace p1::circuit;
        for (int i = 0; i < n; ++i) {
            lfoPhase += d.lfoInc;
            if (lfoPhase >= 1.0f) {
                lfoPhase -= 1.0f;
                dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
                held = (static_cast<float>(dice >> 8) * (1.0f / 16777216.0f) - 0.5f) * 5.0f;
            }
            const float v = s.lfoShape == Sound::sampleHold ? held
                                                            : d.lSaw * sawVolts * lfoPhase + d.lPulse * (lfoPhase < lfoSquare ? pulseVolts : 0.0f) +
                                                                  d.lTri * triVolts * (1.0f - std::fabs(2.0f * lfoPhase - 1.0f)) + d.lOffset;
            lfoVolts[i] = std::clamp(v, -rail, rail);
        }
        lfoSeen = s.lfoShape >= Sound::saw && s.lfoShape != Sound::sampleHold ? lfoPhase : s.lfoShape == Sound::square ? (lfoPhase < lfoSquare ? 1.0f : 0.0f)
                  : s.lfoShape == Sound::sampleHold ? held / 5.0f + 0.5f : 1.0f - std::fabs(2.0f * lfoPhase - 1.0f);
    }

    /// @brief One 3320 cell and its buffer (p1::Board::stage).
    template <bool odd>
    static F stage(F in, F& s, F g, F share)
    {
        using namespace p1::circuit;
        F push = (in - s) * share;
        push = odd ? most(push, all(-cellLimit)) : least(push, all(cellLimit));
        const F y = within(s + g * push, -cellSwing, cellSwing);
        s = within(y + g * push, -cellSwing * 1.1f, cellSwing * 1.1f);
        return y;
    }

    /// @brief Four voices for @p n frames, added to the two sides at the high rate.
    void voices(Group& g, int n, float* sideL, float* sideR)
    {
        using namespace p1::circuit;
        // --- C141: the glide, a chunk at a time ---
        const F from = g.volts;
        for (int l = 0; l < lanes; ++l) {
            const float gap = g.goal[l] - g.volts[l];
            if (gap == 0.0f) continue;
            const float most = glideSource * std::exp(-d.glideVb / vt) / glideFarads * static_cast<float>(n) / fs;
            if (std::fabs(gap) <= 1e-5f || d.glideVb <= 0.0f) g.volts[l] = g.goal[l];
            else if (std::fabs(gap) > 0.6f) g.volts[l] += std::copysign(std::min(most, std::fabs(gap)), gap);
            else g.volts[l] = g.goal[l] - 2.0f * vt * std::asinh(std::sinh(gap / (2.0f * vt)) * std::exp(-most / (2.0f * vt)));
        }
        const F kybd = (d.glideVb <= 0.0f ? g.volts : from) - 1.0f, kybdStep = (g.volts - 1.0f - kybd) * (1.0f / static_cast<float>(n));
        const F baseA = live.aBase + g.offA, baseB = live.bBase + g.offB;
        const F pwA = live.aPw + g.offPw, pwB = live.bPw - g.offPw;

        if (g.quiet()) {   // nothing gets through: only the oscillators run on
            const auto on = [&](U& phase, F octaves) {
                const F inc = least(440.0f * pow2(octaves) / fsOver, all(0.45f));
                phase += reinterpret_cast<U>(__builtin_convertvector(inc * turn, I)) * static_cast<std::uint32_t>(n * over);
            };
            on(g.a, baseA + kybd), on(g.b, baseB + (bKeys ? kybd : all(25.0f / 12.0f)));
            // C143 stays charged to what the oscillators average, so a note starts without a thump
            const F dutyA = within(pwA * 0.2f, 0.0f, 1.0f), dutyB = within(pwB * 0.2f, 0.0f, 1.0f);
            const F mean = live.mixA * (0.5f * d.aSaw * sawVolts + 0.5f * aTri + d.aPulseLow + dutyA * d.aPulseSwing) +
                           live.mixB * (0.5f * d.bSaw * sawVolts + dutyB * d.bPulse * pulseVolts + 0.5f * d.bTri * triVolts + d.bOffset);
            g.s1 = g.s2 = g.s3 = g.s4 = g.y4 = g.hp = within(mean, -cellSwing, cellSwing);
            g.ampWas = F{};
            g.filt *= pow1(1.0f - g.fr, n), g.amp *= pow1(1.0f - g.ar, n);
            g.trigger = g.attacking = g.filtAttacking = I{};
            return;
        }

        const F openness = 1.0f - velAmp * (1.0f - g.velocity * g.velocity), contourOf = g.envScale * (1.0f - velFilter * (1.0f - g.velocity));
        const bool noisy = live.noise > 1e-6f;
        const I aPulse = d.aPulseSwing != 0.0f ? I{-1, -1, -1, -1} : I{}, bPulse = d.bPulse != 0.0f ? I{-1, -1, -1, -1} : I{};
        const I aCorner = aTri != 0.0f ? I{-1, -1, -1, -1} : I{}, bCorner = d.bTri != 0.0f ? I{-1, -1, -1, -1} : I{};
        const float step = 1.0f / static_cast<float>(over);
        for (int i = 0; i < n; ++i) {
            const F key = kybd + kybdStep * static_cast<float>(i + 1);
            // --- U116, U117 ---
            const auto envelope = [&](F& v, F ka, F kd, F kr, float sustain, I attacking) {
                const F to = g.gate ? (attacking ? all(envAim) : all(sustain)) : F{}, k = g.gate ? (attacking ? ka : kd) : kr;
                v += (to - v) * k;
                const I done = attacking & (v >= envPeak);
                v = done ? all(envPeak) : v;
                return attacking & ~done;
            };
            g.attacking = (g.attacking | g.trigger) & g.gate;
            g.filtAttacking = (g.filtAttacking | g.trigger) & g.gate;
            g.trigger = I{};
            g.filtAttacking = envelope(g.filt, g.fa, g.fd, g.fr, d.fs, g.filtAttacking);
            g.attacking = envelope(g.amp, g.aa, g.ad, g.ar, d.as, g.attacking);
            const F amp = softplus((g.amp * openness * (1.0f + 1.0f / 47.0f) + 15.0f / 47.0f - 0.58f) / 0.03f) * (0.03f / 4.846f);
            const F ampStep = (amp - g.ampWas) * step;

            const F contour = g.filt * contourOf;
            const F wheel = all(live.lfo * lfoVolts[i]);
            const F slowDirect = live.polyEnv * contour;
            const F slowA = baseA + key + lfoFreq * wheel;
            const F slowB = baseB + (bKeys ? key : all(25.0f / 12.0f)) + lfoFreq * wheel;   // not of the keys: middle C
            const F slowCut = live.cut + g.offCut - live.track * (key - 25.0f / 12.0f) - live.cutEnv * contour - (2000.0f / 39000.0f) * lfoFilter * wheel;
            const F widthsA = (pwA - lfoPw * wheel) * 0.2f, widthB = (pwB - lfoPw * wheel) * 0.2f;

            for (int k = 0; k < over; ++k) {
                const F direct = within(slowDirect + live.polyB * g.bOut, -rail, rail);

                // --- U103, OSC B ---
                const F incB = least((440.0f / fsOver) * pow2(within(slowB, -40.0f, 40.0f)), all(0.45f));
                const U wasB = g.b;
                g.b += reinterpret_cast<U>(__builtin_convertvector(incB * turn, I));
                const F phB = whole(reinterpret_cast<I>(g.b >> 8)) * (1.0f / 16777216.0f);
                const I wrapB = reinterpret_cast<I>(g.b < wasB), lowB = reinterpret_cast<I>(phB < widthB);
                const I halfB = reinterpret_cast<I>((wasB < 0x80000000u) & (g.b >= 0x80000000u)) & bCorner;
                F before{}, now{}, sinceB{};
                if (const I events = wrapB | ((lowB ^ g.bHigh) & bPulse) | halfB; any(events)) {
                    for (int l = 0; l < lanes; ++l) {
                        if (!events[l]) continue;
                        const float inc = incB[l], ph = phB[l], width = widthB[l];
                        float b = 0.0f, a = 0.0f;
                        bool high = g.bHigh[l] != 0;
                        if (wrapB[l]) {
                            const float since = std::clamp(ph / inc, 0.0f, 1.0f);
                            sinceB[l] = since;
                            float height = -sawVolts * d.bSaw;
                            if (!high && width > 0.0f) high = true, height += pulseVolts * d.bPulse;
                            edge(height, since, b, a);
                            corner(2.0f * sawVolts * inc * d.bTri, since, b, a);
                        } else if (halfB[l]) corner(-2.0f * sawVolts * inc * d.bTri, std::clamp((ph - 0.5f) / inc, 0.0f, 1.0f), b, a);
                        if (high && ph >= width) high = false, edge(-pulseVolts * d.bPulse, std::clamp((ph - width) / inc, 0.0f, 1.0f), b, a);
                        else if (!high && ph < width && !wrapB[l]) high = true, edge(pulseVolts * d.bPulse, 0.5f, b, a);
                        g.bHigh[l] = high ? -1 : 0;
                        before[l] = b, now[l] = a;
                    }
                }
                if (d.bPulse == 0.0f) g.bHigh = lowB;
                const F rawB = d.bSaw * sawVolts * phB + (g.bHigh ? all(d.bPulse * pulseVolts) : F{}) + d.bTri * triVolts * (1.0f - size(2.0f * phB - 1.0f)) + d.bOffset;
                g.bOut = within(g.bHold + before, -rail, rail);
                g.bHold = rawB + now;

                // --- U102, OSC A; Q101 resets it on OSC B's sawtooth edge ---
                const F incA = least((440.0f / fsOver) * pow2(within(slowA + polyFreq * direct, -40.0f, 40.0f)), all(0.45f));
                const F widthA = widthsA - polyPw * 0.2f * direct;
                const U wasA = g.a;
                g.a += reinterpret_cast<U>(__builtin_convertvector(incA * turn, I));
                before = F{}, now = F{};
                if (sync && any(wrapB)) {
                    for (int l = 0; l < lanes; ++l) {
                        if (!wrapB[l]) continue;
                        const float inc = incA[l], since = sinceB[l];
                        float ran = static_cast<float>(wasA[l]) / turn + inc * (1.0f - since), b = 0.0f, a = 0.0f;   // where it was when the reset came
                        bool high = g.aHigh[l] != 0;
                        const auto rise = [&](float height) {
                            if (!high && widthA[l] > 0.0f) high = true, height += d.aPulseSwing;
                            return height;
                        };
                        if (ran >= 1.0f) {
                            ran -= 1.0f;
                            const float at = std::clamp(since + ran / inc, 0.0f, 1.0f);
                            edge(rise(-sawVolts * d.aSaw), at, b, a);
                            corner(4.0f * aTri * inc, at, b, a);
                        }
                        edge(rise(-sawVolts * ran * d.aSaw - aTri * (1.0f - std::fabs(2.0f * ran - 1.0f))), since, b, a);
                        const float ph = inc * since;
                        g.a[l] = static_cast<std::uint32_t>(ph * turn);
                        if (high && ph >= widthA[l]) high = false, edge(-d.aPulseSwing, std::clamp((ph - widthA[l]) / inc, 0.0f, 1.0f), b, a);
                        g.aHigh[l] = high ? -1 : 0;
                        before[l] = b, now[l] = a;
                    }
                }
                const F phA = whole(reinterpret_cast<I>(g.a >> 8)) * (1.0f / 16777216.0f);
                const I reset = sync ? wrapB : I{};
                const I wrapA = reinterpret_cast<I>(g.a < wasA) & ~reset, lowA = reinterpret_cast<I>(phA < widthA);
                const I halfA = reinterpret_cast<I>((wasA < 0x80000000u) & (g.a >= 0x80000000u)) & aCorner & ~reset;
                if (const I events = wrapA | ((lowA ^ g.aHigh) & aPulse & ~reset) | halfA; any(events)) {
                    for (int l = 0; l < lanes; ++l) {
                        if (!events[l]) continue;
                        const float inc = incA[l], ph = phA[l], width = widthA[l];
                        float b = 0.0f, a = 0.0f;
                        bool high = g.aHigh[l] != 0;
                        if (wrapA[l]) {
                            const float since = std::clamp(ph / inc, 0.0f, 1.0f);
                            float height = -sawVolts * d.aSaw;
                            if (!high && width > 0.0f) high = true, height += d.aPulseSwing;
                            edge(height, since, b, a);
                            corner(4.0f * aTri * inc, since, b, a);
                        } else if (halfA[l]) corner(-4.0f * aTri * inc, std::clamp((ph - 0.5f) / inc, 0.0f, 1.0f), b, a);
                        if (high && ph >= width) high = false, edge(-d.aPulseSwing, std::clamp((ph - width) / inc, 0.0f, 1.0f), b, a);
                        else if (!high && ph < width && !wrapA[l]) high = true, edge(d.aPulseSwing, 0.5f, b, a);
                        g.aHigh[l] = high ? -1 : 0;
                        before[l] = b, now[l] = a;
                    }
                }
                if (d.aPulseSwing == 0.0f) g.aHigh = lowA;
                const F rawA = d.aSaw * sawVolts * phA + aTri * (1.0f - size(2.0f * phA - 1.0f)) + d.aPulseLow + (g.aHigh ? all(d.aPulseSwing) : F{});
                const F aOut = g.aHold + before;
                g.aHold = rawA + now;

                // --- Q103's noise, then U108's preamp ---
                F in = live.mixA * aOut + live.mixB * g.bOut + (uniform(g.rng) - 0.5f) * cellHiss;
                if (noisy) {
                    const F source = gauss(g.rng) * live.noise;
                    g.preHp1 += (source - g.preHp1) * pre1;
                    g.noiseLp += ((source - g.preHp1) * (1.0f + 1.0e6f / 4700.0f) - g.noiseLp) * preLp;
                    g.preHp2 += (g.noiseLp - g.preHp2) * pre2;
                    in += d.mixNoise * within(g.noiseLp - g.preHp2, -rail, rail);
                }

                // --- U111, the filter (see p1::Board::process) ---
                const F pin12 = slowCut - (2000.0f / 39000.0f) * polyFilter * direct;
                const F hz = within(poleHz * pow2(within(pin12 * (-1.0f / octaveVolts), -40.0f, 40.0f)), 4.0f, 0.3f * fsOver);
                const F c = tanSmall(hz * (pi / fsOver));
                const F share = 1.0f / (1.0f + c), G = c * share, G2 = G * G, G4 = G2 * G2;   // 1 - G is the share too
                const F rest = share * (G2 * G * g.s1 + G2 * g.s2 + G * g.s3 + g.s4);
                constexpr float swing = rail / bufferGain;
                const F secant = tanhShare(within(g.y4 - g.hp, -swing, swing) * qSlope);
                const F ahead = (G4 * in + rest) / (1.0f + live.loop * secant * G4);
                const F pair = within(ahead - g.hp, -swing, swing);
                const F back = live.loop * pair * tanhShare(pair * qSlope);
                const F y1 = stage<true>(in - back, g.s1, c, share);
                const F y2 = stage<false>(y1, g.s2, c, share);
                const F y3 = stage<true>(y2, g.s3, c, share);
                g.y4 = stage<false>(y3, g.s4, c, share);

                // --- C143, U110's buffer, the final VCA ---
                const F ac = g.y4 - g.hp;
                g.hp += ac * hpCoef;
                const F x = within(bufferGain * ac, -rail, rail) * (1.0f / vcaLinearVolts), m = size(x);
                const F bend = (least(m, all(1.2f)) - 0.8f) * 2.5f;
                const F shaped = m <= 0.8f ? x : signedAs(0.8f + 0.4f * (bend - 0.5f * bend * bend), x);
                const F vca = (g.ampWas + ampStep * static_cast<float>(k + 1)) * shaped;
                sideL[i * over + k] += sum(vca * g.panL);
                sideR[i * over + k] += sum(vca * g.panR);
            }
            g.ampWas = amp;
        }
    }
    static F pow1(F x, int n)
    {
        F r = all(1.0f);
        for (int i = 0; i < n; ++i) r *= x;
        return r;
    }

    float fs = 48000.0f, fsOver = 192000.0f;
    Group group[groups];
    std::array<bool, count> pitched{};           // it has had a note: the next glides from there
    p1::Derived d;
    Live live{}, target{};
    float smooth = 1.0f, hpCoef = 0.0f, pre1 = 0.0f, pre2 = 0.0f, preLp = 0.0f, aTri = 0.0f;
    float polyFreq = 0, polyPw = 0, polyFilter = 0, lfoFreq = 0, lfoPw = 0, lfoFilter = 0, velFilter = 0, velAmp = 0;
    bool sync = false, bKeys = true, fresh = true;
    float lfoPhase = 0.0f, held = 0.0f, lfoSeen = 0.0f, lfoVolts[chunk] = {};
    std::uint32_t dice = 0x2545F491u;
    alignas(16) float fir[taps] = {};
    alignas(16) float line[4 * taps] = {};       // each side twice over, so the filter reads it in one go
    int lineAt = 0;
};

}  // namespace p6
