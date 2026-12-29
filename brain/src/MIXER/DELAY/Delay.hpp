#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

/// @file Delay.hpp
/// @brief The DELAY cell's engine: a line of 40 s read at four places (src/MIXER/DELAY/main.cpp runs it).
///
/// @code
///  in --SEND--> (+) --> [ the line, 40 s ] --+--> tap 1 --filter--+--LEVEL, PAN--> (+) --DUCK--> MIX
///                ^                           +--> tap 2 ...       |
///                |                           +--> tap 4 ...       | FB: how much of each goes round
///                +-- limiter -- DRIVE -- LOW, HIGH -- CROSS -- FEEDBACK
/// @endcode
/// A tap's filter is inside the loop, so what goes round it is filtered again each time. The loop is limited: it can
/// be turned past 100 % and sings instead of running away.
namespace dly {

constexpr int taps = 4;
constexpr double maxSeconds = 40.0;   ///< The longest a tap may be: 8 bars at 48 BPM.

/// @brief What each tap has, @c tapParams of them for tap 1, then for tap 2...; then @c Global.
enum Tap { tOn, tTime, tLevel, tPan, tFeed, tType, tCutoff, tReso, tMod, tapParams };
enum Global {
    gSync = taps * tapParams, gTime, gChange, gGlide,
    gSend, gFeedback, gCross, gLow, gFreeze, gHigh, gDrive,
    gShape, gLfoSync, gRate, gDepth, gReso, gLfoFilter, gPhase, gCutoff,
    gSpread, gDuck, gMix, paramCount
};
enum Type { off, lowpass, bandpass, highpass, notch };
enum Shape { sine, triangle, rampUp, rampDown, square, randomGlide, sampleHold, wow, shapes };

/// @brief The lengths a synced time picks from, in quarter notes.
struct Length { double beats; const char* name; };
constexpr std::array<Length, 31> lengths = {{
    {1.0 / 16, "1/64"}, {1.0 / 12, "1/32T"}, {1.0 / 8, "1/32"}, {1.0 / 6, "1/16T"}, {0.2, "1/16Q"}, {0.25, "1/16"}, {1.0 / 3, "1/8T"},
    {0.375, "1/16D"}, {0.4, "1/8Q"}, {0.5, "1/8"}, {2.0 / 3, "1/4T"}, {0.75, "1/8D"}, {0.8, "1/4Q"}, {1.0, "1/4"}, {1.25, "5/16"},
    {4.0 / 3, "1/2T"}, {1.5, "1/4D"}, {1.75, "7/16"}, {2.0, "1/2"}, {2.25, "9/16"}, {8.0 / 3, "1/1T"}, {3.0, "1/2D"}, {3.5, "7/8"},
    {4.0, "1 BAR"}, {5.0, "5/4"}, {6.0, "1.5 BARS"}, {8.0, "2 BARS"}, {12.0, "3 BARS"}, {16.0, "4 BARS"}, {24.0, "6 BARS"}, {32.0, "8 BARS"},
}};
inline double unit(double v) { return v > 0.0 ? std::min(v, 1.0) : 0.0; }   // a NaN: 0
inline const Length& lengthOf(double value) { return lengths[static_cast<std::size_t>(std::lround(unit(value) * (lengths.size() - 1)))]; }
struct Factor { double by; const char* name; };
constexpr std::array<Factor, 9> factors = {{{0.25, "x 1/4"}, {1.0 / 3, "x 1/3"}, {0.5, "x 1/2"}, {2.0 / 3, "x 2/3"}, {1.0, "x 1"},
                                            {1.5, "x 3/2"}, {2.0, "x 2"}, {3.0, "x 3"}, {4.0, "x 4"}}};
inline const Factor& factorOf(double value) { return factors[static_cast<std::size_t>(std::lround(unit(value) * (factors.size() - 1)))]; }

inline double seconds(double value) { return 0.001 * std::pow(20000.0, unit(value)); }   ///< 1 ms .. 20 s
inline double timeFactor(double value) { return 0.25 * std::pow(16.0, unit(value)); }    ///< 1/4 .. 4
inline double glideSeconds(double value) { return 0.01 * std::pow(500.0, unit(value)); } ///< 10 ms .. 5 s
inline double cutoffHz(double value) { return 20.0 * std::pow(1000.0, unit(value)); }    ///< 20 Hz .. 20 kHz
inline double lowHz(double value) { return 5.0 * std::pow(400.0, unit(value)); }         ///< 5 Hz .. 2 kHz
inline double highHz(double value) { return 200.0 * std::pow(100.0, unit(value)); }      ///< 200 Hz .. 20 kHz
inline double rateHz(double value) { return 0.01 * std::pow(2000.0, unit(value)); }      ///< 0.01 .. 20 Hz
inline double depthSeconds(double value) { return 0.05 * unit(value) * unit(value); }    ///< up to 50 ms either way

/// @brief The core's clock at a block's first frame.
struct Clock { double beat = 0.0, beatsPerFrame = 0.0, tempo = 120.0; bool running = false; };

class Engine {
public:
    void prepare(double sampleRate)   ///< @brief Makes the line: not on the audio thread.
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        std::size_t size = 1;
        while (static_cast<double>(size) < rate * maxSeconds + 64.0) size *= 2;
        line.assign(size * 2, 0.0f);
        mask = static_cast<std::uint32_t>(size - 1);
        reset();
    }
    /// @brief Silence. What the line still holds is not cleared (it is 16 MB) but no longer read.
    void reset()
    {
        written = guard;
        for (std::uint32_t i = 1; i <= guard; ++i) line[2 * ((at - i) & mask)] = line[2 * ((at - i) & mask) + 1] = 0.0f;
        for (Head& h : heads) h = Head{};
        lowState.fill(0.0f), highState.fill(0.0f);
        env = 0.0f;
        frozen = false, freezing = Ramp{};
        history.fill(0.0f), bucket = 0.0f, bucketFill = 0;
        fresh = true;
    }

