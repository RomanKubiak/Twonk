#pragma once

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file Wiard.hpp
/// @brief Four modules after the Wiard 300 series (Grant Richter, 1999): ENVELATOR (GR-331), BORG FILTERS (GR-352),
///        MIXOLATOR (GR-361) and WOGGLE BUG (GR-371). Their controls, jacks, normals and voltages are those of the
///        manuals; how the circuits do it is not published, so what is inside is ours: see modular.md.
namespace rack {

/// @brief A band-limited step's and corner's rest at @p t of a wave that moves by @p dt a sample.
inline double stepRest(double t, double dt)
{
    if (t < dt) { const double x = t / dt; return x + x - x * x - 1.0; }
    if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return x * x + x + x + 1.0; }
    return 0.0;
}
inline double cornerRest(double t, double dt)
{
    if (t < dt) { const double x = t / dt - 1.0; return -x * x * x / 3.0; }
    if (t > 1.0 - dt) { const double x = (t - 1.0) / dt + 1.0; return x * x * x / 3.0; }
    return 0.0;
}
/// @brief The text of a knob that is an amount.
inline bool percent(float v, char* to, std::size_t size) { return std::snprintf(to, size, "%.0f%%", 100.0 * static_cast<double>(v)) > 0; }
/// @brief A knob without its steps: 3 ms behind.
struct Eased {
    double now = 0.0, want = 0.0;
    double next(double by) { return now += (want - now) * by; }
};

/// @brief ENVELATOR: two generators of a rising and a falling line, which can start themselves again, and a crossfader
///        that makes an ADSR of the two.
class Envelator final : public Module {
public:
    enum Knob { a1, d1, am1, dm1, a2, d2, am2, dm2, mixmod, mix };
    enum Setting { mode1, mode2 };
    enum In { iAmod, iDmod, iGate, iSecond, iMix1 = 6, iMix2, iMixmod };
    enum Out { oPos, oNeg, oSqr, oEnd, oSecond, oMix = 8 };
    enum Mode { attackRelease, attackDecay, cycle };
    static double seconds(double k) { return 0.0007 * std::pow(2.0, 14.8 * k); }   ///< 0.7 ms to 20 s for the 10 V.

