#pragma once

#include <memory>

#include "Wiard.hpp"

/// @file WiardVoice.hpp
/// @brief Three more after the Wiard 300 series, for sound: CLASSIC VCO (GR-341), WAVEFORM CITY (GR-342) and OMNI FILTER.
namespace rack {

/// @brief A wave whose jumps and corners fall between samples: it is a sample late, so that both sides are smoothed.
struct Late {
    double last = 0.0, before = 0.0, after = 0.0;
    /// @brief It jumped by @p size, @p t of a sample ago.
    void jump(double size, double t) { before += 0.5 * size * t * t, after -= 0.5 * size * (1.0 - t) * (1.0 - t); }
    /// @brief Its slope changed by @p size a sample.
    void corner(double size, double t) { const double u = 1.0 - t; before += size * t * t * t / 6.0, after += size * u * u * u / 6.0; }
    double next(double now)
    {
        const double y = last + before;
        last = now + after, before = after = 0.0;
        return y;
    }
};

/// @brief The two modules' analog oscillator: four waves of one ramp, 4 V up and down, and a sync that can be soft.
struct WiardOscillator {
    static constexpr double high = 4.0;
    double p = 0.0, width = 0.5, was = 0.0, held = 0.0;
    bool up = true;
    std::uint32_t seed = 0x1B56C4E9u;
    Late saw, triangle, sines, pulse, random;

    static double tri(double x) { return high * (1.0 - 2.0 * std::fabs(2.0 * x - 1.0)); }
    /// @brief On by @p d of a sample, @p after of it still to come. @p over(a, b): the ramp went from a to b.
    template <class Over>
    void on(double d, double after, double dt, Over&& over)
    {
        for (int i = 0; i < 6; ++i) {
            if (up && p >= width) up = false, pulse.jump(-2.0 * high, d + after);
            double e = p < 0.5 ? 0.5 : 1.0;
            const bool falls = up && width < e;
            if (falls) e = width;
            const double need = (e - p) / dt;
            if (need > d) {
                over(p, p + d * dt), p += d * dt;
                return;
            }
            over(p, e), d -= need, p = e;
            const double t = d + after;
            if (falls) up = false, pulse.jump(-2.0 * high, t);
            else if (e == 0.5) triangle.corner(-8.0 * high * dt, t);
            else saw.jump(-2.0 * high, t), triangle.corner(8.0 * high * dt, t), start(t);
        }
    }
    void start(double t)
    {
        p = 0.0;
        if (up) return;
        up = true, pulse.jump(2.0 * high, t);   // PULSE goes up: a new random voltage, one of 64
        seed = seed * 1664525u + 1013904223u;
        const double v = static_cast<double>(seed >> 26) * (8.0 / 63.0);
        random.jump(v - held, t), held = v;
    }
    /// @brief A sample of @p dt turns. @p sync: the jack's volts; @p hold: how much of a turn before its end listens to it, 1 hard, 0 none.
    template <class Over>
    void run(double dt, double sync, double hold, Over&& over)
    {
        dt = std::clamp(dt, 1e-9, 0.45);
        if (sync > 1.0 && was <= 1.0 && hold > 0.01) {
            const double t = std::clamp((sync - 1.0) / (sync - was), 0.0, 1.0);   // so long ago
            on(1.0 - t, t, dt, over);
            if (p > 1.0 - hold) {
                saw.jump(-2.0 * high * p, t), triangle.jump(-high - tri(p), t), sines.jump(-high * sine(p), t);
                if (p > 0.5) triangle.corner(8.0 * high * dt, t);
                start(t);
            }
            on(t, 0.0, dt, over);
        } else
            on(1.0, 0.0, dt, over);
        was = sync;
    }
    double ramp() { return saw.next(high * (2.0 * p - 1.0)); }
    double threes() { return triangle.next(tri(p)); }
    double round() { return sines.next(high * sine(p)); }
    double square() { return pulse.next(up ? high : -high); }
    double chance() { return random.next(held); }
};

/// @brief What both have around it: its pitch, the AR envelope that is a lag, the VCA.
struct WiardVoice {
    double at = 0.0, fc1 = 0.0, hold = 0.0, lin = 0.0, rise = 0.0, fall = 0.0, ar = 0.0, slow = 0.0, level = 0.0;
    Eased volume;
    Clip clip;
    static double hertz(double coarse, double fine, bool high)   ///< 0 V is C2, and there it is with COARSE at 0.3.
    {
        return (high ? 261.6255653 * std::pow(2.0, 10.0 * (coarse - 0.5)) : 0.1 * std::pow(200.0, coarse)) * std::pow(2.0, fine - 0.5);
    }
    static double seconds(double k) { return 0.0005 * std::pow(2.0, 14.0 * k); }   ///< To two thirds of the way: 0.5 ms to 8 s.
    double pitch(double oct, double cv, double linear, double rate)
    {
        slow += (linear - slow) * 2.0 * pi * 5.0 / rate;   // the linear input is AC coupled
        const double x = oct + cv;
        return at / rate * (x != 0.0 ? exp2(x) : 1.0) * std::max(0.0, 1.0 + 0.4 * lin * (linear - slow));
    }
    double envelope(double gate) { const double x = std::max(0.0, gate); return ar += (x - ar) * (x > ar ? rise : fall); }
    double amplify(double x, double cv, double rate)
    {
        const double y = clip(x * std::clamp(volume.next(Envelator::ease / rate) + 0.1 * cv, 0.0, 1.0)), a = std::fabs(y);
        level = a > level ? a : level * (1.0 - 8.0 / rate);
        return y;
    }
    void times(double a, double r, double rate) { rise = 1.0 - std::exp(-1.0 / (seconds(a) * rate)), fall = 1.0 - std::exp(-1.0 / (seconds(r) * rate)); }
    void clear() { ar = slow = level = 0.0, clip = {}; }
    static void written(double f, char* to, std::size_t size) { std::snprintf(to, size, f < 1.0 ? "%.3f Hz" : f < 1000.0 ? "%.1f Hz" : "%.2f kHz", f < 1000.0 ? f : f / 1000.0); }
    static void timed(double k, char* to, std::size_t size)
    {
        const double t = seconds(k);
        std::snprintf(to, size, t < 0.01 ? "%.1f ms" : t < 1.0 ? "%.0f ms" : "%.1f s", t < 1.0 ? 1000.0 * t : t);
    }
};

/// @brief CLASSIC VCO: five waves, three exponential inputs, a linear one, sync, an envelope and a VCA.
class ClassicVco final : public Module {
public:
    enum Knob { coarse, fc1, width, pwm, attack, fine, synch, lin, vol, release };
    enum Setting { range };
    enum In { iOct, iFc, iFc1, iLin, iSync, iPwm, iGate, iVca1, iVca2, iVcaEnv, iMult };
    enum Out { oSine, oTri, oSaw, oPulse, oRand, oAr, oVca, oMult };