    void process(const float* const in[2], float* const out[2], unsigned frames, const float* v, const Clock& clock)
    {
        for (unsigned done = 0; done < frames;) {
            const unsigned n = std::min(frames - done, 16u);
            steer(v, clock, done, n);
            const float* const i[2] = {in[0] + done, in[1] + done};
            float* const o[2] = {out[0] + done, out[1] + done};
            run(i, o, n);
            done += n;
        }
        for (Head& h : heads)   // a filter is stable, but not after a NaN
            if (!std::isfinite(h.s1[0] + h.s2[0] + h.s1[1] + h.s2[1])) h.s1.fill(0.0f), h.s2.fill(0.0f);
        if (!std::isfinite(lowState[0] + lowState[1] + highState[0] + highState[1])) lowState.fill(0.0f), highState.fill(0.0f);
        if (!std::isfinite(env)) env = 0.0f;
    }

    /// @brief How far back tap @p t is read now, in seconds; 0 when it is off.
    double tapSeconds(int t) const { const Head& h = heads[static_cast<std::size_t>(t)]; return h.on.target > 0.0f ? h.reading / rate : 0.0; }
    float tapPeak(int t) { float& p = heads[static_cast<std::size_t>(t)].peak; const float was = p; p = 0.0f; return was; }
    double longestSeconds() const { double s = 0.0; for (int t = 0; t < taps; ++t) s = std::max(s, tapSeconds(t)); return s; }
    /// @brief The loudest the line holds in each of @p n equal parts of the last @p span seconds, the latest first.
    void picture(float* to, int n, double span) const
    {
        const double each = span * rate / bucketFrames / n;   // buckets a column
        for (int c = 0; c < n; ++c) {
            const std::size_t from = static_cast<std::size_t>(c * each), upto = std::max(from + 1, static_cast<std::size_t>((c + 1) * each));
            float p = 0.0f;
            for (std::size_t b = from; b < upto && b < history.size(); ++b) p = std::max(p, history[(historyAt - 1 - b) & (history.size() - 1)]);
            to[c] = p;
        }
    }

private:
    static constexpr std::uint32_t guard = 8;          ///< zeroes behind the first sample, for the interpolation
    static constexpr unsigned bucketFrames = 512;
    /// @brief A value that goes to where it is to be over some ms, a straight line for each 16 frames.
    struct Ramp {
        float now = 0.0f, target = 0.0f, step = 0.0f;
        void to(float where, float share, unsigned n, bool atOnce)
        {
            target = where;
            const float next = atOnce || std::fabs(where - now) < 1e-5f ? where : now + (where - now) * share;
            if (atOnce) now = next;
            step = (next - now) / static_cast<float>(n);
            end = next;
        }
        float next() { return now += step; }
        void settle() { now = end; }   // no rounding left behind
        float end = 0.0f;
    };
    struct Head {
        double base = 0.0, going = 0.0, baseStep = 0.0;   ///< samples back; `going`: where it is to be (whole samples)
        double older = 0.0;                               ///< FADE: the place it leaves
        float fade = 1.0f;                                ///< ... and how far it has
        std::array<double, 2> swing{}, swingStep{}, swingEnd{};   ///< the LFO's part, left and right
        std::array<float, 2> lfo{};
        Ramp on, level, left, right, feed;
        std::array<Ramp, 4> mix;                          ///< of the filter: none, low, band, high
        std::array<float, 2> g{}, gStep{}, s1{}, s2{};
        float k = 1.0f;
        double reading = 0.0;
        float peak = 0.0f;
    };