    void prepare(double r) override { rate = r, clear(); }
    void clear() override { out = {}, unit = {}; }
    void set(const float* k, const float* s) override
    {
        for (std::size_t u = 0; u < 2; ++u) {
            Unit& x = unit[u];
            const float* mine = k + 4 * u;
            x.up = 10.0 / (seconds(static_cast<double>(mine[a1])) * rate), x.down = 10.0 / (seconds(static_cast<double>(mine[d1])) * rate);
            x.byA = static_cast<double>(mine[am1]), x.byD = static_cast<double>(mine[dm1]);
            x.mode = static_cast<int>(std::lround(s[mode1 + static_cast<int>(u)]));
        }
        cross.want = static_cast<double>(k[mix]), by = static_cast<double>(k[mixmod]);
    }
    void sample(int) override
    {
        for (std::size_t u = 0; u < 2; ++u) {
            const std::size_t i = u * iSecond, o = u * oSecond;
            unit[u].run(in[i + iGate] > 1.0, in[i + iAmod], in[i + iDmod], rate);
            out[o + oPos] = unit[u].v, out[o + oNeg] = -unit[u].v, out[o + oSqr] = unit[u].high, out[o + oEnd] = unit[u].left > 0 ? 10.0 : 0.0;
        }
        const double x = std::clamp(cross.next(ease / rate) + by * in[iMixmod] * 0.1, 0.0, 1.0);
        const double a = has(iMix1) ? in[iMix1] : unit[0].v, b = has(iMix2) ? in[iMix2] : unit[1].v;
        out[oMix] = std::clamp(a + (b - a) * x, -rail, rail);
    }
    bool text(bool knob, int index, float v, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        if (index >= mixmod || index % 4 >= 2) return percent(v, to, size);
        const double t = seconds(static_cast<double>(v));
        std::snprintf(to, size, t < 0.01 ? "%.1f ms" : t < 1.0 ? "%.0f ms" : "%.1f s", t < 1.0 ? 1000.0 * t : t);
        return true;
    }
    static constexpr double ease = 300.0;

private:
    struct Unit {
        double up = 0.1, down = 0.1, byA = 0.0, byD = 0.0, v = 0.0, high = 0.0;
        int mode = 0, left = 0, since = 0;
        bool rising = false, gate = false;
        /// @brief A sample. The corners fall between samples: what is left of one goes on in the other direction, so
        ///        that a cycle keeps its pitch up into the audio range.
        void run(bool g, double cvA, double cvD, double rate)
        {
            const double u = std::min(5.0, up * (cvA != 0.0 && byA > 0.0 ? exp2(byA * cvA) : 1.0));     // a volt more: twice as fast
            const double d = std::min(5.0, down * (cvD != 0.0 && byD > 0.0 ? exp2(byD * cvD) : 1.0));
            if (g && !gate && mode != cycle) rising = true;
            gate = g;
            if (mode == attackRelease && rising && !g) rising = false;
            if (left > 0) --left;
            ++since;
            double t = 1.0, on = 0.0;
            for (int turns = 0; turns < 6 && t > 0.0; ++turns) {
                if (rising) {
                    const double need = (10.0 - v) / u;
                    if (need > t) { v += u * t, on += t; break; }
                    v = 10.0, on += need, t -= need;
                    if (mode == attackRelease) { on += t; break; }   // it stays up while the gate does
                    rising = false;
                } else {
                    const double need = v / d;
                    if (need > t) { v -= d * t; break; }
                    if (v > 0.0) left = std::clamp(since / 4, 1, static_cast<int>(0.001 * rate)), since = 0;
                    v = 0.0, t -= need;
                    if (mode != cycle) break;
                    rising = true;
                }
            }
            high = 10.0 * on;
        }
    };
    double rate = 48000.0, by = 0.0;
    std::array<Unit, 2> unit{};
    Eased cross;
};

