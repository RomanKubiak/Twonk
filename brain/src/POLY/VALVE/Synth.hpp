#pragma once

/// @file Synth.hpp
/// @brief The valve synth: two tube oscillators and a sub, a ring modulator, noise, a mixer, the tube filter and the
///        tube VCA; three envelopes and two LFOs, which are not tubes. One path for the sound, two notes: the lower
///        key has oscillator 1 (and the sub), the higher oscillator 2, one key alone has both.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "Bench.hpp"
#include "Describe.hpp"

namespace valve {

/// @brief 2^x, to a few parts in a million.
inline float exp2f_(float x)
{
    x = std::clamp(x, -60.0f, 60.0f);
    const float whole = std::floor(x), f = x - whole;
    const float m = 1.0f + f * (0.693147180f + f * (0.240226507f + f * (0.0555041087f + f * (0.00961812911f + f * 0.00135f))));
    return std::ldexp(m, static_cast<int>(whole));
}

struct Random {
    std::uint32_t s = 0x9E3779B9u;
    float next()   ///< -1..1
    {
        s ^= s << 13, s ^= s >> 17, s ^= s << 5;
        return static_cast<float>(static_cast<std::int32_t>(s)) * 4.656613e-10f;
    }
};

/// @brief An envelope as a capacitor makes it: up towards a third over the top, down towards where it is to stay.
class Envelope {
public:
    void set(float a, float d, float s, float r, float rate)
    {
        up = 1.0f - std::exp(-1.386f / (a * rate));
        down = 1.0f - std::exp(-3.0f / (d * rate));
        off = 1.0f - std::exp(-3.0f / (r * rate));
        hold = s;
    }
    void key(bool on) { rising = on, held = on; }
    void quiet() { rising = held = false, now = 0.0f; }
    bool holds() const { return held; }
    float next()
    {
        if (rising) {
            now += up * (1.3333f - now);
            if (now >= 1.0f) now = 1.0f, rising = false;
        } else if (held) now += down * (hold - now);
        else {
            now -= off * now;
            if (now < 2e-5f) now = 0.0f;
        }
        return now;
    }
    float now = 0.0f;

private:
    float up = 0.1f, down = 0.01f, off = 0.01f, hold = 1.0f;
    bool rising = false, held = false;
};

class Lfo {
public:
    void start() { phase = 0.0; }
    float next(double step, int shape, Random& random)
    {
        phase += step;
        round = phase >= 1.0;
        if (round) phase -= std::floor(phase), last = random.next();
        const float p = static_cast<float>(phase);
        switch (shape) {
        case 0: return std::sin(6.2831853f * p);
        case 1: return 4.0f * std::fabs(std::fmod(p + 0.75f, 1.0f) - 0.5f) - 1.0f;   // from the middle up, as the sine
        case 2: return 1.0f - 2.0f * p;
        case 3: return p < 0.5f ? 1.0f : -1.0f;
        default: return last;
        }
    }