    float shapeAt(int shape, double p) const
    {
        const double whole = std::floor(p), f = p - whole;
        const auto dice = [](double n) {   // -1..1, the same for the same cycle
            std::uint32_t x = static_cast<std::uint32_t>(static_cast<std::int64_t>(n)) * 2654435761u + 0x9E3779B9u;
            x ^= x >> 15, x *= 0x85EBCA6Bu, x ^= x >> 13;
            return static_cast<double>(x >> 8) / 8388608.0 - 1.0;
        };
        constexpr double turn = 6.283185307179586;
        switch (shape) {
        case triangle: return static_cast<float>(f < 0.25 ? 4.0 * f : f < 0.75 ? 2.0 - 4.0 * f : 4.0 * f - 4.0);
        case rampUp: return static_cast<float>(2.0 * f - 1.0);
        case rampDown: return static_cast<float>(1.0 - 2.0 * f);
        case square: return f < 0.5 ? 1.0f : -1.0f;
        case randomGlide: return static_cast<float>(dice(whole) + (dice(whole + 1.0) - dice(whole)) * f * f * (3.0 - 2.0 * f));
        case sampleHold: return static_cast<float>(dice(whole));
        case wow: return static_cast<float>(0.6 * std::sin(turn * f) + 0.28 * std::sin(turn * 2.71 * p) + 0.12 * std::sin(turn * 7.3 * p));
        default: return static_cast<float>(std::sin(turn * f));
        }
    }
    float share(double secs, unsigned n) const { return static_cast<float>(1.0 - std::exp(-static_cast<double>(n) / (secs * rate))); }