/// @brief BORG FILTERS: two filters of two poles, each with a vactrol where the cutoff's resistors would be, and two LFOs.
///
/// Two equal resistors (the vactrol's cells) and two capacitors, the second one's voltage fed back into the first
/// (Sallen and Key's, as in the MS-20 and in the Buchla 292). Where the input goes in is what comes out: at the first
/// resistor a low-pass, under the first capacitor a band-pass, under the second a high-pass; TYPE pans between them.
/// PEAK feeds back, and from its middle down loads the cells with a resistor and takes the capacitors away, as the 292's
/// switch does: the cutoff then stays up and the cells going dark make it quieter (VCA); in between quieter and duller at once.
class Borg final : public Module {
public:
    enum Knob { freq, peak, type, mod, lfo, second };
    enum Setting { range1, range2 };
    enum In { iFc, iKey, iMod, iIn, iSecond, iMult = 8 };
    enum Out { oTri, oSaw, oSqr, oOut, oSecond, oMult = 8 };
    static constexpr double top = 10000.0;     ///< FREQ all the way up, Hz; with a CV an octave more.
    static double cutoff(double k) { return top * std::pow(2.0, 12.0 * (k - 1.0)); }
    static double lfoHertz(double k, bool high) { return high ? 5.0 * std::pow(2.0, 11.0 * k) : 0.01 * std::pow(2.0, 19.0 * k); }

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        out = {}, lamp = {};
        for (Unit& u : unit) u.s1 = u.s2 = u.y = 0.0, u.dark = -12.0, u.phase = 0.0, u.doubler = {}, u.halver = {};
    }
    void set(const float* k, const float* s) override
    {
        for (std::size_t i = 0; i < 2; ++i) {
            Unit& u = unit[i];
            const float* mine = k + second * i;
            const double p = static_cast<double>(mine[peak]), t = static_cast<double>(mine[type]);
            u.at = 12.0 * (static_cast<double>(mine[freq]) - 1.0), u.by = 1.2 * static_cast<double>(mine[mod]);
            u.back.want = p > 0.4 ? 2.4 * std::pow((p - 0.4) / 0.6, 0.6) : 0.0;
            const double open = std::max(0.0, 1.0 - 2.0 * p);
            u.load.want = tangent(pi * 12000.0 * open * open * open * open / (2.0 * rate));
            u.low.want = std::max(0.0, 1.0 - 2.0 * t), u.high.want = std::max(0.0, 2.0 * t - 1.0), u.band.want = 1.0 - std::fabs(2.0 * t - 1.0);
            u.hertz = lfoHertz(static_cast<double>(mine[lfo]), s[i] > 0.5f);
            // a vactrol is lit at once and takes its time to go dark; no two are the same
            const double odd = i == 0 ? 1.0 : 1.12;
            u.lit = 1.0 - std::exp(-1.0 / (0.004 * odd * rate)), u.fades = 1.0 - std::exp(-1.0 / (0.07 * odd * rate));
        }
    }
    void sample(int) override
    {
        const double e = Envelator::ease / rate;
        for (std::size_t i = 0; i < 2; ++i) {
            Unit& u = unit[i];
            const std::size_t j = i * iSecond, o = i * oSecond;
            // --- the LFO ---
            const double dt = std::min(0.35, u.hertz * (in[j + iFc] != 0.0 ? exp2(in[j + iFc]) : 1.0) / rate);
            u.phase += dt;
            u.phase -= std::floor(u.phase);
            const double half = u.phase < 0.5 ? u.phase + 0.5 : u.phase - 0.5;
            const double edge = stepRest(u.phase, dt), other = stepRest(half, dt);
            out[o + oSaw] = 4.0 * (1.0 - 2.0 * u.phase + edge);
            out[o + oSqr] = 4.0 * ((u.phase < 0.5 ? 1.0 : -1.0) + edge - other);
            out[o + oTri] = 4.0 * (2.0 * std::fabs(2.0 * u.phase - 1.0) - 1.0 - 4.0 * dt * (cornerRest(u.phase, dt) - cornerRest(half, dt)));
            // --- the vactrol: how many octaves under the top its cells stand ---
            const double want = std::clamp(u.at + in[j + iKey] + u.by * in[j + iMod], -14.0, 1.0);
            u.dark += (want - u.dark) * (want > u.dark ? u.lit : u.fades);
            const double g = tangent(pi * top * exp2(u.dark) / (2.0 * rate));
            lamp[i] = exp2(0.35 * std::min(0.0, want));
            // --- the filter, at twice the rate ---
            const double k = u.back.next(e), l = u.load.next(e), bright = tangent(pi * top / (2.0 * rate)), w = g + l, gain = g / w * (bright + l) / bright, low = u.low.next(e), band = u.band.next(e), high = u.high.next(e);
            double a, b;
            u.doubler.run(gain * std::clamp(in[j + iIn], -15.0, 15.0), a, b);
            a = u.run(a, w, k, low, band, high), b = u.run(b, w, k, low, band, high);
            out[o + oOut] = u.halver.run(a, b);
        }
        for (std::size_t m = 0; m < 3; ++m) out[oMult + m] = in[iMult];
    }
    bool text(bool knob, int index, float v, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        const double x = static_cast<double>(v);
        switch (index % second) {
        case freq: {
            const double f = cutoff(x);
            std::snprintf(to, size, f < 100.0 ? "%.1f Hz" : f < 1000.0 ? "%.0f Hz" : "%.2f kHz", f < 1000.0 ? f : f / 1000.0);
            return true;
        }
        case peak: std::snprintf(to, size, x < 0.03 ? "VCA" : x < 0.47 ? "GATE %.0f%%" : "%.0f%%", x * 100.0); return true;
        case type:
            if (x < 0.02 || x > 0.98 || std::fabs(x - 0.5) < 0.02) std::snprintf(to, size, "%s", x < 0.02 ? "LP" : x > 0.98 ? "HP" : "BP");
            else std::snprintf(to, size, x < 0.5 ? "LP-BP %.0f%%" : "BP-HP %.0f%%", 200.0 * (x < 0.5 ? x : x - 0.5));
            return true;
        case lfo: {
            const double f = unit[static_cast<std::size_t>(index / second)].hertz;
            std::snprintf(to, size, f < 1.0 ? "%.3f Hz" : f < 1000.0 ? "%.1f Hz" : "%.2f kHz", f < 1000.0 ? f : f / 1000.0);
            return true;
        }
        default: return percent(v, to, size);
        }
    }