    void prepare(double r) override { rate = r, clear(); }
    void clear() override { out = {}, lamp = {}, osc = {}, v.clear(); }
    void set(const float* k, const float* s) override
    {
        const auto of = [k](int i) { return static_cast<double>(k[i]); };
        v.at = WiardVoice::hertz(of(coarse), of(fine), s[range] > 0.5f), v.fc1 = of(fc1), v.hold = of(synch), v.lin = of(lin), v.volume.want = of(vol);
        v.times(of(attack), of(release), rate);
        wide = 0.1 + 0.8 * of(width), byPwm = 0.08 * of(pwm);
    }
    void sample(int) override
    {
        const double ar = v.envelope(in[iGate]);
        osc.width = std::clamp(wide + byPwm * (has(iPwm) ? in[iPwm] : ar), 0.1, 0.9);
        osc.run(v.pitch(in[iOct] + in[iFc], v.fc1 * in[iFc1], in[iLin], rate), in[iSync], v.hold, [](double, double) {});
        out[oSine] = osc.round(), out[oTri] = osc.threes(), out[oSaw] = osc.ramp(), out[oPulse] = osc.square(), out[oRand] = osc.chance(), out[oAr] = ar;
        out[oVca] = v.amplify((has(iVca1) ? in[iVca1] : out[oPulse]) + in[iVca2], has(iVcaEnv) ? in[iVcaEnv] : ar, rate);
        lamp[0] = v.level;
        for (std::size_t m = 0; m < 3; ++m) out[oMult + m] = in[iMult];
    }
    bool text(bool knob, int index, float x, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        const double k = static_cast<double>(x);
        if (index == coarse) WiardVoice::written(v.at, to, size);
        else if (index == fine) std::snprintf(to, size, "%+.1f ST", 12.0 * k - 6.0);
        else if (index == attack || index == release) WiardVoice::timed(k, to, size);
        else if (index == width) std::snprintf(to, size, "%.0f%%", 10.0 + 80.0 * k);
        else return percent(x, to, size);
        return true;
    }

private:
    double rate = 48000.0, wide = 0.5, byPwm = 0.0;
    WiardOscillator osc;
    WiardVoice v;
};

/// @brief WAVEFORM CITY's 256 curves of 256 points, by bank and wave: made here, after the list of its second EPROM. What
///        that has recorded (speech, a Mellotron, a piano) is here put together from sines.
struct Curves {
    std::array<std::array<std::int32_t, 257>, 256> sum{};   ///< Each one's points, 256 to an 8 bit step, added up.
    static const Curves& get()
    {
        static const std::unique_ptr<const Curves> all = std::make_unique<const Curves>();
        return *all;
    }
    /// @brief The curve @p w between points @p a and @p b (0 to 256), on average: -1 to 1.
    double between(int w, double a, double b) const
    {
        const std::array<std::int32_t, 257>& s = sum[static_cast<std::size_t>(w)];
        if (std::fabs(b - a) < 1e-6) {
            const std::size_t i = static_cast<std::size_t>(std::clamp(a, 0.0, 255.0));
            return (s[i + 1] - s[i]) * (1.0 / 32512.0);
        }
        return area(w, a, b) / (b - a);
    }
    double area(int w, double a, double b) const
    {
        const std::array<std::int32_t, 257>& s = sum[static_cast<std::size_t>(w)];
        const auto to = [&s](double x) { const std::size_t i = static_cast<std::size_t>(std::clamp(x, 0.0, 255.0)); return s[i] + (x - static_cast<double>(i)) * (s[i + 1] - s[i]); };
        return (to(b) - to(a)) * (1.0 / 32512.0);
    }
    using Points = std::array<double, 256>;
    Curves()
    {
        Points round{}, ramp{}, box{}, three{}, two{};
        for (std::size_t i = 0; i < 256; ++i) {
            const double x = static_cast<double>(i) / 256.0;
            round[i] = std::sin(2.0 * pi * x), ramp[i] = 2.0 * x - 1.0, box[i] = i < 128 ? 1.0 : -1.0;
            three[i] = x < 0.25 ? 4.0 * x : x < 0.75 ? 2.0 - 4.0 * x : 4.0 * x - 4.0, two[i] = i < 128 ? 4.0 * x - 1.0 : 4.0 * x - 3.0;
        }
        const auto sines = [&round](auto&& much, auto&& turn) {   // up to 100 harmonics, as loud as it goes
            Points p{};
            for (std::size_t h = 1; h <= 100; ++h) {
                const double a = much(static_cast<double>(h));
                const std::size_t from = static_cast<std::size_t>(std::lround(256.0 * turn(static_cast<double>(h)))) & 255;
                if (std::fabs(a) > 1e-4) for (std::size_t i = 0; i < 256; ++i) p[i] += a * round[(h * i + from) & 255];
            }
            return p;
        };
        const auto still = [](double) { return 0.0; };
        std::uint32_t seed = 0x5EEDu;
        const auto chance = [&seed] { return static_cast<double>(static_cast<std::int32_t>(seed = seed * 1664525u + 1013904223u)) / 2147483648.0; };
        const auto each = [](auto&& f) { Points p{}; for (std::size_t i = 0; i < 256; ++i) p[i] = f(i); return p; };
        const auto mixed = [&each](const Points& a, const Points& b, double t) { return each([&](std::size_t i) { return a[i] + (b[i] - a[i]) * t; }); };
        // three formants each, Hz: the vowels and voiced sounds; the last three are breath
        static constexpr double mouth[13][3] = {{270, 2290, 3010}, {390, 1990, 2550}, {530, 1840, 2480}, {660, 1720, 2410}, {730, 1090, 2440}, {570, 840, 2410}, {440, 1020, 2240}, {300, 870, 2240}, {640, 1190, 2390}, {490, 1350, 1690}, {280, 1300, 2300}, {250, 1000, 2200}, {380, 880, 2600}};
        static constexpr const char* scale[16] = {"XXXXXXXXXXXX", "X.X.XX.X.X.X", "X.XX.X.XX..X", "X.XX.X.XX.X.", "X.XX.X.X.XX.", "XX.X.X.XX.X.", "X.X.X.XX.X.X", "X.X.XX.XX.X.", "X.X.X.X.X.X.", ".X.X..X.X.X.", "X...X..X....", "X...X....X..", "..X....X...X", "X....X...X..", "..X...X..X..", "X..........."};
        for (int w = 0; w < 16; ++w) {
            const double t = w / 15.0;
            const std::size_t z = static_cast<std::size_t>(w);
            const Points* way[5] = {&round, &three, &box, &ramp, &two};
            const int leg = std::min(3, w * 4 / 15);
            put(0, w, mixed(*way[leg], *way[leg + 1], w / 3.75 - leg));
            put(1, w, one(w, round, three, box, ramp, chance, each));
            put(2, w, mixed(round, box, t));
            put(3, w, each([&](std::size_t i) { return round[i] + (2.0 * std::fabs(round[i / 2]) - 1.0 - round[i]) * t; }));
            put(4, w, mixed(round, ramp, t));
            put(5, w, each([&](std::size_t i) { const double r = 2.0 * std::fabs(round[i / 2]) - 1.0; return r + (box[i] - r) * t; }));
            put(6, w, each([&](std::size_t i) { const std::size_t k = i & 127; return k < static_cast<std::size_t>(64.0 - 60.0 * t) ? 1.0 : -1.0; }));
            put(7, w, each([&](std::size_t i) {   // w + 1 of 16 pulses, as evenly as a counter's bits have it
                const std::size_t slot = i / 16, turned = (slot & 1) << 3 | (slot & 2) << 1 | (slot & 4) >> 1 | (slot & 8) >> 3;
                return turned <= z && (i & 15) < 8 ? 1.0 : -1.0;
            }));
            put(8, w, w < 13 ? sines([&](double h) {
                double a = 0.0;
                for (int f = 0; f < 3; ++f) { const double d = (110.0 * h - mouth[w][f]) / (60.0 + 25.0 * f); a += (f == 0 ? 1.0 : 0.5) / (1.0 + d * d); }
                return h < 40 ? a : 0.0;
            }, [](double h) { return 0.02 * h * h; }) : sines([&](double h) { return h > (w == 13 ? 40 : w == 14 ? 22 : 8) && h < (w == 13 ? 90 : w == 14 ? 45 : 60) ? 0.6 + 0.4 * chance() : 0.0; }, [&](double) { return chance(); }));
            put(9, w, sines([](double h) { return h < 30 ? 1.0 / h : 0.0; }, [&](double h) { return 0.31 * h * h + 0.07 * w * std::sin(1.7 * h); }));
            put(10, w, sines([&](double h) { return std::fabs(std::sin(pi * h / 8.2)) / h * std::exp(-0.09 * w * h) * (h < 40 ? 1.0 : 0.0); }, [](double h) { return 0.013 * h * h; }));
            put(11, w, sines([&](double h) { return h == 1 ? 1.0 : h <= 5 ? std::clamp(4.0 * t - (h - 2.0), 0.0, 1.0) : 0.0; }, still));
            put(12, w, sines([&](double h) { return h <= 5 ? std::max(0.0, 1.0 - std::fabs(4.0 * t - (h - 1.0))) : 0.0; }, still));
            put(13, w, sines([&](double h) { const double c = std::pow(2.0, 5.0 * t), r = h / c; return 1.0 / h / std::sqrt((1.0 - r * r) * (1.0 - r * r) + 0.06 * r * r); }, still));
            put(14, w, each([&](std::size_t i) { return round[(z + 1) * i & 255]; }));
            std::array<std::int32_t, 257>& s = sum[240 + z];   // a quantizer: -5 to 5 V in, 0 to 5 V out of the 10 V range, in 1/12 V
            int note = 0;
            for (std::size_t i = 0; i < 256; ++i) {
                for (int n = static_cast<int>(static_cast<double>(i) * 60.0 / 256.0); n >= 0; --n)
                    if (scale[z][n % 12] == 'X') { note = n; break; }
                s[i + 1] = s[i] + static_cast<std::int32_t>(std::lround((note / 60.0 - 1.0) * 32512.0));
            }
        }
    }

private:
    /// @brief The bank of single waves, to be stepped through: the last three are noise.
    template <class Chance, class Each>
    static Points one(int w, const Points& round, const Points& three, const Points& box, const Points& ramp, Chance& chance, const Each& each)
    {
        double held = 0.0;
        return each([&](std::size_t i) {
            const auto turned = [i](const Points& p, std::size_t n) { return p[n * i & 255]; };
            switch (w) {
            case 0: return round[i];
            case 1: return three[i];
            case 2: return box[i];
            case 3: return ramp[i];
            case 4: return -ramp[i];
            case 5: return i < 64 ? 2.0 * std::sin(pi * static_cast<double>(i) / 128.0) - 1.0 : 2.0 * std::exp(-static_cast<double>(i - 64) / 45.0) - 1.0;   // a shark's fin
            case 6: return 0.8 * ramp[i] + 0.2 * turned(round, 10);
            case 7: return turned(box, 4) * round[i];
            case 8: return std::max(three[i], turned(three, 3));
            case 9: return 0.6 * round[i] + 0.4 * turned(round, 7);
            case 10: return round[i] * turned(round, 5);
            case 11: return i < 26 ? 1.0 : -1.0;
            case 12: return 0.5 * turned(ramp, 2) + 0.5 * turned(box, 3);
            case 13: if (i % 16 == 0) held = chance(); return held;
            case 14: if (i % 4 == 0) held = chance(); return held;
            default: return chance();
            }
        });
    }
    void put(int bank, int wave, const Points& p)
    {
        double most = 1e-9;
        for (double x : p) most = std::max(most, std::fabs(x));
        std::array<std::int32_t, 257>& s = sum[static_cast<std::size_t>(16 * bank + wave)];
        for (std::size_t i = 0; i < 256; ++i) s[i + 1] = s[i] + 256 * static_cast<std::int32_t>(std::lround(127.0 * p[i] / most));
    }
};

/// @brief WAVEFORM CITY: the oscillator's ramp, or any signal, reads out a curve; an envelope sweeps through 16 of them.
class WaveformCity final : public Module {
public:
    enum Knob { coarse, fc1, wave, waveEnv, attack, fine, synch, bank, vol, release };
    enum Setting { range, swing };
    enum In { iOct, iFc, iFc1, iLin, iSync, iWave, iWaveEnv, iVca, iVcaEnv, iGate, iMult };
    enum Out { oSine, oTri, oSaw, oWave, oAr, oVca, oMult };