    bool round = false;   ///< a turn of it began with this sample
private:
    double phase = 0.0;
    float last = 0.0f;
};

/// @brief An oscillator: the ramp of its capacitor, its stroke back, and the unsteadiness of its tube.
class Oscillator {
public:
    void set(const Core& c, double dt) { follow = 1.0 - std::exp(-dt * 2.2 / c.stroke); }
    /// @brief One sample of the ramp, -1..1, at @p hz.
    float next(const Core& c, double hz, double dt, float age, Random& random)
    {
        const double step = std::min(hz, c.highest) * dt * wander;
        phase += step;
        if (phase >= 1.0) {
            phase -= std::floor(phase);
            turn = (turn + 1) & 3;
            wander = 1.0 + 2.0 * static_cast<double>(age) * c.jitter * static_cast<double>(random.next());
        }
        double saw = 2.0 * phase - 1.0;
        if (step < 0.5) {   // the stroke's corner, without what would fold back
            if (phase < step) { const double t = phase / step; saw -= t + t - t * t - 1.0; }
            else if (phase > 1.0 - step) { const double t = (phase - 1.0) / step; saw -= t * t + t + t + 1.0; }
        }
        saw += c.bend * (1.0 - saw * saw) - c.bend * 0.667;
        round += follow * (saw - round);   // the stroke takes its time
        return static_cast<float>(round);
    }
    /// @brief The divided octaves, as a triangle: a flip-flop folds the ramp.
    float sub(int octaves) const
    {
        const double p = octaves == 1 ? 0.5 * ((turn & 1) + phase) : 0.25 * (turn + phase);
        return static_cast<float>(1.0 - 4.0 * std::fabs(p - 0.5));
    }

private:
    double phase = 0.0, round = 0.0, wander = 1.0, follow = 1.0;
    int turn = 0;
};

/// @brief Half the rate, by 47 taps.
class Halver {
public:
    Halver()
    {
        double sum = 0.0;
        for (int i = 0; i < taps; ++i) {
            const double x = i - (taps - 1) / 2, w = 0.42 + 0.5 * std::cos(2.0 * ms::pi * x / (taps + 1)) + 0.08 * std::cos(4.0 * ms::pi * x / (taps + 1));
            const double y = (x == 0.0 ? 0.5 : std::sin(0.5 * ms::pi * x) / (ms::pi * x)) * w;
            h[static_cast<std::size_t>(i)] = static_cast<float>(y), sum += y;
        }
        for (float& x : h) x = static_cast<float>(static_cast<double>(x) / sum);
    }
    float next(float a, float b)
    {
        push(a), push(b);
        const float* x = &line[static_cast<std::size_t>(at)];
        float y = h[(taps - 1) / 2] * x[(taps - 1) / 2];
        for (int i = 0; i < taps; i += 2) y += h[static_cast<std::size_t>(i)] * x[i];   // the others but the middle are nothing
        return y;
    }

private:
    static constexpr int taps = 47;   // (taps - 1) / 2 is odd: the even ones are those that count
    void push(float v)
    {
        at = at == 0 ? taps - 1 : at - 1;
        line[static_cast<std::size_t>(at)] = line[static_cast<std::size_t>(at + taps)] = v;
    }
    std::array<float, taps> h{};
    std::array<float, 2 * taps> line{};
    int at = 0;
};

/// @brief The mains part: a supply that follows what moves it, gives way under the load and hums, and the cathodes'
///        warmth, which takes its time.
class Power {
public:
    static constexpr double usual = 150.0, least = 20.0, most = 250.0;   ///< volts
    void prepare(double dt_) { dt = dt_, follow = 1.0 - std::exp(-2.0 * ms::pi * 2000.0 * dt), down = 1.0 - std::exp(-dt / 0.015), up = 1.0 - std::exp(-dt / 0.18); }
    /// @brief One sample: towards @p want volts, with @p load of all it could be asked for, 0..1.
    double next(double want, double load, double sag, double hum)
    {
        if (sag > 0.0 || hum > 0.0) {
            drawn += (load > drawn ? down : up) * (load - drawn);
            phase += 100.0 * dt;   // a full wave of 50 Hz
            if (phase >= 1.0) phase -= 1.0;
            const double ripple = phase < 0.2 ? 1.0 - 5.0 * phase : 1.25 * (phase - 0.2);   // charged quickly, emptied slowly
            want *= (1.0 - 0.8 * sag * drawn) * (1.0 - 0.35 * hum * (0.4 + 0.6 * drawn) * ripple);
        }
        want = std::clamp(want, least, most);
        volts += follow * (want - volts);
        if (std::fabs(want - volts) < 1e-3) volts = want;
        return volts;
    }
    /// @brief @p seconds of the heaters at @p share of their volts: they glow by their watts, and lose them by the
    ///        fourth power of their heat; tungsten resists more when hot.
    void heat(double share, double seconds)
    {
        const double end = std::pow(share, 2.0 / 5.2);
        if (cold) kelvin = {end, end}, cold = false;
        const auto to = [&](double& x, double slow) {
            for (double left = seconds; left > 0.0; left -= 0.05) x += std::min(left, 0.05) / slow * (share * share * std::pow(x, -1.2) - x * x * x * x);
            if (std::fabs(x - end) < 1e-5) x = end;
        };
        to(kelvin[0], 20.0), to(kelvin[1], 1.5);
        for (std::size_t i = 0; i < 2; ++i) {   // Richardson's law, an oxide cathode of 1.05 eV at 1050 K
            const double e = kelvin[i] * kelvin[i] * std::exp(-11.6 * (1.0 / kelvin[i] - 1.0));
            lost[i] = kelvin[i] >= 0.9999 ? 0.0 : std::sqrt(std::max(0.0, 1.0 / (e * e) - 1.0));
        }
    }
    /// @brief One over the most amps a cathode gives, for one that gives @p emits when hot.
    float starve(double emits, bool direct) const { return static_cast<float>(lost[direct ? 1 : 0] / emits); }
    double volts = usual;
    std::array<double, 2> kelvin{1.0, 1.0};   ///< of their usual heat: a cathode's, a filament's

private:
    double dt = 1e-5, follow = 1.0, down = 0.01, up = 0.001, drawn = 0.0, phase = 0.0;
    std::array<double, 2> lost{};
    bool cold = true;
};

class Synth {
public:
    static constexpr int over = 2;
    void prepare(float sampleRate)
    {
        rate = sampleRate;
        ladder.prepare(static_cast<double>(rate) * over);
        power.prepare(1.0 / (static_cast<double>(rate) * over));
        slowly = 1.0f - std::exp(-2.0f * static_cast<float>(ms::pi) * 6.0f / (rate * over));
        blocker = 1.0f - std::exp(-2.0f * static_cast<float>(ms::pi) * 8.0f / rate);
        warm = false;
    }
    /// @brief Other tubes are in: the filter finds its voltages anew.
    void settle() { ladder.reset(); }
    void quiet()
    {
        for (Envelope& e : env) e.quiet();
        ladder.reset();
        keys.fill(0), count = 0, pedal = false;
        gate = false;
        mixLow = outLow = low = 0.0f;
    }
    // ---- the keys
    void noteOn(int note, int velocity, const float* v)
    {
        lift(note);
        if (count == static_cast<int>(stack.size())) lift(stack[0]);
        stack[static_cast<std::size_t>(count++)] = static_cast<std::uint8_t>(note);
        keys[static_cast<std::size_t>(note)] = 1;
        touch = static_cast<float>(velocity) / 127.0f;
        const bool first = !gate;
        gate = true;
        assign(v);
        if (first && v[vGlide] < 0.002f) glide[0] = target[0], glide[1] = target[1];
        if (first || v[vRetrig] < 0.5f) {
            env[0].key(true), env[1].key(true);
            if (first || v[vEnv3By] < 0.5f) env[2].key(true);   // by an LFO or the clock: it begins with the first key, and again with each of theirs
            for (int i = 0; i < 2; ++i)
                if (v[vReset1 + i] > 0.5f) lfo[i].start();
        }
    }
    void noteOff(int note, const float* v)
    {
        if (keys[static_cast<std::size_t>(note)] == 0) return;
        if (pedal) { keys[static_cast<std::size_t>(note)] = 2; return; }
        lift(note);
        released(v);
    }
    void sustain(bool on, const float* v)
    {
        pedal = on;
        if (on) return;
        for (int n = 0; n < 128; ++n)
            if (keys[static_cast<std::size_t>(n)] == 2) lift(n);
        if (gate) released(v);
    }
    void allOff(const float* v)
    {
        pedal = false;
        for (int n = 0; n < 128; ++n) lift(n);
        if (gate) released(v);
    }
    bool held() const { return gate; }
    bool still() const { return !gate && env[0].now == 0.0f && env[1].now == 0.0f && (env[2].now == 0.0f || !third); }
    float bend = 0.0f, wheel = 0.0f;   ///< -1..1, 0..1
    double beat = 0.0, beatsPerFrame = 0.0, bar = 4.0;   ///< the clock where the next @ref run begins, in quarter notes