private:
    struct Unit {
        double at = 0.0, by = 0.0, hertz = 1.0, lit = 0.01, fades = 0.001;
        Eased back, load, low, band, high;
        double s1 = 0.0, s2 = 0.0, y = 0.0, dark = -12.0, phase = 0.0;
        Doubler doubler;
        Halver halver;
        double run(double x, double g, double k, double low, double band, double high)
        {
            const double a = 1.0 + 2.0 * g + g * g, b = high * x + s1 + g * (band * x + s2 + g * low * x);
            constexpr double soft = 7.0;   // what goes back is held by diodes, V
            for (int i = 0; i < 3; ++i) {
                const double u = y / soft, r = 1.0 / std::sqrt(1.0 + u * u);
                y -= (a * y - g * k * y * r - b) / (a - g * k * r * r * r);   // never 0: a is at least 4 g, k at most 2.4
            }
            const double second = s2 + g * low * x - g * y;
            s2 = 2.0 * second - s2, s1 = 2.0 * (y - high * x) - s1;
            if (!(std::fabs(s1) < 1e4 && std::fabs(s2) < 1e4)) s1 = s2 = y = 0.0;
            return std::clamp(y, -12.5, 12.5);
        }
    };
    double rate = 48000.0;
    std::array<Unit, 2> unit{};
};

/// @brief MIXOLATOR: two times a mixer of two (X), a second signal (Y), and Z, which hands them from one output to the
///        other: VCA, panner, crossfader. Set to RING each output has the signal less its opposite: a four-quadrant multiplier.
class Mixolator final : public Module {
public:
    enum Knob { x1, x2, y, z, zmod, second };
    enum Setting { ring1, ring2 };
    enum In { iX1, iX2, iY, iZmod, iSecond, iMult = 8 };
    enum Out { oXp, oXn, oYp, oYn, oSecond, oMult = 8 };

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        out = {}, lamp = {};
        for (Unit& u : unit) u.clipX = u.clipY = {}, u.level = 0.0;
    }
    void set(const float* k, const float* s) override
    {
        for (std::size_t i = 0; i < 2; ++i) {
            Unit& u = unit[i];
            const float* mine = k + second * i;
            for (std::size_t n = 0; n < second; ++n) u.knob[n].want = static_cast<double>(mine[n]);
            u.ring = s[i] > 0.5f;
        }
    }
    void sample(int) override
    {
        const double e = Envelator::ease / rate;
        for (std::size_t i = 0; i < 2; ++i) {
            Unit& u = unit[i];
            const std::size_t j = i * iSecond, o = i * oSecond;
            const double x = in[j + iX1] * u.knob[x1].next(e) + in[j + iX2] * u.knob[x2].next(e), w = in[j + iY] * u.knob[y].next(e);
            const double to = std::clamp(u.knob[z].next(e) + 0.1 * in[j + iZmod], 0.0, 1.0), bend = u.knob[zmod].next(e);
            double a, b;
            constexpr double leak = 0.001;   // a VCA made of two opposite currents never quite closes
            if (u.ring) {
                const double g = 2.0 * to - 1.0, h = g < 0.0 ? -curve(-g, bend) : curve(g, bend);
                a = x * h + leak * x, b = w * h + leak * w;
            } else {
                const double g = curve(to, bend), h = curve(1.0 - to, bend);
                a = x * (g + leak) + w * h, b = w * (g + leak) + x * h;
            }
            a = u.clipX(a), b = u.clipY(b);
            out[o + oXp] = a, out[o + oXn] = -a, out[o + oYp] = b, out[o + oYn] = -b;
            const double most = std::max(std::fabs(a), std::fabs(b));
            u.level = most > u.level ? most : u.level * (1.0 - 8.0 / rate);
            lamp[i] = u.level;
        }
        for (std::size_t m = 0; m < 3; ++m) out[oMult + m] = in[iMult];
    }
    bool text(bool knob, int, float v, char* to, std::size_t size) const override { return knob && percent(v, to, size); }
    /// @brief 0 to 1, straight, or bent into 60 dB, or as far between them as @p bend says.
    static double curve(double g, double bend)
    {
        if (bend <= 0.0) return g;
        return g + bend * ((exp2(9.965784 * (g - 1.0)) - 0.001) / 0.999 - g);
    }

