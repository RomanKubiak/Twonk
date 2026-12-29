#pragma once

#include "Wiard.hpp"

/// @file WiardControl.hpp
/// @brief Two more after the Wiard 300 series, for voltages: SEQUANTIZER (GR-321) and JAG (one side of a 311C).
namespace rack {

/// @brief SEQUANTIZER: eight steps, a quantizer of 16 semitones, a slide, octave switches and a transposition.
///
/// The step is a three bit counter whose bits SELECT turns over (exclusive or): with a clock that is another order to run
/// in, without one it is the step itself.
class Sequantizer final : public Module {
public:
    enum Knob { step1, select = 8, slide };
    enum Setting { reset };
    enum In { iStep, iReset, iSlide, iSelect, iUp, iDown, iTrans, iMult };
    enum Out { oRaw, oQuant, oGate1, oMult = 10 };
    static constexpr double threshold = 2.0;                                                 ///< Every gate's, V.
    static double seconds(double k) { return k < 0.005 ? 0.0 : 0.002 * std::pow(2.0, 9.0 * k); }   ///< To two thirds of the way: 2 ms to 1 s.

    void prepare(double r) override { rate = r, clear(); }
    void clear() override { out = {}, count = 0, clock = false, v = 0.0, started = false; }
    void set(const float* k, const float* s) override
    {
        for (std::size_t i = 0; i < 8; ++i) {
            const double x = static_cast<double>(k[i]);
            raw[i] = 10.0 * x, note[i] = std::floor(15.0 * x + 0.5) / 12.0;
        }
        order = 7.0 * static_cast<double>(k[select]) + 0.5, button = s[reset] > 0.5f;
        const double t = seconds(static_cast<double>(k[slide]));
        lag = t > 0.0 ? 1.0 - std::exp(-1.0 / (t * rate)) : 1.0;
    }
    void sample(int) override
    {
        const bool c = in[iStep] > threshold;
        if (c && !clock) count = (count + 1) & 7;
        clock = c;
        if (button || in[iReset] > threshold) count = 0;
        const int turned = static_cast<int>(std::clamp(order + 0.8 * in[iSelect], 0.0, 7.0));
        const std::size_t now = static_cast<std::size_t>(count ^ turned);
        const double want = note[now] + (in[iUp] > threshold ? 1.0 : 0.0) - (in[iDown] > threshold ? 1.0 : 0.0) + in[iTrans];
        const bool slides = started && (!has(iSlide) || in[iSlide] > threshold);
        v += (want - v) * (slides ? lag : 1.0), started = true;
        out[oRaw] = raw[now], out[oQuant] = std::clamp(v, -rail, rail);
        for (std::size_t i = 0; i < 8; ++i) out[oGate1 + i] = i == now ? 10.0 : 0.0;
        for (std::size_t m = 0; m < 3; ++m) out[oMult + m] = in[iMult];
    }
    bool text(bool knob, int index, float x, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        const double k = static_cast<double>(x);
        if (index < select) std::snprintf(to, size, "+%d %.1f V", static_cast<int>(15.0 * k + 0.5), 10.0 * k);
        else if (index == select) std::snprintf(to, size, "%d FIRST", 1 + static_cast<int>(7.0 * k + 0.5));
        else if (seconds(k) <= 0.0) std::snprintf(to, size, "OFF");
        else std::snprintf(to, size, "%.0f ms", 1000.0 * seconds(k));
        return true;
    }

private:
    double rate = 48000.0, order = 0.5, lag = 1.0, v = 0.0;
    std::array<double, 8> raw{}, note{};
    int count = 0;
    bool button = false, clock = false, started = false;
};

/// @brief JAG: a joystick, what is between eight points round a circle, its middle and its edge; an LFO of two phases that
///        can walk round it, and a gate with a button.
class Jag final : public Module {
public:
    enum Knob { freq, stickX, stickY };
    enum Setting { mode, jumper, polarity, press };
    enum In { iGate, iX, iY };
    enum Out { oGate, oSine, oCosine, oX, oY, oOne, oDome = 13, oEdge };
    static double hertz(double k) { return 0.004 * std::pow(2.0, 14.0 * k); }   ///< 250 s to 66 Hz.

