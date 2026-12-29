#pragma once

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file Bxr.hpp
/// @brief AI Synthesis's AI250 BXR: the arithmetic of a boxcar averager. An ARGUMENT of two signals (or of one and its
///        own oscillator), a FUNCTION of that, a distortion, a blend; and two geiger gates. After its manual: the
///        firmware is closed, and what the manual leaves open is in scripture/brain/cells/modular.md.
namespace rack {

class Bxr final : public Module {
public:
    enum Knob { argument, function, level1, level2, pitch, shape, drive, blend };
    enum Setting { source, range, swap };
    enum In { iPitch, iShape, iBlend, iArg, iFunc, iDrive, i1, i2 };
    enum Out { oGate1, oGate2, oOsc, oOut };
    static constexpr int arguments = 9, functions = 6, shapes = 10;
    static constexpr double full = 5.0;   ///< What goes in and out of it, V: it is a converter's range.

    std::array<double, 2> flash{};   ///< The gates since the last look, V: they are shorter than a picture.

    void prepare(double r) override { rate = r, perStep = r / 48000.0, clear(); }
    void clear() override
    {
        phase = 0.0, held = 0.0, was = 0.0, out = {}, left = {}, flash = {};
        since = period = 0.0, clocks = 0, high = false, clocked = false;
    }
    void set(const float* k, const float* s) override
    {
        for (std::size_t i = 0; i < knob.size(); ++i) knob[i] = static_cast<double>(k[i]);
        own = s[source] > 0.5f, audio = s[range] > 0.5f, crossed = s[swap] > 0.5f;
        cvPitch = 1e9;
    }
    /// @brief Which of @p n a knob at 0..1 stands on.
    static int pick(double v, int n) { return std::clamp(static_cast<int>(v * n), 0, n - 1); }
    static double hertz(double k, bool audioRange) { return audioRange ? 16.3516 * exp2(k * 9.0) : 0.02 * exp2(k * 11.0); }
    static constexpr double ratios[13] = {1.0 / 16, 1.0 / 8, 1.0 / 6, 0.25, 1.0 / 3, 0.5, 1, 2, 3, 4, 6, 8, 16};

    static double combine(int which, double a, double b)   ///< The ARGUMENT, V.
    {
        constexpr double least = 1e-3;
        switch (which) {
        case 0: return a;
        case 1: return b;
        case 2: return a + b;
        case 3: return a - b;
        case 4: return b - a;
        case 5: return a * b * 0.1;
        case 6: return std::sqrt(a * a + b * b);
        case 7: return a / std::max(std::fabs(b), least);
        default: return 10.0 * a / std::max(std::fabs(b), least);
        }
    }
    /// @brief The distortion of @p x (1: full scale), @p d 0..1: a valve's curve, leaning to one side, up to the middle; then a folder.
    static double distort(double x, double d)
    {
        if (d < 0.002) return x;
        const double t = std::min(1.0, d * 2.0), g = 1.0 + 14.0 * t * t, lean = 0.06 * g * t, back = std::tanh(lean);
        double y = (std::tanh(x * g + lean) - back) / (1.0 + back);
        const double in = std::min(1.0, t * 4.0);   // comes in over the knob's first eighth
        y = x + (y - x) * in;
        if (d > 0.5) {
            const double f = (d - 0.5) * 2.0, folded = sine(x * (1.0 + 7.0 * f) * 0.5);
            y += (folded - y) * std::min(1.0, f * 6.0);
        }
        return y;
    }

