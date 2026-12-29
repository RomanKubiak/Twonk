#pragma once
/// @file Choruz.hpp
/// @brief CHORUZ's engine: a chorus, ensemble and flanger steered by how loud and how high one plays.
///
/// After Choruz by GreasyCratez (https://github.com/GreasyCratez/Choruz, choruz_engine.h), whose trackers, zones, delay
/// windows and curves these are, written anew for Twonk: values of 0..1, the LFO held to the transport, a key input,
/// algorithms that glide into each other, EXT by the cable that is in. What differs is listed in
/// scripture/brain/cells/choruz.md. The original's notice:
///
///   MIT License. Copyright (c) 2026 GreasyCratez
///
///   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
///   documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
///   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
///   permit persons to whom the Software is furnished to do so, subject to the following conditions:
///
///   The above copyright notice and this permission notice shall be included in all copies or substantial portions of
///   the Software.
///
///   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
///   THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
///   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
///   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
///   SOFTWARE.
///
///   in + feedback -> delay (1 voice, or 3 a third of a turn apart) -> wet -> low-pass, DC block, knee -> FEEDBACK
///   key (the sound, or the sidechain) -> loudness -> DYN    } -> cables -> MIX, RATE, DEPTH, FEEDBACK
///                                     -> note, brightness -> PITCH }
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace choruz {

/// @brief The values, in the order main.cpp describes them.
enum Value {
    vAlgorithm, vShape, vRate, vSync, vDepth, vFeedback, vWidth, vBlend, vMix, vOutput,
    vCvMode, vExtRate, vToMix, vToRate, vToDepth, vToFeedback, vByMix, vByRate, vByDepth, vByFeedback,
    vThreshold, vSense, vRelease, vDynMode, vSidechain,
    vPitchMode, vAim, vCentre, vRamp, vBright,
    vWander, vRot, vStarve, vHum, vShort, valueCount
};
enum Algorithm { chorus, ensemble, flanger };
enum Shape { saw, sine, ramp };
enum Blend { into, wetOnly, crossfade };
enum CvMode { sum, ext, alt };
enum Cable { unplugged, fromDyn, fromPitch };
enum DynMode { fast, rise, gate };
enum PitchMode { note, tone, voltPerOctave };

/// @brief The transport at a block's first frame.
struct Clock {
    double beat = 0.0;            ///< quarter notes since the start
    double beatsPerFrame = 0.0;   ///< quarter notes a frame
    bool running = false;         ///< it plays
};

inline float unit(float x) { return std::clamp(x, 0.0f, 1.0f); }

/// @brief RATE in hertz: nothing at 0 (the delay stands where DEPTH puts it), to 2 Hz in the middle, to 819 Hz at the end.
inline float rateHz(float x)
{
    if (x < 0.004f) return 0.0f;
    return x < 0.5f ? 0.05f * std::pow(40.0f, x * 2.0f) : 2.0f * std::pow(409.58f, unit(x) * 2.0f - 1.0f);
}
/// @brief A cycle's length with SYNC on, and its name.
struct Length { const char* name; double beats; };
inline constexpr std::array<Length, 9> lengths{{{"8/1", 32}, {"4/1", 16}, {"2/1", 8}, {"1/1", 4}, {"1/2", 2}, {"1/4", 1}, {"1/8", 0.5}, {"1/16", 0.25}, {"1/32", 0.125}}};
inline const Length& lengthOf(float x) { return lengths[static_cast<std::size_t>(std::lround(unit(x) * static_cast<float>(lengths.size() - 1)))]; }
inline float extHz(float x) { return 0.05f * std::pow(160.0f, unit(x)); }   ///< EXT's own LFO, 0.05 to 8 Hz
/// @brief How much of the wet goes round again: a hair more than all at the end; the loop's filters and knee hold it.
inline float feedbackGain(float x) { return x < 0.95f ? std::pow(unit(x), 1.5f) : 0.9259f + (unit(x) - 0.95f) * 2.682f; }
/// @brief How long DYN holds with RELEASE right of the middle; for ever at the end.
inline float holdSeconds(float r) { return r > 0.98f ? 1e9f : 0.05f * std::pow(600.0f, r); }
/// @brief How fast DYN falls, though it is still loud, with RELEASE left of the middle.
inline float fallSeconds(float r) { return 1.5f * std::pow(0.02f, std::sqrt(unit(-r))); }
inline float rampSeconds(float x) { return x < 0.01f ? 0.0f : 1.5f * x * x; }
/// @brief V/OCT's volts an octave, by AIM: 0.2, 1 in the middle, 6.
inline float voltsPerOctave(float aim) { return aim <= 0.0f ? std::pow(5.0f, aim) : std::pow(6.0f, aim); }

/// @brief The note played, by YIN's difference function on an 8 kHz copy; the search is spread over the blocks.
class NoteFinder {
public:
    void prepare(float sampleRate)
    {
        every = std::max(1, static_cast<int>(std::lround(sampleRate / 8000.0f)));
        slowRate = sampleRate / static_cast<float>(every);
        smooth = 1.0f - std::exp(-6.2831853f * 0.38f / static_cast<float>(every));
        hop = std::max(8, static_cast<int>(slowRate * 0.010f));
        lagsPerFrame = static_cast<float>(longest - shortest + 2) / static_cast<float>(hop * every);
        reset();
    }
    void reset()
    {
        ring = {}, at = count = since = lag = hops = 0;
        low1 = low2 = budget = 0.0f, busy = heard = false;
        last = {60.0f, 60.0f, 60.0f}, found = 60.0f;
    }
    void push(float x)
    {
        low1 += smooth * (x - low1), low2 += smooth * (low1 - low2);
        if (++count < every) return;
        count = 0, ++since;
        ring[at] = low2, at = (at + 1) % ring.size();
    }
    /// @brief The search's share of @p frames, once a control block.
    void work(int frames)
    {
        if (!busy && since >= hop) {
            since = 0;
            float loud = 0.0f;
            for (std::size_t i = 0; i < copy.size(); ++i) {
                copy[i] = ring[(at + ring.size() - copy.size() + i) % ring.size()];
                if (i >= longest) loud += copy[i] * copy[i];
            }
            if (std::sqrt(loud / window) < 0.004f) heard = false;
            else busy = true, lag = shortest;
        }
        if (!busy) return;
        budget += lagsPerFrame * static_cast<float>(frames);
        for (; budget >= 1.0f && lag <= longest; budget -= 1.0f, ++lag) {
            float sum = 0.0f;
            const float* const a = copy.data() + longest;
            const float* const b = a - lag;
            for (int i = 0; i < window; ++i) sum += (a[i] - b[i]) * (a[i] - b[i]);
            differs[static_cast<std::size_t>(lag)] = sum;
        }
        if (lag > longest) decide(), busy = false, budget = 0.0f;
    }
    bool playing() const { return heard; }   ///< a note is there
    float midi() const { return found; }     ///< the last one, as a MIDI note with its fraction

private:
    static constexpr int window = 128, shortest = 7, longest = 134;   ///< samples at 8 kHz: 1140 down to 60 Hz

    void decide()
    {
        std::array<float, longest + 2> mean{};
        float sum = 0.0f;
        for (int t = shortest; t <= longest; ++t) {
            sum += differs[idx(t)];
            mean[idx(t)] = sum > 1e-12f ? differs[idx(t)] * static_cast<float>(t - shortest + 1) / sum : 1.0f;
        }
        int best = -1;
        for (int t = shortest + 1; t < longest && best < 0; ++t)
            if (mean[idx(t)] < 0.18f)
                for (best = t; best + 1 < longest && mean[idx(best + 1)] < mean[idx(best)];) ++best;
        if (best < 0) {
            best = static_cast<int>(std::min_element(mean.begin() + shortest + 1, mean.begin() + longest) - mean.begin());
            if (mean[idx(best)] > 0.45f) {
                heard = false;
                return;
            }
        }
        // between the lags: a sine's difference is A (1 - cos wx), solved from three points
        float period = static_cast<float>(best);
        const float w = 6.2831853f / period, before = differs[idx(best - 1)], here = differs[idx(best)], after = differs[idx(best + 1)];
        const float under = (after + before - 2.0f * here) / (1.0f - std::cos(w));
        if (under > 1e-12f)
            if (const float x = std::atan2((after - before) / std::sin(w), under) / w; std::fabs(x) <= 1.0f) period -= x;
        last = {last[1], last[2], 69.0f + 12.0f * std::log2(slowRate / period / 440.0f)};
        // the middle of three: one wild hop moves nothing
        found = ++hops > 2 ? std::max(std::min(last[0], last[1]), std::min(std::max(last[0], last[1]), last[2])) : last[2];
        heard = true;
    }
    static std::size_t idx(int i) { return static_cast<std::size_t>(i); }

    std::array<float, 512> ring{};
    std::array<float, window + longest> copy{};
    std::array<float, longest + 2> differs{};
    std::array<float, 3> last{};
    std::size_t at = 0;
    int every = 6, count = 0, since = 0, hop = 80, lag = 0, hops = 0;
    float slowRate = 8000.0f, smooth = 0.3f, low1 = 0.0f, low2 = 0.0f, budget = 0.0f, lagsPerFrame = 0.27f, found = 60.0f;
    bool busy = false, heard = false;
};

/// @brief The effect. prepare() once, then process(); neither allocates.
class Engine {
public:
    static constexpr int voices = 3;

    void prepare(float sampleRate)
    {
        rate = sampleRate;
        for (std::size_t i = 0; i < sines.size(); ++i) sines[i] = std::sin(6.2831853f * static_cast<float>(i) / 1024.0f);
        finder.prepare(rate);
        const auto low = [&](float hz) { return 1.0f - std::exp(-6.2831853f * hz / rate); };
        const auto within = [&](float seconds) { return 1.0f - std::exp(-1.0f / (seconds * rate)); };
        loopLow = low(6000.0f), loopDc = low(20.0f), waveLow = low(2500.0f), brightLow = low(1800.0f);
        glide = within(0.004f), slowGlide = within(0.020f);
        envUp = within(0.0006f), envDown = within(0.060f), quickBy = within(0.004f), slowBy = within(0.25f), brightBy = within(0.030f);
        reset();
    }
    void reset()
    {
        for (auto& line : lines) line.fill(0.0f);
        write = 0, phase = extPhase = 0.0, step = correct = 0.0;
        back = loopSmooth = loopMean = {};
        waves = {}, fresh = true;
        env = quick = slow = highs = all = body = 0.0f;
        dynCv = pitchCv = climbed = holdLeft = gateLeft = above = before = position = brightness = 0.0f;
        quietFor = 10.0f, heardNote = 60.0f;
        hum = drift = driftTo = driftFor = 0.0f, rotLeft = 0, dice = 0x9E3779B9u;
        finder.reset();
    }

    /// @brief A block. @p key is what the trackers listen to instead of the sound, or null.
    void process(const float* const in[2], const float* const key[2], float* const out[2], unsigned frames, const float* values, const Clock& clock)
    {
        v = values;
        for (unsigned from = 0; from < frames;) {
            const unsigned n = std::min(16u, frames - from);
            control(static_cast<int>(n), clock, from);
            sound(in, key, out, from, n);
            from += n;
        }
    }

    float dyn() const { return dynCv; }          ///< DYN's CV, 0..1
    float pitch() const { return pitchCv; }      ///< PITCH's CV, -1..1
    float loud() const { return position; }      ///< the loudness against SENSE: 0 is 36 dB under it, 1 there
    float peak() const { return env; }           ///< the loudness as an amplitude, for SET LEVEL
    float bright() const { return brightness; }  ///< how much of the sound is highs, 0..1
    float midi() const { return finder.playing() ? finder.midi() : 0.0f; }   ///< the note played, 0 for none
    float hertz() const { return hz; }           ///< the LFO's rate now
    float delayMs(int voice) const { return shown[static_cast<std::size_t>(voice)]; }   ///< a voice's delay, left; below 0: silent

private:
    static constexpr std::size_t size = 4096;
    struct Window { float centre, swing; };   ///< an algorithm's delays: centre, and as far as DEPTH takes them, ms

    float on(int i) const { return v[i]; }
    int pick(int i) const { return static_cast<int>(std::lround(v[i])); }
    static float knee(float x)   // straight to 0.3, then no more than 0.5
    {
        const float a = std::fabs(x);
        if (a <= 0.3f) return x;
        const float t = std::min(3.0f, (a - 0.3f) * 5.0f);
        return std::copysign(0.3f + 0.2f * t * (27.0f + t * t) / (27.0f + 9.0f * t * t), x);
    }
    float random()   // -1..1
    {
        dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
        return static_cast<float>(dice >> 8) / 8388608.0f - 1.0f;
    }
    float sineAt(float turn) const   // turn 0..1
    {
        const float x = turn * 1024.0f;
        const auto i = static_cast<std::size_t>(x);
        return sines[i & 1023] + (sines[(i & 1023) + 1] - sines[i & 1023]) * (x - static_cast<float>(i));
    }
    float waveAt(float turn) const
    {
        turn -= std::floor(turn);
        switch (shape) {
        case saw: return 2.0f * turn - 1.0f;
        case ramp: return 1.0f - 2.0f * turn;
        default: return sineAt(turn);
        }
    }

    // ---- DYN: the loudness over THRESHOLD, shaped
    void followLoudness(float dt)
    {
        position = unit((20.0f * std::log10(std::max(1e-6f, env)) - on(vSense)) / 36.0f + 1.0f);
        const float over = std::max(0.0f, (position - on(vThreshold)) / std::max(0.08f, 1.0f - on(vThreshold)));
        const bool loudEnough = position > on(vThreshold) && position > 0.02f;
        const bool hit = quick > 1.7f * slow + 0.004f;
        const float r = on(vRelease);
        const bool follows = std::fabs(r) < 0.04f;
        const auto fallen = [dt](float seconds) { return std::exp(-dt / seconds); };
        float to = dynCv;
        switch (mode) {
        case fast:
            if (follows) to = over;
            else if (over > before * 1.02f + 0.004f) to = std::max(dynCv, over), holdLeft = r > 0.0f ? holdSeconds(r) : 0.0f;
            else if (r < 0.0f) to = dynCv * fallen(fallSeconds(r));
            else if (hit && r > 0.98f) to = over;   // held for ever: until the next hit
            else if (holdLeft > 0.0f) holdLeft -= dt;
            else to = dynCv * fallen(0.35f);
            break;
        case rise:
            climbed = std::min(1.0f, climbed + over * dt * 1.2f);
            if (!loudEnough) climbed *= fallen(follows ? 0.35f : r < 0.0f ? std::max(0.01f, fallSeconds(r) * 0.5f) : r > 0.98f ? 1e6f : 0.35f * std::pow(40.0f, r));
            to = climbed;
            break;
        default:   // GATE
            if (loudEnough) above += dt, gateLeft = r > 0.04f ? holdSeconds(r) : 0.0f, to = r > -0.04f || above < 0.02f + (1.0f + r) * (1.0f + r) ? 1.0f : 0.0f;
            else above = 0.0f, to = gateLeft > 0.0f ? 1.0f : 0.0f, gateLeft -= dt;
        }
        before += (over - before) * (1.0f - fallen(0.02f));
        dynCv = unit(dynCv + (to - dynCv) * (mode == gate ? 1.0f - fallen(0.002f) : to > dynCv ? 1.0f - fallen(0.001f) : 1.0f));
    }

    // ---- PITCH: where the note stands to CENTRE, or how bright the sound is
    void followPitch(float dt)
    {
        if (finder.playing()) quietFor = 0.0f, heardNote = finder.midi();
        else quietFor += dt;
        const float off = heardNote - on(vCentre), aim = on(vAim), a = std::fabs(aim);
        brightness = unit(highs / std::max(all, 1e-5f));
        float to = 0.0f;
        switch (pick(vPitchMode)) {
        case note: {
            if (!finder.playing() && quietFor >= 0.25f) break;
            const float side = aim >= 0.0f ? off : -off;   // semitones to the side AIM points at
            if (a < 0.15f) to = unit(1.0f - (std::fabs(off) - 0.55f) / 0.4f);                                    // the note alone
            else if (a < 0.5f) to = unit(1.0f - (std::fabs(off) - 1.0f - 5.0f * (a - 0.15f) / 0.35f) / 0.5f);    // up to six semitones round it
            else if (a < 0.85f) to = side < -0.5f ? 0.0f : unit(side / (12.0f - 9.0f * (a - 0.5f) / 0.35f));     // the further, the more
            else to = side >= -0.5f ? 1.0f : 0.0f;                                                               // all of that side
            break;
        }
        case tone:
            if (position > 0.04f) to = unit((brightness - on(vBright)) * std::copysign(3.0f + 10.0f * a, aim));
            break;
        default: to = std::clamp(off / 12.0f * voltsPerOctave(aim) / 5.0f, -1.0f, 1.0f);   // the last note stays
        }
        const float seconds = rampSeconds(on(vRamp));
        pitchCv += (to - pitchCv) * (seconds <= 0.0f ? 1.0f : 1.0f - std::exp(-dt / seconds));
    }

    /// @brief What a knob is once its cable has moved it.
    float moved(float knob, int cable, float by, float lfo) const
    {
        const float cv = cable == fromDyn ? dynCv : cable == fromPitch ? pitchCv : 0.0f;
        float x = knob;
        if (cable != unplugged) switch (pick(vCvMode)) {
        case alt: x = 0.5f + 0.5f * by, x += (knob - x) * cv; break;
        case ext: x += lfo * 0.5f * std::fabs(by) * (by < 0.0f ? 1.0f - std::fabs(cv) : std::fabs(cv)); break;
        default: x += cv * by;
        }
        return unit(x + on(vShort) * (dynCv - 0.35f));   // SHORT: DYN leaks into everything
    }

    void control(int frames, const Clock& clock, unsigned from)
    {
        const float dt = static_cast<float>(frames) / rate;
        mode = pick(vDynMode), shape = pick(vShape), blend = pick(vBlend);
        finder.work(frames);
        followLoudness(dt);
        followPitch(dt);

        extPhase += static_cast<double>(extHz(on(vExtRate)) * dt);
        extPhase -= std::floor(extPhase);
        const float lfo = sineAt(static_cast<float>(extPhase));
        mixTo = moved(on(vMix), pick(vToMix), on(vByMix), lfo);
        depthTo = moved(on(vDepth), pick(vToDepth), on(vByDepth), lfo);
        backTo = feedbackGain(moved(on(vFeedback), pick(vToFeedback), on(vByFeedback), lfo)) * (1.0f - 0.3f * on(vStarve));
        const float speed = moved(on(vRate), pick(vToRate), on(vByRate), lfo);
        correct = 0.0;
        if (on(vSync) >= 0.5f) {   // held to the beat: what it is off by goes within a tenth of a second, not at once
            const double beats = lengthOf(speed).beats;
            step = clock.beatsPerFrame / beats;
            if (clock.running) {
                double off = (clock.beat + clock.beatsPerFrame * from) / beats - phase;
                off -= std::round(off);
                correct = fresh ? off / frames : off * static_cast<double>(1.0f - std::exp(-dt / 0.03f)) / frames;
            }
            hz = static_cast<float>(step) * rate;
            stands = false;
        } else {
            hz = rateHz(speed);
            step = static_cast<double>(hz / rate);
            stands = hz <= 0.0f;
        }

        static constexpr Window windows[] = {{16.0f, 9.0f}, {20.0f, 10.0f}, {3.15f, 2.85f}};
        const int algorithm = std::clamp(pick(vAlgorithm), 0, 2);
        windowTo = windows[algorithm];
        for (std::size_t i = 0; i < voices; ++i) shareTo[i] = algorithm == ensemble ? 1.12f / 3.0f : i == 0 ? 1.0f : 0.0f;
        levelTo = std::pow(10.0f, on(vOutput) / 20.0f);
        if (fresh) mix = mixTo, depth = depthTo, feedback = backTo, window = windowTo, share = shareTo, level = levelTo;

        driftFor += dt;
        if (driftFor > 0.05f) driftFor = 0.0f, driftTo = random();
        drift += (driftTo - drift) * 0.08f;
        starve = std::pow(2.0f, 14.0f - 9.0f * on(vStarve));
    }

    void sound(const float* const in[2], const float* const key[2], float* const out[2], unsigned from, unsigned n)
    {
        const float wander = drift * on(vWander) * 3.0f, right = on(vWidth) * 0.25f, dry = std::cos(mix * 1.5707963f), wet = std::sin(mix * 1.5707963f);
        const float perMs = rate * 0.001f;
        const auto finite = [](float x) { return std::isfinite(x) ? x : 0.0f; };
        for (unsigned i = from; i < from + n; ++i) {
            const std::array<float, 2> x{finite(in[0][i]), finite(in[1][i])};
            // what the trackers hear
            const float k = key ? 0.5f * (finite(key[0][i]) + finite(key[1][i])) : 0.5f * (x[0] + x[1]), a = std::fabs(k);
            env += (a > env ? envUp : envDown) * (a - env);
            quick += quickBy * (a - quick), slow += slowBy * (a - slow);
            body += brightLow * (k - body);
            highs += brightBy * (std::fabs(k - body) - highs), all += brightBy * (a - all);
            finder.push(k);

            mix += glide * (mixTo - mix), depth += glide * (depthTo - depth), feedback += glide * (backTo - feedback), level += glide * (levelTo - level);
            window.centre += slowGlide * (windowTo.centre - window.centre), window.swing += slowGlide * (windowTo.swing - window.swing);
            phase += step + correct;
            phase -= std::floor(phase);

            std::array<float, 2> feed;
            for (std::size_t c = 0; c < 2; ++c) feed[c] = x[c] * (blend == crossfade ? 1.0f : mix) + back[c];
            if (on(vHum) > 0.0f) {
                hum += 50.0f / rate;
                if (hum >= 1.0f) hum -= 1.0f;
                const float buzz = (sineAt(hum) + 0.5f * sineAt(hum < 0.5f ? hum * 2.0f : hum * 2.0f - 1.0f)) * 0.05f * on(vHum);
                feed[0] += buzz, feed[1] += buzz;
            }
            if (on(vStarve) > 0.0f)
                for (float& f : feed) f = std::floor(f * starve + 0.5f) / starve;
            if (rotLeft > 0) --rotLeft, feed[0] = -feed[0], feed[1] = -feed[1];   // a stray bit: a run of samples upside down
            else if (on(vRot) > 0.0f && 0.5f + 0.5f * random() < on(vRot) * 0.0025f) rotLeft = 40 + static_cast<int>((0.5f + 0.5f * random()) * 400.0f);
            lines[0][write] = feed[0], lines[1][write] = feed[1];

            std::array<float, 2> w{};
            for (std::size_t s = 0; s < voices; ++s) {
                share[s] += slowGlide * (shareTo[s] - share[s]);
                for (std::size_t c = 0; c < 2; ++c) {
                    const float to = stands ? (s == 0 ? 1.0f : -0.5f) : waveAt(static_cast<float>(phase) + static_cast<float>(s) / 3.0f + (c == 1 ? right : 0.0f));
                    waves[s][c] = fresh ? to : waves[s][c] + waveLow * (to - waves[s][c]);
                    if (share[s] < 1e-4f) continue;
                    const float ms = window.centre + window.swing * depth * waves[s][c] + wander;
                    if (c == 0) shown[s] = ms;
                    w[c] += share[s] * read(lines[c], std::clamp(ms * perMs, 2.0f, static_cast<float>(size - 4)));
                }
                if (share[s] < 1e-4f) shown[s] = -1.0f;
            }
            fresh = false;
            write = (write + 1) % size;

            for (std::size_t c = 0; c < 2; ++c) {
                loopSmooth[c] += loopLow * (w[c] - loopSmooth[c]);
                const float y = loopSmooth[c] - loopMean[c];
                loopMean[c] += loopDc * y;
                back[c] = knee(y) * feedback;
                if (std::fabs(back[c]) < 1e-15f) back[c] = 0.0f;
                out[c][i] = level * (blend == crossfade ? x[c] * dry + w[c] * wet : blend == into ? x[c] + w[c] : w[c]);
            }
        }
    }
    float read(const std::array<float, size>& line, float samples) const   // cubic, between samples
    {
        const auto whole = static_cast<std::size_t>(samples);
        const float f = 1.0f - (samples - static_cast<float>(whole));   // on from the older of the two
        const std::size_t i = write + size - whole - 1;
        const float a = line[(i - 1) % size], b = line[i % size], c = line[(i + 1) % size], d = line[(i + 2) % size];
        const float slope = 0.5f * (c - a), bend = b - c, w = slope + bend, x = w + bend + 0.5f * (d - b);
        return ((x * f - (w + x)) * f + slope) * f + b;
    }

    const float* v = nullptr;
    float rate = 48000.0f;
    std::array<float, 1025> sines{};
    std::array<std::array<float, size>, 2> lines{};
    std::size_t write = 0;
    double phase = 0.0, extPhase = 0.0, step = 0.0, correct = 0.0;
    std::array<float, 2> back{}, loopSmooth{}, loopMean{};
    std::array<std::array<float, 2>, voices> waves{};
    std::array<float, voices> share{}, shareTo{}, shown{};
    Window window{16.0f, 9.0f}, windowTo{16.0f, 9.0f};
    float loopLow = 0, loopDc = 0, waveLow = 0, brightLow = 0, glide = 0, slowGlide = 0, envUp = 0, envDown = 0, quickBy = 0, slowBy = 0, brightBy = 0;
    float mix = 0, mixTo = 0, depth = 0, depthTo = 0, feedback = 0, backTo = 0, level = 1, levelTo = 1, hz = 0;
    int mode = fast, shape = sine, blend = crossfade;
    bool stands = false, fresh = true;
    float env = 0, quick = 0, slow = 0, highs = 0, all = 0, body = 0;
    float dynCv = 0, pitchCv = 0, climbed = 0, holdLeft = 0, gateLeft = 0, above = 0, before = 0, position = 0, brightness = 0, quietFor = 10, heardNote = 60;
    float hum = 0, drift = 0, driftTo = 0, driftFor = 0, starve = 16384;
    int rotLeft = 0;
    std::uint32_t dice = 0x9E3779B9u;
    NoteFinder finder;
};

}  // namespace choruz