    void prepare(double r) override { rate = r, curves = &Curves::get(), clear(); }
    void clear() override { out = {}, lamp = {}, osc = {}, v.clear(), x0 = 128.0; }
    void set(const float* k, const float* s) override
    {
        const auto of = [k](int i) { return static_cast<double>(k[i]); };
        v.at = WiardVoice::hertz(of(coarse), of(fine), s[range] > 0.5f), v.fc1 = of(fc1), v.hold = of(synch), v.lin = 0.5, v.volume.want = of(vol);
        v.times(of(attack), of(release), rate);
        first = 15.0 * of(wave) + 0.5, sweep = 1.6 * of(waveEnv), row = static_cast<int>(15.0 * of(bank) + 0.5), both = s[swing] > 0.5f;
    }
    void sample(int) override
    {
        const double ar = v.envelope(in[iGate]);
        const int column = static_cast<int>(std::clamp(first + sweep * (has(iWaveEnv) ? in[iWaveEnv] : ar), 0.0, 15.0)), w = 16 * row + column;
        const double dt = v.pitch(in[iOct] + in[iFc], v.fc1 * in[iFc1], in[iLin], rate);
        double y;
        if (has(iWave)) {
            osc.run(dt, in[iSync], v.hold, [](double, double) {});
            const double x = std::clamp(25.6 * (in[iWave] + 5.0), 0.0, 255.999);
            y = curves->between(w, std::min(x0, x), std::max(x0, x)), x0 = x;
        } else {   // what the ramp went over in this sample, on average: steps and jumps without their aliases
            double area = 0.0, way = 0.0;
            osc.run(dt, in[iSync], v.hold, [&](double a, double b) { area += curves->area(w, 256.0 * a, 256.0 * b), way += 256.0 * (b - a); });
            y = way > 1e-6 ? area / way : curves->between(w, 256.0 * osc.p, 256.0 * osc.p);
        }
        out[oSine] = osc.round(), out[oTri] = osc.threes(), out[oSaw] = osc.ramp(), out[oAr] = ar;
        osc.square(), osc.chance();
        out[oWave] = both ? 5.0 * y : 5.0 + 5.0 * y;
        out[oVca] = v.amplify(has(iVca) ? in[iVca] : out[oWave], has(iVcaEnv) ? in[iVcaEnv] : ar, rate);
        lamp[0] = column, lamp[1] = row, lamp[2] = v.level;
        for (std::size_t m = 0; m < 3; ++m) out[oMult + m] = in[iMult];
    }
    bool text(bool knob, int index, float x, char* to, std::size_t size) const override
    {
        static constexpr const char* names[16] = {"BASIC", "SEQUENCE", "SINE-SQR", "SINE-FWR", "SINE-SAW", "FWR-SQR", "PWM", "RATES", "SPEECH", "STRINGS", "PIANO", "ADDING", "OVERTONE", "FILTER", "HARMONIC", "QUANTIZE"};
        if (!knob) return false;
        const double k = static_cast<double>(x);
        const int n = static_cast<int>(15.0 * k + 0.5);
        if (index == coarse) WiardVoice::written(v.at, to, size);
        else if (index == fine) std::snprintf(to, size, "%+.1f ST", 12.0 * k - 6.0);
        else if (index == attack || index == release) WiardVoice::timed(k, to, size);
        else if (index == wave) std::snprintf(to, size, "%d", n);
        else if (index == bank) std::snprintf(to, size, "%d %s", n, names[n]);
        else return percent(x, to, size);
        return true;
    }

private:
    double rate = 48000.0, first = 0.5, sweep = 0.0, x0 = 128.0;
    int row = 0;
    bool both = true;
    const Curves* curves = nullptr;
    WiardOscillator osc;
    WiardVoice v;
};

/// @brief OMNI FILTER: four inputs in two pairs, four poles in a ring, and what comes out of them moved by a voltage from
///        24 dB low-pass over 12 dB band-pass and 24 dB high-pass to an all-pass (a phaser with the input mixed in).
class OmniFilter final : public Module {
public:
    enum Knob { coarse, mix12, mix34, fc1, mode, fine, q, qmod, lin, fc2 };
    enum Setting { phase, mixin };
    enum In { iIn1, iIn2, iIn3, iIn4, iOct, iFc1, iFc2, iLin, iQ, iMode, iMult };
    enum Out { oOut, oOut2, oTwelve, oMult };
    static double hertz(double c, double f) { return 20.0 * std::pow(2.0, 10.0 * c + f - 0.5); }
    static constexpr double most = 4.7;   ///< The feedback; from 4 on it sings.