    void sample(int) override
    {
        const auto turn = [this](Knob k, In i) { return std::clamp(knob[k] + in[i] * 0.2, 0.0, 1.0); };   // 5 V: all of it
        // --- the oscillator ---
        const double cv = in[iPitch];
        if (!audio && has(iPitch)) clock(cv);
        else clocked = false;
        if (clocked) step = ratio() / period;
        else if (cv != cvPitch) cvPitch = cv, step = std::min(hertz(knob[pitch], audio) * exp2(cv) / rate, 0.45);
        phase += step;
        if (phase >= 1.0) phase -= std::floor(phase), held = next() * 2.0 - 1.0;
        const double osc = full * wave(pick(turn(shape, iShape), shapes));

        // --- the arithmetic, in volts ---
        const double first = std::clamp(in[i1], -full, full) * knob[level1];
        const double second = own ? osc : std::clamp(in[i2], -full, full) * knob[level2];
        const double a = crossed ? second : first, b = crossed ? first : second;
        const double x = combine(pick(turn(argument, iArg), arguments), a, b);
        double y = 0.0;
        switch (pick(turn(function, iFunc), functions)) {
        case 0: y = std::log(std::max(std::fabs(x), 1e-4)); break;
        case 1: y = std::sqrt(std::fabs(x)); break;
        case 2: y = x; break;
        case 3: y = x * x; break;
        case 4: y = (was - x) * perStep * 0.01; break;
        default: y = (was - x) * perStep; break;
        }
        const double moved = std::fabs(x - was);
        was = x;
        const double wet = distort(std::clamp(y / full, -40.0, 40.0), turn(drive, iDrive)), mix = turn(blend, iBlend);
        out[oOut] = std::clamp(first + (full * wet - first) * mix, -full, full);
        out[oOsc] = osc;

        // --- the geiger gates: chance, the likelier the harder the two meet (1) and the faster the result jumps (2) ---
        const double hit[2] = {std::fabs(a * b) * (1.0 / (full * full)), std::min(1.0, moved * (1.0 / full))};
        for (std::size_t g = 0; g < 2; ++g) {
            if (left[g] > 0) --left[g];
            else if (hit[g] > 0.004 && next() < hit[g] * hit[g] * 300.0 / rate) left[g] = static_cast<int>(0.004 * rate);
            const bool on = left[g] > static_cast<int>(0.002 * rate);   // 2 ms, and as long until there can be another
            out[oGate1 + g] = on ? full : 0.0;
            if (on) flash[g] = full;
        }
    }
    bool text(bool isKnob, int index, float value, char* to, std::size_t size) const override
    {
        if (!isKnob) return false;
        const double v = static_cast<double>(value);
        static constexpr const char* args[arguments] = {"A", "B", "A+B", "A-B", "B-A", "A*B/10", "SQRT(A2+B2)", "A/|B|", "10A/|B|"};
        static constexpr const char* funcs[functions] = {"LN(|X|)", "SQRT|X|", "X", "X2", "-DX/DT/100", "-DX/DT"};
        static constexpr const char* waves[shapes] = {"SINE", "TRIANGLE", "RAMP UP", "RAMP DOWN", "SQUARE", "HALF SINE", "-HALF SINE", "EXP UP", "EXP DOWN", "S+H"};
        const auto say = [&](const char* format, double x) { std::snprintf(to, size, format, x); return true; };
        switch (index) {
        case argument: std::snprintf(to, size, "%s", args[pick(v, arguments)]); return true;
        case function: std::snprintf(to, size, "%s", funcs[pick(v, functions)]); return true;
        case shape: std::snprintf(to, size, "%s", waves[pick(v, shapes)]); return true;
        case pitch: {
            if (clocked) {
                const double r = ratio();
                return r >= 1.0 ? say("CLOCK X%.0f", r) : say("CLOCK /%.0f", 1.0 / r);
            }
            const double f = hertz(v, audio);
            return f >= 1000.0 ? say("%.2f kHz", f * 0.001) : f >= 10.0 ? say("%.1f Hz", f) : say("%.2f Hz", f);
        }
        default: return say("%.0f%%", v * 100.0);
        }
    }

private:
    double ratio() const { return ratios[pick(knob[pitch], 13)]; }
    double next()
    {
        seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
        return static_cast<double>(seed) * (1.0 / 4294967296.0);
    }
    /// @brief The corner a jump has where it is sampled, taken off: @p t from the jump, in turns.
    double corner(double t) const
    {
        t -= std::floor(t);
        if (t < step) return t /= step, t + t - t * t - 1.0;
        if (t > 1.0 - step) return t = (t - 1.0) / step, t * t + t + t + 1.0;
        return 0.0;
    }
    double wave(int which) const   ///< -1..1
    {
        const double p = phase;
        switch (which) {
        case 0: return sine(p);
        case 1: return 1.0 - 4.0 * std::fabs(p - 0.5);
        case 2: return 2.0 * p - 1.0 - corner(p);
        case 3: return 1.0 - 2.0 * p + corner(p);
        case 4: return (p < 0.5 ? 1.0 : -1.0) + corner(p) - corner(p + 0.5);
        case 5: return std::max(0.0, sine(p));
        case 6: return std::min(0.0, sine(p));
        case 7: return (exp2(p * 6.0) - 1.0) * (2.0 / 63.0) - 1.0;
        case 8: return (exp2((1.0 - p) * 6.0) - 1.0) * (2.0 / 63.0) - 1.0;
        default: return held;
        }
    }
    /// @brief LFO with a cable in PITCH: two gates are a clock, which it then keeps to; anything else is 1 V/octave.
    void clock(double cv)
    {
        since += 1.0;
        if (!high && cv > 2.5 && last < 0.5) {   // straight up: a gate, not a tune
            if (since < rate * 10.0 && clocks > 0) {
                period = since, clocked = true;
                const double r = ratio(), at = static_cast<double>(clocks) * r;
                phase = at - std::floor(at + 1e-9);
                if (phase < step || phase < 1e-6) held = next() * 2.0 - 1.0;
            }
            since = 0.0, high = true;
            clocks = clocks % 48 + 1;   // every ratio there is comes round in 48
        } else if (cv < 0.5) high = false;
        if (since > std::max(rate * 2.0, period * 4.0)) {   // it has stopped
            if (clocked) cvPitch = 1e9;
            clocked = false, clocks = 0;
        }
        last = cv;
    }