    /// @brief Where everything is to be at the end of the next @p n frames.
    void steer(const float* v, const Clock& clock, unsigned done, unsigned n)
    {
        const bool now = fresh;
        const float quick = share(0.008, n);
        const auto val = [v](int i) { return static_cast<float>(unit(v[i])); };
        const auto on = [v](int i) { return v[i] >= 0.5f; };
        const auto both = [v](int i) { return std::isfinite(v[i]) ? std::clamp(v[i], -1.0f, 1.0f) : 0.0f; };
        const double tempo = clock.tempo > 1.0 ? clock.tempo : 120.0, limit = static_cast<double>(mask) - 64.0;

        // the LFO: with the bar while the transport runs, else on its own at the same pace
        const double cycle = on(gLfoSync) ? lengthOf(1.0 - val(gRate)).beats : 0.0;
        if (cycle > 0.0 && clock.running) position = (clock.beat + (done + n) * clock.beatsPerFrame) / cycle;
        else position += n / rate * (cycle > 0.0 ? tempo / 60.0 / cycle : rateHz(val(gRate)));
        const int shape = std::clamp(static_cast<int>(std::lround(v[gShape])), 0, static_cast<int>(shapes) - 1);
        const bool jumps = shape == square || shape == sampleHold || shape == rampUp || shape == rampDown;
        const float follow = now ? 1.0f : share(jumps ? 0.02 : 0.003, n);
        const double deep = depthSeconds(val(gDepth)) * rate;
        const float octaves = both(gLfoFilter) * 4.0f, spin = val(gPhase);

        const bool glides = !on(gChange);
        const float glide = share(glideSeconds(val(gGlide)), n);
        float feeds = 0.0f;
        for (int t = 0; t < taps; ++t)
            if (on(t * tapParams + tOn)) feeds += val(t * tapParams + tFeed);
        const float evened = 1.0f / std::max(1.0f, feeds);   // four taps going round are no more than one

        for (int t = 0; t < taps; ++t) {
            Head& h = heads[static_cast<std::size_t>(t)];
            const float* p = v + t * tapParams;
            // its place, in whole samples: standing still it is read as it was written
            double samples;
            if (on(gSync)) {
                samples = lengthOf(p[tTime]).beats * factorOf(v[gTime]).by * 60.0 / tempo * rate;
                while (samples > limit) samples *= 0.5;   // too long for the line: still in time
            } else samples = std::min(seconds(p[tTime]) * timeFactor(v[gTime]) * rate, limit);
            samples = std::max(std::round(samples), 4.0);
            if (now) h.base = h.going = samples, h.fade = 1.0f;
            const bool moved = std::fabs(samples - h.going) > 1.5 + h.going * 2e-5;   // not for what a clock from outside wavers
            h.baseStep = 0.0;
            if (glides) {
                if (moved) h.going = samples;
                h.fade = 1.0f;
                const double left = h.going - h.base;
                if (std::fabs(left) < 0.02) h.base = h.going;
                else h.baseStep = left * static_cast<double>(glide) / n;
            } else {
                if (h.base != h.going) h.older = h.base, h.base = h.going, h.fade = 0.0f;   // left from a glide
                if (moved && h.fade >= 1.0f) h.older = h.base, h.base = h.going = samples, h.fade = 0.0f;
            }
            const float amount = both(t * tapParams + tMod);
            const double open = unit(p[tCutoff]) + 0.4 * both(gCutoff);
            for (std::size_t c = 0; c < 2; ++c) {
                h.lfo[c] += (shapeAt(shape, position + spin * (0.25 * t + 0.5 * static_cast<double>(c))) - h.lfo[c]) * follow;
                const double to = static_cast<double>(h.lfo[c] * amount) * deep;
                if (now) h.swing[c] = to;
                h.swingEnd[c] = to;
                h.swingStep[c] = (to - h.swing[c]) / n;
                const double hz = std::clamp(cutoffHz(open) * std::exp2(static_cast<double>(h.lfo[c] * octaves)), 20.0, std::min(20000.0, rate * 0.45));
                const float g = static_cast<float>(std::tan(3.14159265358979 * hz / rate));
                const float to2 = now ? g : h.g[c] + (g - h.g[c]) * quick;
                if (now) h.g[c] = g;
                h.gStep[c] = (to2 - h.g[c]) / static_cast<float>(n);
            }
            room[static_cast<std::size_t>(t)] = std::fabs(static_cast<double>(amount)) * deep + 4.0;   // the swing never reaches the line's start
            const float reso = std::clamp(val(t * tapParams + tReso) + both(gReso), 0.0f, 1.0f), k = 2.0f - 1.9f * reso;
            h.k = now ? k : h.k + (k - h.k) * quick;
            const float held = 1.0f / (1.0f + 2.0f * reso * reso);   // a peak goes round too
            const int type = std::clamp(static_cast<int>(std::lround(p[tType])), 0, static_cast<int>(notch));
            h.mix[0].to(type == off ? 1.0f : 0.0f, quick, n, now);
            h.mix[1].to(type == lowpass || type == notch ? held : 0.0f, quick, n, now);
            h.mix[2].to(type == bandpass ? 1.0f : 0.0f, quick, n, now);
            h.mix[3].to(type == highpass || type == notch ? held : 0.0f, quick, n, now);
            const float pan = both(t * tapParams + tPan), level = val(t * tapParams + tLevel), here = on(t * tapParams + tOn) ? 1.0f : 0.0f;
            h.on.to(here, quick, n, now);
            h.level.to(level * level * 1.5625f, quick, n, now);   // 0.8: as it went in
            h.left.to(std::min(1.0f, 1.0f - pan), quick, n, now);
            h.right.to(std::min(1.0f, 1.0f + pan), quick, n, now);
            h.feed.to(val(t * tapParams + tFeed) * evened, quick, n, now);
        }
        spread.to(static_cast<float>(0.03 * unit(v[gSpread]) * unit(v[gSpread]) * rate), share(0.05, n), n, now);
        send.to(val(gSend), quick, n, now);
        feedback.to(std::isfinite(v[gFeedback]) ? std::clamp(v[gFeedback], 0.0f, 1.2f) : 0.0f, quick, n, now);
        cross.to(val(gCross), quick, n, now);
        drive.to(val(gDrive), quick, n, now);
        duck.to(val(gDuck), quick, n, now);
        dry.to(std::min(1.0f, 2.0f - 2.0f * val(gMix)), quick, n, now);
        wet.to(std::min(1.0f, 2.0f * val(gMix)), quick, n, now);
        const auto pole = [this](double hz) { return static_cast<float>(1.0 - std::exp(-6.283185307179586 * hz / rate)); };
        lowPole.to(pole(lowHz(val(gLow))), quick, n, now);
        highPole.to(val(gHigh) >= 0.999f ? 1.0f : pole(std::min(highHz(val(gHigh)), rate * 0.45)), quick, n, now);

        // FREEZE: the line writes itself again, as far back as the longest tap
        if (on(gFreeze) && !frozen) {
            double longest = 0.0;
            for (int t = 0; t < taps; ++t)
                if (on(t * tapParams + tOn)) longest = std::max(longest, heads[static_cast<std::size_t>(t)].going);
            loop = static_cast<std::uint32_t>(std::clamp(longest, 4.0, limit));
        }
        frozen = on(gFreeze);
        freezing.to(frozen ? 1.0f : 0.0f, quick, n, now);
        fresh = false;
    }