    void prepare(double r) override { rate = r, clear(); }
    void clear() override { out = {}, lamp = {}, s = {}, y4 = 0.0, doubler = {}, halver = {}, level = 0.0; }
    void set(const float* k, const float* x) override
    {
        const auto of = [k](int i) { return static_cast<double>(k[i]); };
        at = hertz(of(coarse), of(fine)), one.want = of(mix12), two.want = of(mix34), back.want = of(q), by1 = of(fc1), by2 = of(fc2), byQ = 0.1 * of(qmod), byLin = 0.2 * of(lin);
        which.want = 3.0 * of(mode), turned = x[phase] > 0.5f, dry.want = x[mixin] > 0.5f ? 1.0 : 0.0;
    }
    void sample(int) override
    {
        const double e = Envelator::ease / rate;
        const double cv = in[iOct] + by1 * in[iFc1] + by2 * in[iFc2];
        const double f = std::clamp(at * (cv != 0.0 ? exp2(cv) : 1.0) * std::max(0.0, 1.0 + byLin * in[iLin]), 2.0, 0.45 * rate);
        const double k = most * std::clamp(back.next(e) + byQ * in[iQ], 0.0, 1.0), m = std::clamp(which.next(e) + 0.3 * in[iMode], 0.0, 3.0), wet = 1.0 - 0.5 * dry.next(e);
        const double x = one.next(e) * (in[iIn1] + in[iIn2]) + two.next(e) * (in[iIn3] + in[iIn4]);
        const auto near = [m](double to) { return std::max(0.0, 1.0 - std::fabs(m - to)); };
        const std::array<double, 4> is{near(0.0), near(1.0), near(2.0), near(3.0)};
        const double g = tangent(pi * f / (2.0 * rate)), through = g / (1.0 + g), hold = 1.0 / (1.0 + g);
        std::array<double, 2> d{};
        std::array<std::array<double, 2>, 3> to{};
        doubler.run(std::clamp(x, -20.0, 20.0), d[0], d[1]);
        for (std::size_t h = 0; h < 2; ++h) {
            const double sent = (turned ? -d[h] : d[h]) * (1.0 + 0.3 * k), g4 = through * through * through * through;
            const double rest = (((s[0] * through + s[1]) * through + s[2]) * through + s[3]) * hold + g4 * sent;
            double r = 1.0;
            for (int i = 0; i < 3; ++i) {   // what comes back is held by the feedback amplifier
                const double u = y4 * (1.0 / 7.0);
                r = 1.0 / std::sqrt(1.0 + u * u);
                y4 -= (y4 * (1.0 + g4 * k * r) - rest) / (1.0 + g4 * k * r * r * r);
            }
            const double u = y4 * (1.0 / 7.0), y0 = sent - k * y4 / std::sqrt(1.0 + u * u);
            std::array<double, 5> y{y0};
            for (std::size_t i = 0; i < 4; ++i) y[i + 1] = through * y[i] + hold * s[i], s[i] = 2.0 * y[i + 1] - s[i];
            const double pass4 = y[0] - 8.0 * y[1] + 24.0 * y[2] - 32.0 * y[3] + 16.0 * y[4], pass2 = y[0] - 4.0 * y[1] + 4.0 * y[2];
            const double others = is[0] * y[4] + is[1] * 4.0 * (y[2] - 2.0 * y[3] + y[4]) + is[2] * (y[0] - 4.0 * y[1] + 6.0 * y[2] - 4.0 * y[3] + y[4]);
            to[0][h] = others + is[3] * (wet * pass4 + (1.0 - wet) * d[h]);
            to[1][h] = -others + is[3] * ((1.0 - wet) * d[h] - wet * pass4);
            to[2][h] = (is[0] + is[1]) * y[2] + is[2] * (y[0] - 2.0 * y[1] + y[2]) + is[3] * pass2;
        }
        if (!(std::fabs(s[0]) < 1e4 && std::fabs(s[3]) < 1e4 && std::isfinite(y4))) s = {}, y4 = 0.0;
        for (std::size_t i = 0; i < 3; ++i) out[i] = std::clamp(halver[i].run(to[i][0], to[i][1]), -rail, rail);
        for (std::size_t i = 0; i < 3; ++i) out[oMult + i] = in[iMult];
        const double a = std::fabs(out[oOut]);
        level = a > level ? a : level * (1.0 - 8.0 / rate);
        lamp[0] = level, lamp[1] = m;
    }
    bool text(bool knob, int index, float x, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        const double k = static_cast<double>(x);
        static constexpr const char* names[4] = {"LP", "BP", "HP", "AP"};
        if (index == coarse) std::snprintf(to, size, at < 999.5 ? "%.0f Hz" : "%.2f kHz", at < 999.5 ? at : at / 1000.0);
        else if (index == fine) std::snprintf(to, size, "%+.1f ST", 12.0 * k - 6.0);
        else if (index == fc2) std::snprintf(to, size, "%+.0f%%", 100.0 * k);
        else if (index == mode) {
            const double m = 3.0 * k, rest = m - std::floor(m + 0.5);
            const int n = static_cast<int>(m);
            if (std::fabs(rest) < 0.04) std::snprintf(to, size, "%s", names[static_cast<int>(m + 0.5)]);
            else std::snprintf(to, size, "%s-%s %.0f%%", names[n], names[n + 1], 100.0 * (m - n));
        } else return percent(x, to, size);
        return true;
    }

private:
    double rate = 48000.0, at = 1000.0, by1 = 0.0, by2 = 0.0, byQ = 0.0, byLin = 0.0, y4 = 0.0, level = 0.0;
    bool turned = false;
    Eased one, two, back, which, dry;
    std::array<double, 4> s{};
    Doubler doubler;
    std::array<Halver, 3> halver{};
};

inline Panel classicPanel()
{
    return {"cl",
            {{"coarse", "COARSE", 0, 1, 0.3f}, {"fc1", "FC1", 0, 1, 0}, {"pulse", "PULSE", 0, 1, 0.5f}, {"pwm", "PWM", 0, 1, 0}, {"attack", "ATTACK", 0, 1, 0.1f},
             {"fine", "FINE", 0, 1, 0.5f}, {"synch", "SYNCH", 0, 1, 0}, {"lin", "LIN", 0, 1, 0}, {"vol", "VOL", 0, 1, 0}, {"release", "RELEASE", 0, 1, 0.55f}},
            {{"range", "RANGE", 0, 1, 1, {"LOW", "HIGH"}}},
            {{"oct", "1V/OCT"}, {"fc", "FC"}, {"ifc1", "FC1"}, {"ilin", "LIN"}, {"isync", "SYNCH"}, {"ipwm", "PWM"}, {"gate", "GATE"}, {"vca1", "VCA 1"}, {"vca2", "VCA 2"}, {"vcaenv", "VCA ENV"}, {"mult", "MULTIPLE"}},
            {{"sine", "SINE"}, {"tri", "TRI"}, {"saw", "SAW"}, {"pul", "PULSE"}, {"rand", "RAND"}, {"ar", "AR ENV"}, {"out", "VCA OUT"}, {"mu1", "MULT 1"}, {"mu2", "MULT 2"}, {"mu3", "MULT 3"}},
            {"l1"}};
}
inline Panel cityPanel()
{
    return {"wc",
            {{"coarse", "COARSE", 0, 1, 0.3f}, {"fc1", "FC1", 0, 1, 0}, {"wave", "WAVE", 0, 1, 0}, {"wenv", "WAVE ENV", 0, 1, 0.6f}, {"attack", "ATTACK", 0, 1, 0.1f},
             {"fine", "FINE", 0, 1, 0.5f}, {"synch", "SYNCH", 0, 1, 0}, {"bank", "BANK", 0, 1, 0}, {"vol", "VOL", 0, 1, 0}, {"release", "RELEASE", 0, 1, 0.55f}},
            {{"range", "RANGE", 0, 1, 1, {"LOW", "HIGH"}}, {"swing", "WS OUT", 0, 1, 1, {"10V", "+/-5V"}}},
            {{"oct", "1V/OCT"}, {"fc", "FC"}, {"ifc1", "FC1"}, {"ilin", "LIN"}, {"isync", "SYNCH"}, {"wsin", "WS IN"}, {"wavenv", "WAV ENV"}, {"vca", "VCA"}, {"vcaenv", "VCA ENV"}, {"gate", "GATE"}, {"mult", "MULTIPLE"}},
            {{"sine", "SINE"}, {"tri", "TRI"}, {"saw", "SAW"}, {"ws", "WS OUT"}, {"ar", "AR ENV"}, {"out", "VCA OUT"}, {"mu1", "MULT 1"}, {"mu2", "MULT 2"}, {"mu3", "MULT 3"}},
            {"w", "b", "l1"}};
}
inline Panel omniPanel()
{
    return {"om",
            {{"coarse", "COARSE", 0, 1, 0.6f}, {"m12", "1-2 MIX", 0, 1, 0.8f}, {"m34", "3-4 MIX", 0, 1, 0.8f}, {"f1", "F CONT 1", 0, 1, 0}, {"mode", "MODE", 0, 1, 0},
             {"fine", "FINE", 0, 1, 0.5f}, {"q", "Q", 0, 1, 0.3f}, {"qm", "Q MOD", 0, 1, 0}, {"lin", "LINEAR", 0, 1, 0}, {"f2", "F CONT 2", -1, 1, 0}},
            {{"phase", "PHASE", 0, 1, 0, {"+", "-"}}, {"mixin", "MIX IN", 0, 1, 0, {"OFF", "ON"}}},
            {{"in1", "IN 1"}, {"in2", "IN 2"}, {"in3", "IN 3"}, {"in4", "IN 4"}, {"oct", "1V/OCT"}, {"fc1", "FC 1"}, {"fc2", "FC 2"}, {"ilin", "LINEAR"}, {"iqm", "Q MOD"}, {"imode", "MODE"}, {"mult", "MULTIPLE"}},
            {{"out", "OUT"}, {"out2", "OUT 2"}, {"db12", "12 DB"}, {"mu1", "MULT 1"}, {"mu2", "MULT 2"}, {"mu3", "MULT 3"}},
            {"l1", "m"}};
}

}  // namespace rack