private:
    struct Unit {
        std::array<Eased, second> knob{};
        Clip clipX, clipY;
        double level = 0.0;
        bool ring = false;
    };
    double rate = 48000.0;
    std::array<Unit, 2> unit{};
};

/// @brief WOGGLE BUG: two sources of uncertainty, after Buchla's 265: random voltages in steps, smooth ones, and "woggled"
///        ones, which are a phase-locked loop's as it runs after the smooth tone and is thrown off by each step.
///
/// The steps are samples of the loop's own oscillator, so its three oscillators and its loop are all of the chance there is
/// (and the oscillators' drift, without which figures could repeat).
class Woggle final : public Module {
public:
    enum Knob { rateK, smooth, range, time, cluster, second };
    enum In { iRate, iClock, iSecond, iDisturb = 4 };
    enum Out { oOut, oLfo, oStep, oSmooth, oSmoothTone, oWoggled, oWoggledTone, oSecond, oChild3 = 14, oChild4 };
    static double hertz(double k) { return 0.05 + 49.95 * k * k * k; }
    static double octaves(double k) { return 1.0 + 5.0 * k; }
    static double settling(double k) { return 25.0 * std::pow(2.0, -5.0 * k); }   ///< How fast the loop swings, Hz.
    static constexpr double lowest = 55.0;                                         ///< The two oscillators' lowest, Hz.

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        out = {}, lamp = {};
        for (std::size_t i = 0; i < 2; ++i) {
            Bug fresh;
            static_cast<Set&>(fresh) = bug[i];
            fresh.seed = i == 0 ? 0x2545F491u : 0x9E3779B9u, fresh.phase2 = i == 0 ? 0.3 : 0.7;
            fresh.error = -fresh.phase2;
            bug[i] = fresh;
        }
    }
    void set(const float* k, const float*) override
    {
        for (std::size_t i = 0; i < 2; ++i) {
            Bug& b = bug[i];
            const float* mine = k + second * i;
            b.speed = hertz(static_cast<double>(mine[rateK])), b.oct1 = octaves(static_cast<double>(mine[smooth])), b.oct2 = octaves(static_cast<double>(mine[range]));
            b.swing = 2.0 * pi * settling(static_cast<double>(mine[time])), b.near = 1.0 - 0.92 * static_cast<double>(mine[cluster]);
        }
    }
    void sample(int) override
    {
        for (std::size_t i = 0; i < 2; ++i) {
            const std::size_t j = i * iSecond, o = i * oSecond;
            bug[i].run(in[j + iRate], has(static_cast<int>(j) + iClock), in[j + iClock], in[iDisturb + i], rate);
            const Bug& b = bug[i];
            out[o + oLfo] = b.square, out[o + oStep] = b.step, out[o + oSmooth] = b.lag2, out[o + oWoggled] = 0.8 * b.volts;
        }
        // the four square tones and what XOR makes of them, a quarter of a sample at a time
        std::array<int, 8> sum{};
        for (int q = 0; q < 4; ++q) {
            std::array<bool, 4> on{};
            for (std::size_t i = 0; i < 2; ++i) {
                Bug& b = bug[i];
                b.phase1 += b.step1, b.phase2 += b.step2;
                if (b.phase1 >= 1.0) b.phase1 -= 1.0;
                if (b.phase2 >= 1.0) b.phase2 -= 1.0;
                on[2 * i] = b.phase1 < 0.5, on[2 * i + 1] = b.phase2 < 0.5;
                sum[4 * i] += on[2 * i], sum[4 * i + 1] += on[2 * i + 1], sum[4 * i + 2] += on[2 * i] != on[2 * i + 1];
            }
            sum[3] += on[0] != on[2], sum[7] += on[1] != on[3];
        }
        for (std::size_t i = 0; i < 2; ++i) {
            const std::size_t o = i * oSecond;
            out[o + oSmoothTone] = 2.5 * sum[4 * i], out[o + oWoggledTone] = 2.5 * sum[4 * i + 1], out[o + oOut] = 2.5 * sum[4 * i + 2];
            lamp[i] += (0.25 * sum[4 * i + 2] - lamp[i]) * 20.0 / rate;   // the bug light: dark while the loop is locked
        }
        out[oChild3] = 2.5 * sum[3], out[oChild4] = 2.5 * sum[7];
    }
    bool text(bool knob, int index, float v, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        const double x = static_cast<double>(v);
        switch (index % second) {
        case rateK: std::snprintf(to, size, hertz(x) < 10.0 ? "%.2f Hz" : "%.1f Hz", hertz(x)); return true;
        case smooth: case range: std::snprintf(to, size, "%.1f OCT", octaves(x)); return true;
        case time: std::snprintf(to, size, "%.0f ms", 1000.0 / settling(x)); return true;
        default: return percent(v, to, size);
        }
    }