    void prepare(double r) override { rate = r, clear(); }
    void clear() override { out = {}, phase = 0.0, latched = pressed = false; }
    void set(const float* k, const float* s) override
    {
        by = hertz(static_cast<double>(k[freq])) / rate, x.want = static_cast<double>(k[stickX]), y.want = static_cast<double>(k[stickY]);
        how = static_cast<int>(std::lround(s[mode])), either = s[jumper] > 0.5f, ten = s[polarity] > 0.5f;
        const bool now = s[press] > 0.5f;
        if (now && !pressed) latched = !latched;
        pressed = now;
        if (how != 2) latched = false;
    }
    void sample(int) override
    {
        phase += by;
        if (phase >= 1.0) phase -= 1.0;
        out[oSine] = 6.0 * sine(phase), out[oCosine] = 6.0 * sine(phase + 0.25);
        const bool gate = has(iGate) ? in[iGate] > 1.0 : out[oCosine] > 0.0;
        const bool on = how == 0 ? (either ? gate || pressed : gate && pressed) : how == 1 ? pressed : latched && (gate || !either);
        out[oGate] = on ? 10.0 : 0.0;
        const double e = Envelator::ease / rate, sx = x.next(e), sy = y.next(e);
        out[oX] = ten ? 5.0 + 5.0 * sx : 5.0 * sx, out[oY] = ten ? 5.0 + 5.0 * sy : 5.0 * sy;
        const auto unit = [this](double v) { return std::clamp(ten ? 0.2 * v - 1.0 : 0.2 * v, -1.0, 1.0); };
        const double a = has(iX) ? unit(in[iX]) : sx, b = has(iY) ? unit(in[iY]) : sy;
        // each point has what of the way goes towards it: 1 is at the bottom, and on they go clockwise
        constexpr double h = 0.70710678118654752;
        const double up = (a + b) * h, down = (a - b) * h;
        const std::array<double, 8> way{-b, -up, -a, -down, b, up, a, down};
        for (std::size_t i = 0; i < 8; ++i) out[oOne + i] = 10.0 * std::clamp(way[i], 0.0, 1.0);
        const double far = std::sqrt(a * a + b * b);
        out[oDome] = 10.0 * std::max(0.0, 1.0 - far), out[oEdge] = 10.0 * std::max(std::fabs(a), std::fabs(b));
    }
    bool text(bool knob, int index, float v, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        const double k = static_cast<double>(v);
        if (index != freq) std::snprintf(to, size, "%+.1f V", ten ? 5.0 + 5.0 * k : 5.0 * k);
        else if (hertz(k) < 0.1) std::snprintf(to, size, "%.0f s", 1.0 / hertz(k));
        else std::snprintf(to, size, hertz(k) < 10.0 ? "%.2f Hz" : "%.1f Hz", hertz(k));
        return true;
    }

private:
    double rate = 48000.0, phase = 0.0, by = 0.0;
    Eased x, y;
    int how = 0;
    bool either = false, ten = false, pressed = false, latched = false;
};

inline Panel sequantizerPanel()
{
    Panel p{"sq", {}, {{"reset", "RESET", 0, 1, 0, {}, "%.0f"}},
            {{"step", "STEP"}, {"rst", "RESET"}, {"sld", "SLIDE"}, {"sel", "SELECT"}, {"up", "OCT+"}, {"down", "OCT-"}, {"trans", "TRANSPOSE"}, {"mult", "MULTIPLE"}},
            {{"raw", "10 V"}, {"quant", "QUANT"}, {"g1", "GATE 1"}, {"g2", "GATE 2"}, {"g3", "GATE 3"}, {"g4", "GATE 4"}, {"g5", "GATE 5"}, {"g6", "GATE 6"}, {"g7", "GATE 7"}, {"g8", "GATE 8"},
             {"mu1", "MULT 1"}, {"mu2", "MULT 2"}, {"mu3", "MULT 3"}}};
    static const std::array<const char*, 8> ids{"s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8"}, names{"STEP 1", "STEP 2", "STEP 3", "STEP 4", "STEP 5", "STEP 6", "STEP 7", "STEP 8"};
    for (std::size_t i = 0; i < 8; ++i) p.knobs.push_back({ids[i], names[i], 0, 1, 0});
    p.knobs.push_back({"select", "SELECT", 0, 1, 0}), p.knobs.push_back({"slide", "SLIDE", 0, 1, 0});
    return p;
}
inline Panel jagPanel()
{
    return {"jg",
            {{"freq", "LFO FREQ", 0, 1, 0.5f}, {"x", "STICK X", -1, 1, 0}, {"y", "STICK Y", -1, 1, 0}},
            {{"mode", "GATE MODE", 0, 2, 1, {"REPEAT", "MOMENT", "LATCH"}}, {"set", "JUMPER", 0, 1, 0, {"AND", "OR"}}, {"polar", "POLARITY", 0, 1, 0, {"+/-5V", "0-10V"}}, {"button", "BUTTON", 0, 1, 0, {}, "%.0f"}},
            {{"gatein", "GATE"}, {"jx", "JAG X"}, {"jy", "JAG Y"}},
            {{"gate", "GATE"}, {"sine", "SINE"}, {"cosine", "COSINE"}, {"xo", "STICK X"}, {"yo", "STICK Y"}, {"j1", "1"}, {"j2", "2"}, {"j3", "3"}, {"j4", "4"}, {"j5", "5"}, {"j6", "6"}, {"j7", "7"}, {"j8", "8"}, {"dome", "DOME"}, {"edge", "EDGE"}}};
}

}  // namespace rack