    /// @brief @p n samples to @p out, with the values @p v.
    void run(const Bench& b, const float* v, float* out, int n)
    {
        // what is turned goes there over the block
        std::array<float, lateFirst> to;
        for (int i = 0; i < lateFirst; ++i) to[static_cast<std::size_t>(i)] = v[i];
        to[vCutoff] = std::log2(std::max(v[vCutoff], 8.0f) / static_cast<float>(Followers::lowest));
        to[vDrive] = 0.12f * std::pow(40.0f, v[vDrive]);
        to[vVcaDrive] = 0.10f * std::pow(30.0f, v[vVcaDrive]);
        to[vLevel] = std::pow(10.0f, v[vLevel] / 20.0f);
        to[vReso] = v[vReso] * v[vReso] * 3.6f + v[vReso] * 3.0f;
        for (int i = vPitchLfo1; i <= vPitchNoise; ++i) to[static_cast<std::size_t>(i)] = 48.0f * v[i] * v[i] * v[i];
        to[vPitchEnv3] = 48.0f * v[vPitchEnv3] * v[vPitchEnv3] * v[vPitchEnv3];
        for (int i : {static_cast<int>(vRate1Env3), static_cast<int>(vRate2Env3)}) to[static_cast<std::size_t>(i)] = 8.0f * v[i] * std::fabs(v[i]);   // octaves
        for (int i : {static_cast<int>(vFilterEnv), static_cast<int>(vFilterLfo1), static_cast<int>(vFilterLfo2), static_cast<int>(vFilterEnv2), static_cast<int>(vFilterEnv3), static_cast<int>(vFilterNoise), static_cast<int>(vFilterOsc1), static_cast<int>(vFilterOsc2)})
            to[static_cast<std::size_t>(i)] = 7.0f * v[i] * std::fabs(v[i]);
        for (int i = vLevel1; i <= vLevelNoise; ++i) to[static_cast<std::size_t>(i)] = v[i] * v[i];
        for (int i = vSupplyEnv1; i <= vSupplyOsc1; ++i) to[static_cast<std::size_t>(i)] = 200.0f * v[i] * std::fabs(v[i]);
        to[vSupplyEnv3] = 200.0f * v[vSupplyEnv3] * std::fabs(v[vSupplyEnv3]);
        to[vCurrent] = std::sqrt(std::max(v[vCurrent], 0.0f));
        if (!warm) now = to, warm = true;
        std::array<float, lateFirst> step;
        for (std::size_t i = 0; i < step.size(); ++i) step[i] = (to[i] - now[i]) / static_cast<float>(n);

        for (int e = 0; e < 2; ++e) env[e].set(v[vA1 + 4 * e], v[vD1 + 4 * e], v[vS1 + 4 * e], v[vR1 + 4 * e], rate);
        env[2].set(v[vA3], v[vD3], v[vS3], v[vR3], rate);
        third = v[vVolEnv3] != 0.0f;   // else its end need not be waited for
        const float sliding = v[vGlide] < 0.002f ? 1.0f : 1.0f - std::exp(-3.0f / (v[vGlide] * rate));
        const double dt = 1.0 / (static_cast<double>(rate) * over);
        const int pitchTo = static_cast<int>(std::lround(v[vPitchTo]));
        const int subOctaves = v[vSubOct] < 0.5f ? 1 : 2;
        const bool sine = v[vSubShape] > 0.5f, steep = v[vSlope] > 0.5f;
        const float dark = 1.0f - std::exp(-2.0f * static_cast<float>(ms::pi) * 120.0f * std::pow(150.0f, v[vColour]) / rate);
        const float noiseGain = std::sqrt((2.0f - dark) / dark) * 0.6f;
        const Pair &shaper = *b.shaper, &vca = *b.vca;
        const Pair* const ring = b.ring.get();
        // whose power it is that is turned
        const int powerTo = static_cast<int>(std::lround(v[vPowerTo]));
        const bool toFilter = powerTo == 0 || powerTo == 1, toVca = powerTo == 0 || powerTo == 2, toOsc = powerTo == 0 || powerTo == 3;
        power.heat(static_cast<double>(v[vHeater]), static_cast<double>(n) / static_cast<double>(rate));
        const auto cold = [&](bool there, double emits, int s) { return there ? power.starve(emits, b.direct[static_cast<std::size_t>(s)]) : 0.0f; };
        const float shaperCold = cold(toOsc, shaper.emits, sShaper), ringCold = ring ? cold(toOsc, ring->emits, sRing) : 0.0f, ringAmpCold = cold(toOsc, b.ringAmp.emits, sRingAmp), vcaCold = cold(toVca, vca.emits, sVca);
        const float oscCold[2] = {cold(toOsc, b.osc[0].out.emits, sOsc1), cold(toOsc, b.osc[1].out.emits, sOsc2)};
        Ladder::Feed feed;
        feed.starve = cold(toFilter, b.filter->emits, sFilter), feed.backStarve = cold(toFilter, b.resonance->emits, sResonance);
        Rail oscRail, vcaRail;
        const int startedBy = static_cast<int>(std::lround(v[vEnv3By])), warpBy[2] = {static_cast<int>(std::lround(v[vWarpBy1])), static_cast<int>(std::lround(v[vWarpBy2]))};
        const bool triangle[2] = {v[vTri1] > 0.5f, v[vTri2] > 0.5f};
        const double lengths[] = {0.125, 0.25, 0.5, 1.0, 2.0, bar, 2.0 * bar, 4.0 * bar}, every = lengths[std::clamp(static_cast<int>(std::lround(v[vEnv3Every])), 0, 7)];
        const bool sounds = gate || v[vOpen] > 0.0f;   // there is something for the third envelope to move
        if (!sounds && env[2].holds()) env[2].key(false);
        const double sag = static_cast<double>(v[vSag]), hum = static_cast<double>(v[vHum]);
        const bool steady = v[vSupply] == static_cast<float>(Power::usual) && now[vSupply] == v[vSupply] && power.volts == Power::usual && v[vSupplyEnv3] == 0.0f && now[vSupplyEnv3] == 0.0f && sag <= 0.0 && hum <= 0.0
                            && std::all_of(v + vSupplyEnv1, v + vSupplyOsc1 + 1, [](float x) { return x == 0.0f; })
                            && std::all_of(now.begin() + vSupplyEnv1, now.begin() + vSupplyOsc1 + 1, [](float x) { return x == 0.0f; });
        const float shaperSwing = static_cast<float>(shaper.parts.swing), ringSwing = ring ? static_cast<float>(ring->parts.swing) : 1.0f, vcaSwing = static_cast<float>(vca.parts.swing);
        const float filterSwing = static_cast<float>(b.filter->parts.swing);
        // the folders have the shaper's tubes, the same tail and the same heat: how much of their sound is left
        const Folder& folder = *b.fold;
        const float foldLevel = toOsc ? shaper.at(2.0f * shaperSwing, std::sqrt(std::max(v[vCurrent], 0.0f)), Rail{}, shaperCold) / std::max(0.01f, shaper.at(2.0f * shaperSwing, 1.0f)) : 1.0f;
        // two pairs, their plates crossed over, the tail's current shared between them; the second a little the weaker
        const auto pairs = [&](float x, float share, float tail, const Rail& rail, float starve) { return ring->at(x + ring->null, tail * std::sqrt(0.5f + share), rail, starve) - 0.98f * ring->at(x + ring->null, tail * std::sqrt(0.5f - share), rail, starve); };
        const float ringGain = ring ? 0.8f / std::max(0.01f, std::fabs(pairs(0.7f * ringSwing, 0.5f, 1.0f, Rail{}, 0.0f))) : 1.0f;
        const float sineIn = b.sineDrive * shaperSwing, sineLevel = 1.0f / std::max(0.05f, shaper.at(sineIn, 1.0f));
        const float vcaGain = 3.5f / static_cast<float>(std::max(1e-6, vca.gain * vca.parts.swing));
        mixer.set(b.mixer, 6.0, dt), output.set(b.output, 3.0, dt), ringOp.set(b.ringOp, 4.0, dt);
        ironIn.set(b.iron, dt), ironOut.set(b.iron, dt);
        for (int o = 0; o < 2; ++o) osc[o].set(b.osc[o], dt);
        const float velFilter = v[vVelFilter] * (touch - 1.0f) * 3.0f, velVol = 1.0f - v[vVelVol] * (1.0f - touch);

        for (int i = 0; i < n; ++i) {
            for (std::size_t p = 0; p < now.size(); ++p) now[p] += step[p];
            const float e1 = env[0].next(), e2 = env[1].next(), e3 = env[2].next();
            std::array<float, 2> l;
            for (int k = 0; k < 2; ++k) {
                glide[k] += sliding * (target[k] - glide[k]);
                drift[k] += 0.4f / rate * (random.next() * 60.0f - drift[k]);
                double hz = static_cast<double>(now[static_cast<std::size_t>(vRate1 + k)]);
                if (v[vFollow1 + k] > 0.5f) hz *= static_cast<double>(exp2f_((glide[0] - 60.0f) / 12.0f));
                if (const float faster = now[static_cast<std::size_t>(vRate1Env3 + k)] * e3; faster != 0.0f) hz = std::min(hz * static_cast<double>(exp2f_(faster)), 5000.0);
                l[static_cast<std::size_t>(k)] = lfo[k].next(hz / static_cast<double>(rate), static_cast<int>(std::lround(v[vShape1 + k])), random);
            }
            bool again = startedBy > 0 && startedBy < 3 && lfo[startedBy - 1].round;
            if (startedBy == 3) {
                const double now_ = std::floor(beat / every + 1e-9);
                again = now_ != tick, tick = now_;
            }
            beat += beatsPerFrame;
            if (again && sounds) env[2].key(true);
            coloured += dark * (random.next() - coloured);
            const float noise = coloured * noiseGain;
            // the pitches
            const float vibrato = now[vPitchLfo1] + wheel * now[vWheel] * now[vWheel] * 4.0f;
            const float moved = vibrato * l[0] + now[vPitchLfo2] * l[1] + now[vPitchEnv1] * e1 + now[vPitchEnv2] * e2 + now[vPitchEnv3] * e3 + now[vPitchNoise] * noise;
            std::array<double, 2> hz;
            for (int o = 0; o < 2; ++o) {
                const std::size_t at = static_cast<std::size_t>(vOct1 + 5 * o);
                const float note = glide[o] + 12.0f * std::round(v[at]) + std::round(v[at + 1]) + 0.01f * (now[at + 2] + now[vTune]) + bend * v[vBendRange]
                                   + 0.01f * now[vAge] * drift[o] + (pitchTo == 0 || pitchTo == o + 1 ? moved : 0.0f);
                hz[static_cast<std::size_t>(o)] = 440.0 * static_cast<double>(exp2f_((note - 69.0f) / 12.0f));
            }
            // how far the filter and the VCA are open
            const float track = now[vKeyTrack] * (0.5f * (glide[0] + glide[1]) - 60.0f) / 12.0f;
            const float open = now[vCutoff] + track + velFilter + now[vFilterEnv] * e1 + now[vFilterEnv2] * e2 + now[vFilterEnv3] * e3 + now[vFilterLfo1] * l[0] + now[vFilterLfo2] * l[1] + now[vFilterNoise] * noise;
            float volume = std::max(0.0f, now[vOpen] + (now[vVolEnv1] * e1 + now[vVolEnv2] * e2 + now[vVolEnv3] * e3) * velVol);
            volume *= std::max(0.0f, 1.0f + now[vVolLfo1] * l[0] + now[vVolLfo2] * l[1] + now[vVolNoise] * noise);
            volume = std::min(volume, 1.0f);
            const double k = static_cast<double>(now[vReso]);
            float fold[2], linear[2], cross[2];
            const float movers[5] = {l[0], l[1], e1, e2, e3};
            for (int o = 0; o < 2; ++o) {
                const auto p = static_cast<std::size_t>(o);
                const float by = movers[std::clamp(warpBy[o], 0, 4)];
                fold[o] = std::clamp(now[vFold1 + p] + now[vFoldMove1 + p] * by, 0.0f, 1.0f);
                linear[o] = std::clamp(now[vFm1 + p] + now[vFmMove1 + p] * by, 0.0f, 1.0f);
                linear[o] *= 2.0f * linear[o], cross[o] = 3.0f * now[vCross1 + p] * now[vCross1 + p];
            }
            const float drive = now[vDrive], vcaDrive = now[vVcaDrive];
            // the supply: where it is wanted, and what is asked of it (the VCA and the filter as if both were as heavy)
            const double wanted = static_cast<double>(now[vSupply] + now[vSupplyEnv1] * e1 + now[vSupplyEnv2] * e2 + now[vSupplyEnv3] * e3 + now[vSupplyLfo1] * l[0] + now[vSupplyLfo2] * l[1] + now[vSupplyNoise] * noise);
            const double shared = powerTo == 1 ? filterLoad : powerTo == 2 ? static_cast<double>(volume * volume) : 0.5 * (filterLoad + static_cast<double>(volume * volume));
            const float oscTail = toOsc ? now[vCurrent] : 1.0f, vcaTail = volume * (toVca ? now[vCurrent] : 1.0f);
            feed.backTail = toFilter ? now[vCurrent] : 1.0f;

            std::array<float, over> two;
            for (int s = 0; s < over; ++s) {
                if (!steady) {
                    const double volts = power.next(wanted + static_cast<double>(now[vSupplyOsc1] * wasOsc1), shared, sag, hum);
                    const Rail rail = Rail::at(volts / Power::usual);
                    if (toOsc) oscRail = rail;
                    if (toFilter) feed.rail = rail;
                    if (toVca) vcaRail = rail;
                }
                std::array<float, 2> wave;
                float came[2];
                for (int o = 0; o < 2; ++o) {
                    const std::size_t at = static_cast<std::size_t>(vWave1 + 5 * o);
                    double pitch = hz[static_cast<std::size_t>(o)];
                    if (cross[o] > 0.0f) pitch *= static_cast<double>(exp2f_(cross[o] * bare[1 - o]));   // into the volts an octave
                    if (linear[o] > 0.0f) pitch *= static_cast<double>(std::max(0.1f, 1.0f + linear[o] * bare[1 - o]));   // into the current: it cannot turn round, and a tenth is left, or the two could stop each other
                    const float saw = osc[o].next(b.osc[o], pitch, dt, now[vAge], random);
                    float w = b.osc[o].gas ? saw : b.osc[o].out.at(0.9f * saw, oscRail, oscCold[o]);
                    if (triangle[o]) w = 2.0f * std::fabs(w) - 1.0f;
                    if (now[at] > 1e-4f) {
                        const float pulse = shaper.at((saw - 1.0f + 2.0f * now[at + 1]) * 14.0f * shaperSwing, oscTail, oscRail, shaperCold) * 0.9f;
                        w += now[at] * (pulse - w);
                    }
                    came[o] = w;
                    if (fold[o] > 1e-4f) w += std::min(1.0f, 8.0f * fold[o]) * (foldLevel * folder.at(w * (0.5f + 2.2f * fold[o]), oscRail) - w);
                    wave[static_cast<std::size_t>(o)] = w;
                }
                bare[0] = came[0], bare[1] = came[1];
                wasOsc1 = wave[0];
                float mix = now[vLevel1] * wave[0] + now[vLevel2] * wave[1] + now[vLevelNoise] * noise;
                if (now[vLevelSub] > 1e-6f) {
                    float sub = osc[0].sub(subOctaves);
                    if (sine) sub = shaper.at(sub * sineIn, oscTail, oscRail, shaperCold) * sineLevel;
                    mix += now[vLevelSub] * 1.2f * sub;
                }
                if (now[vLevelRing] > 1e-6f) {
                    const float hot = wave[0] * (0.2f + 1.8f * now[vRingDrive]);
                    const float into = ironIn.next((b.cleanAmp ? ringOp.next(hot) : b.ringAmp.at(hot, oscRail, ringAmpCold)) * 0.8f);
                    float product;
                    if (ring) product = ringGain * pairs(into * ringSwing, 0.5f * now[vRingDepth] * std::clamp(wave[1], -1.0f, 1.0f), oscTail, oscRail, ringCold);
                    else product = b.diodes->next(into, now[vRingDepth] * wave[1]);
                    mix += now[vLevelRing] * ironOut.next(product);
                }
                mix = mixer.next(mix);
                mixLow += slowly * (mix - mixLow);   // the capacitor before the filter
                mix -= mixLow;
                const float octave = open + now[vFilterOsc1] * wave[0] + now[vFilterOsc2] * wave[1];
                const double amps = static_cast<double>(b.filter->current(octave));
                filterLoad += 0.02 * (amps / b.filter->parts.current - filterLoad);
                const Ladder::Out f = ladder.run(*b.filter, *b.resonance, static_cast<double>(mix * drive * filterSwing) * (1.0 + 0.3 * k), k, amps, feed);
                float y = static_cast<float>(steep ? f.four : f.two) / (filterSwing * (0.35f + 0.65f * drive));
                outLow += slowly * (y - outLow);
                y -= outLow;
                two[static_cast<std::size_t>(s)] = output.next(vca.at(y * vcaDrive * vcaSwing + vca.null, vcaTail, vcaRail, vcaCold) * vcaGain / (0.4f + 0.6f * vcaDrive));
            }
            float y = halver.next(two[0], two[1]);
            low += blocker * (y - low);
            y = (y - low) * now[vLevel] * 0.7f;
            out[i] = y;
            seen[0] = std::max(seen[0], e1), seen[1] = std::max(seen[1], e2), seen[5] = std::max(seen[5], e3);
            seen[4] = std::max(seen[4], volume);
            lowest = std::min(lowest, static_cast<float>(power.volts));
            seen[2] = l[0], seen[3] = l[1];
        }
        now = to;
        if (!std::isfinite(out[n - 1])) {
            std::fill_n(out, n, 0.0f);
            quiet();
        }
    }
    std::array<float, 6> seen{};
    float lowest = 1000.0f;                      ///< the supply's volts since they were last looked at
    Power power;
    std::array<float, 2> target{48.0f, 48.0f};   ///< the note each oscillator has
    int down() const { return count; }

private:
    void lift(int note)
    {
        if (keys[static_cast<std::size_t>(note)] == 0) return;
        keys[static_cast<std::size_t>(note)] = 0;
        const auto end = std::remove(stack.begin(), stack.begin() + count, static_cast<std::uint8_t>(note));
        count = static_cast<int>(end - stack.begin());
    }
    void released(const float* v)
    {
        if (count > 0) return assign(v);
        gate = false;
        for (Envelope& e : env) e.key(false);
    }
    void assign(const float* v)
    {
        if (count == 0) return;
        const auto last = static_cast<float>(stack[static_cast<std::size_t>(count - 1)]);
        if (v[vMode] > 0.5f || count == 1) target = {last, last};
        else {
            const auto [a, b] = std::minmax_element(stack.begin(), stack.begin() + count);
            target = {static_cast<float>(*a), static_cast<float>(*b)};
        }
    }

    float rate = 48000.0f, slowly = 0.001f, blocker = 0.001f;
    std::array<float, lateFirst> now{};
    bool warm = false, gate = false, pedal = false;
    std::array<std::uint8_t, 128> keys{};    // 1 held by a finger, 2 by the pedal
    std::array<std::uint8_t, 32> stack{};
    int count = 0;
    float touch = 0.8f;
    float glide[2] = {48.0f, 48.0f}, drift[2] = {};
    Envelope env[3];
    bool third = false;   // the third moves the volume
    Lfo lfo[2];
    Oscillator osc[2];
    Ladder ladder;
    Amplifier mixer, output, ringOp;
    Iron ironIn, ironOut;
    Halver halver;
    Random random;
    float bare[2] = {};        // the oscillators before their folders, a sample ago: each can move the other
    double tick = -1.0;        // the clock's last step
    double filterLoad = 0.0;   // the filter's current, of all it can take
    float wasOsc1 = 0.0f;      // a sample ago: the supply that it moves feeds it
    float coloured = 0.0f, mixLow = 0.0f, outLow = 0.0f, low = 0.0f;
};

}  // namespace valve