private:
    struct Set {
        double speed = 1.0, oct1 = 3.0, oct2 = 3.0, swing = 30.0, near = 1.0;
    };
    struct Bug : Set {
        double lfo = 0.0, square = 0.0, step = 5.0, target = 4.0, lag1 = 4.0, lag2 = 4.0;
        double phase1 = 0.0, phase2 = 0.0, step1 = 0.0, step2 = 0.0;
        double error = 0.0, held = 5.0, volts = 5.0, drift1 = 0.0, drift2 = 0.0;
        std::uint32_t seed = 1;
        int until = 0;
        bool high = false;
        double noise() { return static_cast<double>(static_cast<std::int32_t>(seed = seed * 1664525u + 1013904223u)) / 2147483648.0; }
        void run(double rateCv, bool plugged, double clock, double disturb, double rate)
        {
            if (--until < 0) {   // each oscillator wanders by a few cents
                until = 63;
                drift1 = 0.995 * drift1 + 0.0004 * noise(), drift2 = 0.995 * drift2 + 0.0004 * noise();
            }
            // --- the clock, and the smooth voltage: a sample of the smooth oscillator each cycle, twice lagged ---
            const double f = std::clamp(speed + 5.0 * rateCv, 0.05, 60.0);
            lfo += f / rate;
            if (lfo >= 1.0) lfo -= 1.0, target = 8.0 * phase1;
            square = lfo < 0.5 ? 10.0 : 0.0;
            const double slow = std::min(1.0, 7.0 * f / rate);
            lag1 += (target - lag1) * slow, lag2 += (lag1 - lag2) * slow;
            // --- the steps: samples of the woggle oscillator's saw ---
            const double c = plugged ? clock : square;
            if (c > 1.5 && !high) step += (10.0 * phase2 - step) * near;
            high = c > 1.5;
            // --- the loop: it brings the woggle oscillator to the smooth one, and swings doing it ---
            const double f1 = lowest * exp2(oct1 * lag2 * 0.125 + drift1);
            const double gain = std::max(4.0, f2 * 0.0693147 * oct2);   // cycles a second for a volt, here
            const double pull = swing * swing / gain;
            held = std::clamp(held + pull * error / rate, -8.0, 18.0);
            volts = std::clamp(held + 0.24 * swing / gain * error + 0.5 * (step - 5.0) + 0.5 * disturb, 0.0, 10.0);
            f2 = lowest * exp2(oct2 * volts * 0.1 + drift2);
            error += (f1 - f2) / rate;   // of phase, in turns; past what 6 V can bring back it slips one
            const double most = std::max(2.0, 6.0 * gain / swing);
            if (error > most) error -= 1.0;
            else if (error < -most) error += 1.0;
            step1 = f1 / rate * 0.25, step2 = f2 / rate * 0.25;
        }
        double f2 = 300.0;
    };
    double rate = 48000.0;
    std::array<Bug, 2> bug{};
};