    double rate = 48000.0, perStep = 1.0;
    std::array<double, 8> knob{};
    bool own = true, audio = true, crossed = false;
    double phase = 0.0, step = 0.0, held = 0.0, cvPitch = 1e9, was = 0.0;
    double since = 0.0, period = 0.0, last = 0.0;
    int clocks = 0;
    bool high = false, clocked = false;
    std::array<int, 2> left{};
    std::uint32_t seed = 2463534242u;
};

inline Panel bxrPanel()
{
    return {"bx",
            {{"arg", "ARGUMENT", 0, 1, 0, {}, nullptr}, {"func", "FUNCTION", 0, 1, 0.4167f, {}, nullptr}, {"lvl1", "IN 1 LVL", 0, 1, 1, {}, nullptr}, {"lvl2", "IN 2 LVL", 0, 1, 1, {}, nullptr},
             {"pitch", "OSC PITCH", 0, 1, 0.5f, {}, nullptr}, {"shape", "OSC SHAPE", 0, 1, 0, {}, nullptr}, {"dist", "DISTORTION", 0, 1, 0, {}, nullptr}, {"blend", "DRY/WET", 0, 1, 1, {}, nullptr}},
            {{"src", "B IS", 0, 1, 1, {"IN 2", "OSC"}, nullptr}, {"rate", "RATE", 0, 1, 1, {"LFO", "AUDIO"}, nullptr}, {"swap", "SWAP", 0, 1, 0, {"1=A 2=B", "1=B 2=A"}, nullptr}},
            {{"cvpitch", "PITCH"}, {"cvshape", "OSC SHAPE"}, {"cvblend", "DRY/WET"}, {"cvarg", "ARG"}, {"cvfunc", "FUNC"}, {"cvdist", "DIST."}, {"in1", "IN 1"}, {"in2", "IN 2"}},
            {{"g1", "GEIGER 1"}, {"g2", "GEIGER 2"}, {"osc", "OSC"}, {"out", "OUT"}}};
}

}  // namespace rack