    float held(std::uint32_t back, std::size_t channel) const { return back > written ? 0.0f : line[2 * ((at - back) & mask) + channel]; }
    /// @brief The line @p back samples ago, between samples by a cubic (Hermite).
    float read(double back, std::size_t channel) const
    {
        const std::uint32_t i = static_cast<std::uint32_t>(back);
        const float f = static_cast<float>(back - i);
        const float b = held(i, channel);
        if (f == 0.0f) return b;
        const float a = held(i - 1, channel), c = held(i + 1, channel), d = held(i + 2, channel);
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    /// @brief As it is up to 0.8, bent from there, never past 1.5.
    static float limited(float x)
    {
        const float a = std::fabs(x);
        if (!(a > 0.8f)) return x;
        if (!std::isfinite(a)) return 0.0f;
        return std::copysign(0.8f + 0.7f * std::tanh((a - 0.8f) / 0.7f), x);
    }

    void run(const float* const in[2], float* const out[2], unsigned n)
    {
        const double limit = static_cast<double>(mask) - 8.0;
        const float fadeStep = static_cast<float>(1.0 / (0.03 * rate));
        const float rise = static_cast<float>(1.0 - std::exp(-1.0 / (0.004 * rate))), fall = static_cast<float>(1.0 - std::exp(-1.0 / (0.25 * rate)));
        for (unsigned i = 0; i < n; ++i) {
            const float x[2] = {std::isfinite(in[0][i]) ? in[0][i] : 0.0f, std::isfinite(in[1][i]) ? in[1][i] : 0.0f};
            float sum[2] = {}, round[2] = {};
            const double apart = static_cast<double>(spread.next());
            for (std::size_t t = 0; t < taps; ++t) {
                Head& h = heads[t];
                const float here = h.on.next(), level = h.level.next() * here, feed = h.feed.next() * here;
                const float side[2] = {h.left.next(), h.right.next()};
                const float mix[4] = {h.mix[0].next(), h.mix[1].next(), h.mix[2].next(), h.mix[3].next()};
                h.base += h.baseStep;
                h.swing[0] += h.swingStep[0], h.swing[1] += h.swingStep[1];
                h.g[0] += h.gStep[0], h.g[1] += h.gStep[1];
                if (h.fade < 1.0f) h.fade = std::min(1.0f, h.fade + fadeStep);
                if (here <= 0.0f) continue;
                for (std::size_t c = 0; c < 2; ++c) {
                    const double more = h.swing[c] + (c ? apart : 0.0);
                    float y = read(std::min(std::max(h.base, room[t]) + more, limit), c);
                    if (h.fade < 1.0f) y = y * h.fade + (1.0f - h.fade) * read(std::min(std::max(h.older, room[t]) + more, limit), c);
                    if (mix[0] != 1.0f) {
                        const float a1 = 1.0f / (1.0f + h.g[c] * (h.g[c] + h.k)), a2 = h.g[c] * a1, a3 = h.g[c] * a2;
                        const float v3 = y - h.s2[c], v1 = a1 * h.s1[c] + a2 * v3, v2 = h.s2[c] + a2 * h.s1[c] + a3 * v3;
                        h.s1[c] = 2.0f * v1 - h.s1[c], h.s2[c] = 2.0f * v2 - h.s2[c];
                        y = mix[0] * y + mix[1] * v2 + mix[2] * h.k * v1 + mix[3] * (y - h.k * v1 - v2);
                    }
                    round[c] += y * feed;
                    y *= level * side[c];
                    sum[c] += y;
                    h.peak = std::max(h.peak, std::fabs(y));
                }
            }
            // round again: from side to side, thinner, bent, held
            const float over = cross.next(), again = feedback.next(), lp = lowPole.next(), hp = highPole.next(), hot = drive.next(), into = send.next();
            const float ice = freezing.next();
            const float back[2] = {(round[0] + (round[1] - round[0]) * over) * again, (round[1] + (round[0] - round[1]) * over) * again};
            const float fed[2] = {(x[0] + (x[1] - x[0]) * 0.5f * over) * into, x[1] * (1.0f - over) * into};   // CROSS at full: in at the left, then side to side
            float loudest = 0.0f;
            for (std::size_t c = 0; c < 2; ++c) {
                float y = back[c];
                lowState[c] += (y - lowState[c]) * lp;
                y -= lowState[c];
                highState[c] += (y - highState[c]) * hp;
                y = highState[c];
                if (hot > 0.0f) {
                    const float gain = 1.0f + 5.0f * hot * hot;   // what is soft goes round as it would without
                    y += (std::tanh(y * gain) / gain - y) * std::min(1.0f, hot * 4.0f);
                }
                y = limited(y) + fed[c];
                if (ice > 0.0f) y += (held(loop, c) - y) * ice;
                if (!(std::fabs(y) < 64.0f)) y = 0.0f;
                if (std::fabs(y) < 1e-15f) y = 0.0f;
                line[2 * at + c] = y;
                loudest = std::max(loudest, std::fabs(y));
            }
            at = (at + 1) & mask;
            if (written < mask) ++written;
            bucket = std::max(bucket, loudest);
            if (++bucketFill == bucketFrames) history[historyAt] = bucket, historyAt = (historyAt + 1) & (history.size() - 1), bucket = 0.0f, bucketFill = 0;

            const float loud = std::max(std::fabs(x[0]), std::fabs(x[1]));
            env += (loud - env) * (loud > env ? rise : fall);
            const float under = 1.0f - duck.next() * std::min(1.0f, 1.2f * env / (env + 0.08f));
            const float d = dry.next(), w = wet.next() * under;
            out[0][i] = x[0] * d + sum[0] * w;
            out[1][i] = x[1] * d + sum[1] * w;
        }
        for (std::size_t t = 0; t < taps; ++t) {
            Head& h = heads[t];
            h.swing = h.swingEnd;
            h.reading = std::max(h.base, room[t]) + h.swing[0];
            for (Ramp* r : {&h.on, &h.level, &h.left, &h.right, &h.feed, &h.mix[0], &h.mix[1], &h.mix[2], &h.mix[3]}) r->settle();
        }
        for (Ramp* r : {&spread, &send, &feedback, &cross, &drive, &duck, &dry, &wet, &lowPole, &highPole, &freezing}) r->settle();
    }

    double rate = 48000.0;
    std::vector<float> line = std::vector<float>(32, 0.0f);   ///< left and right by turns
    std::uint32_t mask = 15, at = 0, written = guard, loop = 4;
    std::array<Head, taps> heads{};
    std::array<double, taps> room{};
    Ramp spread, send, feedback, cross, drive, duck, dry, wet, lowPole, highPole, freezing;
    std::array<float, 2> lowState{}, highState{};
    float env = 0.0f;
    double position = 0.0;   ///< the LFO's, in cycles
    bool fresh = true, frozen = false;
    std::array<float, 8192> history{};   ///< the loudest of each 512 frames
    std::size_t historyAt = 0;
    float bucket = 0.0f;
    unsigned bucketFill = 0;
};

}  // namespace dly