inline Panel envelatorPanel()
{
    static const std::array<const char*, 8> modes{"AR", "AD", "CYCLE"};
    return {"en",
            {{"a1", "A 1", 0, 1, 0.2f}, {"d1", "D 1", 0, 1, 0.55f}, {"am1", "AMOD 1", 0, 1, 0}, {"dm1", "DMOD 1", 0, 1, 0},
             {"a2", "A 2", 0, 1, 0.2f}, {"d2", "D 2", 0, 1, 0.6f}, {"am2", "AMOD 2", 0, 1, 0}, {"dm2", "DMOD 2", 0, 1, 0}, {"mixmod", "MIXMOD", 0, 1, 0}, {"mix", "MIX", 0, 1, 0.5f}},
            {{"mode1", "MODE 1", 0, 2, 1, modes}, {"mode2", "MODE 2", 0, 2, 0, modes}},
            {{"amod1", "AMOD 1"}, {"dmod1", "DMOD 1"}, {"gate1", "GATE 1"}, {"amod2", "AMOD 2"}, {"dmod2", "DMOD 2"}, {"gate2", "GATE 2"}, {"mix1", "MIX 1"}, {"mix2", "MIX 2"}, {"mixmodin", "MIXMOD"}},
            {{"pos1", "OUT+ 1"}, {"neg1", "OUT- 1"}, {"sqr1", "SQR 1"}, {"end1", "END 1"}, {"pos2", "OUT+ 2"}, {"neg2", "OUT- 2"}, {"sqr2", "SQR 2"}, {"end2", "END 2"}, {"mixout", "MIX OUT"}}};
}
inline Panel borgPanel()
{
    static const std::array<const char*, 8> ranges{"LOW", "HIGH"};
    return {"bo",
            {{"f1", "FREQ 1", 0, 1, 0.7f}, {"p1", "PEAK 1", 0, 1, 0.6f}, {"t1", "TYPE 1", 0, 1, 0}, {"m1", "MOD 1", 0, 1, 0}, {"r1", "LFO 1", 0, 1, 0.45f},
             {"f2", "FREQ 2", 0, 1, 0.7f}, {"p2", "PEAK 2", 0, 1, 0.6f}, {"t2", "TYPE 2", 0, 1, 0}, {"m2", "MOD 2", 0, 1, 0}, {"r2", "LFO 2", 0, 1, 0.5f}},
            {{"range1", "LFO 1", 0, 1, 0, ranges}, {"range2", "LFO 2", 0, 1, 0, ranges}},
            {{"fc1", "FC 1"}, {"key1", "KEY 1"}, {"mod1", "MOD 1"}, {"in1", "IN 1"}, {"fc2", "FC 2"}, {"key2", "KEY 2"}, {"mod2", "MOD 2"}, {"in2", "IN 2"}, {"mult", "MULTIPLE"}},
            {{"tri1", "TRI 1"}, {"saw1", "SAW 1"}, {"sqr1", "SQR 1"}, {"out1", "OUT 1"}, {"tri2", "TRI 2"}, {"saw2", "SAW 2"}, {"sqr2", "SQR 2"}, {"out2", "OUT 2"}, {"mu1", "MULT 1"}, {"mu2", "MULT 2"}, {"mu3", "MULT 3"}},
            {"l1", "l2"}};
}
inline Panel mixolatorPanel()
{
    static const std::array<const char*, 8> does{"VCA", "RING"};
    return {"mi",
            {{"x11", "X1 1", 0, 1, 0.8f}, {"x21", "X2 1", 0, 1, 0.8f}, {"y1", "Y 1", 0, 1, 0.8f}, {"z1", "Z 1", 0, 1, 0}, {"log1", "ZMOD 1", 0, 1, 0},
             {"x12", "X1 2", 0, 1, 0.8f}, {"x22", "X2 2", 0, 1, 0.8f}, {"y2", "Y 2", 0, 1, 0.8f}, {"z2", "Z 2", 0, 1, 0}, {"log2", "ZMOD 2", 0, 1, 0}},
            {{"ring1", "MODE 1", 0, 1, 0, does}, {"ring2", "MODE 2", 0, 1, 0, does}},
            {{"ix11", "X1 1"}, {"ix21", "X2 1"}, {"iy1", "Y 1"}, {"iz1", "ZMOD 1"}, {"ix12", "X1 2"}, {"ix22", "X2 2"}, {"iy2", "Y 2"}, {"iz2", "ZMOD 2"}, {"mult", "MULTIPLE"}},
            {{"xp1", "X+ 1"}, {"xn1", "X- 1"}, {"yp1", "Y+ 1"}, {"yn1", "Y- 1"}, {"xp2", "X+ 2"}, {"xn2", "X- 2"}, {"yp2", "Y+ 2"}, {"yn2", "Y- 2"}, {"mu1", "MULT 1"}, {"mu2", "MULT 2"}, {"mu3", "MULT 3"}},
            {"l1", "l2"}};
}
inline Panel wogglePanel()
{
    return {"wo",
            {{"r1", "LFO RATE 1", 0, 1, 0.35f}, {"s1", "SMOOTH R. 1", 0, 1, 0.5f}, {"w1", "WOGGLE R. 1", 0, 1, 0.6f}, {"t1", "WOGGLE T. 1", 0, 1, 0.45f}, {"c1", "CLUSTER 1", 0, 1, 0},
             {"r2", "LFO RATE 2", 0, 1, 0.45f}, {"s2", "SMOOTH R. 2", 0, 1, 0.4f}, {"w2", "WOGGLE R. 2", 0, 1, 0.6f}, {"t2", "WOGGLE T. 2", 0, 1, 0.3f}, {"c2", "CLUSTER 2", 0, 1, 0}},
            {},
            {{"rate1", "RATE 1"}, {"clock1", "CLOCK 1"}, {"rate2", "RATE 2"}, {"clock2", "CLOCK 2"}, {"dist1", "DISTURB 1"}, {"dist2", "DISTURB 2"}},
            {{"out1", "OUT 1"}, {"lfo1", "LFO 1"}, {"step1", "STEP 1"}, {"smcv1", "SMOOTH 1"}, {"smt1", "SM. TONE 1"}, {"wocv1", "WOGGLED 1"}, {"wot1", "WO. TONE 1"},
             {"out2", "OUT 2"}, {"lfo2", "LFO 2"}, {"step2", "STEP 2"}, {"smcv2", "SMOOTH 2"}, {"smt2", "SM. TONE 2"}, {"wocv2", "WOGGLED 2"}, {"wot2", "WO. TONE 2"}, {"ch3", "CHILD 3"}, {"ch4", "CHILD 4"}},
            {"l1", "l2"}};
}

}  // namespace rack
