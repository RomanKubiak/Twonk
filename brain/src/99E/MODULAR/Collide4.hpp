#pragma once

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file Collide4.hpp
/// @brief Joranalogue x Hainbach's Collide 4, quadrature spectral computer: an input section (preamplifier, filter of
///        variable width, amplifier), a through-zero oscillator with sine and cosine, and a lock-in amplifier's detector
///        (90 degree network, two ring modulators, two low-pass filters, sum, difference, magnitude, phase). The numbers
///        are its manual's; what that leaves open is in scripture/brain/cells/modular.md.
namespace rack {

class Collide4 final : public Module {
public:
    enum Knob { centre, width, res, gain, gainMod, coarse, fine, symm, efm, ofm, tc };
    enum Setting { pre, track, oscRange, tcRange, hilbert };
    enum In { iPing, iGain, iCentre, iWidth, iVoct, iEfm, iOfm, iTc, iMinus, iPlus, iRes, iX, iY, iI, iQ };
    enum Out { oMon, oI, oQ, oX, oY, oDiff, oSum, oMag, oPhase, outs };

    double level = 0.0;   ///< The filter's output since the last look, V, and whether anything clipped.
    bool over = false;

    void prepare(double r) override
    {
        rate = r, fast = 2.0 * r;
        couple = tangent(pi * 16.0 / rate), fmCouple = tangent(pi * 2.0 / rate);
        pingFall = std::exp(-1.0 / (0.0006 * rate));
        dome.prepare(fast);
        clear();
    }
    void clear() override
    {
        acPlus = acFm = high = low = {};
        lowX = lowY = {};
        clipIn = clipOut = {};
        upIn = upX = upY = upI = upQ = {};
        down = {};
        dome.clear();
        ping = 0.0, armed = true, y = 0.0, turns = 0.0, fmLast = 0.0;
        cvMid = cvOsc = cvTc = 1e9;   // not known: worked out with the next sample
        out = {};
    }
    void set(const float* k, const float* s) override
    {
        for (std::size_t i = 0; i < knob.size(); ++i) knob[i] = static_cast<double>(k[i]);
        static constexpr double gains[7] = {0.0, 0.1, 0.31622777, 1.0, 3.1622777, 10.0, 31.622777};
        preGain = gains[std::clamp(static_cast<int>(std::lround(s[pre])), 0, 6)];
        tracking = s[track] > 0.5f, audio = s[oscRange] > 0.5f, tcAudio = s[tcRange] > 0.5f, turned = s[hilbert] > 0.5f;
        // LOW: 2.8 mHz to 180 Hz with FINE's share, 1 Hz in the middle
        const double c = knob[coarse], f = knob[fine] * 2.0 - 1.0;
        base = audio ? log22 + c * span + f * 0.25 : f * 0.4 + (c < 0.5 ? (c - 0.5) * 2.0 * 8.08 : (c - 0.5) * 2.0 * 7.09);
        filterBase = tracking ? (knob[centre] - 0.5) * 10.0 : log22 + knob[centre] * span;
        cvMid = cvOsc = cvTc = 1e9;
    }
    static double tcOctaves(double k, bool audioRange) { return audioRange ? log22 + k * span : -2.7369656 + k * 9.9657843; }   ///< 0.15 to 150 Hz
    static double coarseHertz(double k, double f, bool audioRange)
    {
        return exp2(audioRange ? log22 + k * span + (f * 2.0 - 1.0) * 0.25 : (f * 2.0 - 1.0) * 0.4 + (k < 0.5 ? (k - 0.5) * 16.16 : (k - 0.5) * 14.18));
    }

    void sample(int) override
    {
        // --- the voltages, once a sample -----------------------------------------------------------------
        const double octaves = audio ? 1.0 : 1.5;   // LOW is more sensitive: 0.66 V/oct
        const double osc = base + octaves * (in[iVoct] + in[iEfm] * knob[efm]);
        if (osc != cvOsc) cvOsc = osc, hertz = std::min(exp2(osc), fast * 0.24);
        const double wide = std::clamp(knob[width] * 10.0 + in[iWidth], 0.0, 12.0) * 0.5;
        const double mid = filterBase + (tracking ? osc : 0.0) + in[iCentre];
        if (mid != cvMid || wide != cvWide) {
            cvMid = mid, cvWide = wide;
            const double top = std::min(exp2(mid + wide), fast * 0.42), bottom = std::min(exp2(mid - wide), fast * 0.42);
            gHigh = tangent(pi * bottom / fast), gWide = tangent(pi * top / fast);
            const double g = tangent(pi * std::sqrt(top * bottom) / fast);
            sharp = g * g / (gHigh * gWide) - 1.0;
        }
        const double time = in[iTc];
        if (time != cvTc) cvTc = time, gTc = pole(tcOctaves(knob[tc], tcAudio) + time);
        // the feedback that sings: at full width just over the mark at three quarters, less the narrower it is
        const double r = std::clamp(knob[res] + in[iRes] * 0.2, 0.0, 1.0);
        const double back = r < 0.75 ? r * (1.0 / 0.75) : 1.0 + (r - 0.75) * 0.4;
        gLow = gWide * (1.0 + sharp * r * r);   // the upper corner is right as a filter; ringing, the pitch is
        const double decibels = std::clamp(knob[gain] * 60.0 + in[iGain] * knob[gainMod] * 12.0, -20.0, 100.0);
        if (decibels != gainDb) gainDb = decibels, amp = exp2(decibels * 0.16609640474);

        // PING: past 3 V, a spike into the preamplifier
        if (in[iPing] > 3.0 && armed) ping = 9.0, armed = false;
        else if (in[iPing] < 1.0) armed = true;
        const double signal = acPlus.high(in[iPlus] - in[iMinus], couple) + ping;
        ping = ping > 1e-6 ? ping * pingFall : 0.0;
        // through-zero FM: AC in AUDIO, so that an offset does not change the pitch
        const double fm = (audio ? acFm.high(in[iOfm], fmCouple) : in[iOfm]) * knob[ofm] * 0.2;

        // --- the sound, twice a sample --------------------------------------------------------------------
        double sig[2], ex[2], ey[2], ei[2], eq[2], made[outs][2];
        upIn.run(signal * preGain, sig[0], sig[1]);
        if (has(iX)) upX.run(in[iX], ex[0], ex[1]);
        if (has(iY)) upY.run(in[iY], ey[0], ey[1]);
        if (has(iI)) upI.run(in[iI], ei[0], ei[1]);
        if (has(iQ)) upQ.run(in[iQ], eq[0], eq[1]);
        const double symmetry = knob[symm] * 2.0 - 1.0, a = gLow / ((1.0 + gLow) * (1.0 + gHigh));
        for (int k = 0; k < 2; ++k) {
            // preamplifier, then the filter: a high-pass and a low-pass that move apart, their output fed back
            const double x = clipIn(sig[k]);
            if (std::fabs(sig[k]) > rail) over = true;
            const double rest = (low.s - gLow * high.s / (1.0 + gHigh)) / (1.0 + gLow);
            for (int n = 0; n < 2; ++n) {   // the feedback saturates: solved by Newton from the sample before
                const double q = 1.0 + y * y * (1.0 / 144.0), root = 1.0 / std::sqrt(q), fed = y * root;
                y -= (y - a * (x + back * fed) - rest) / (1.0 - a * back * root / q);
            }
            const double u = x + back * y / std::sqrt(1.0 + y * y * (1.0 / 144.0));
            y = low.low(high.high(u, gHigh), gLow);
            if (!(std::fabs(y) < 1000.0)) y = 0.0, high = {}, low = {};
            const double loud = y * amp, mon = clipOut(loud);
            if (std::fabs(loud) > rail) over = true;
            level = std::max(level, std::fabs(mon));

            // the oscillator: SYMM. says how much of the frequency there is without FM, and which way it turns
            const double step = hertz * (symmetry + (k == 0 ? 0.5 * (fm + fmLast) : fm)) / fast;
            turns += std::clamp(step, -0.45, 0.45);
            turns -= std::floor(turns);
            const double I = 5.0 * sine(turns + 0.25), Q = 5.0 * sine(turns);

            // the detector
            double X = mon, Y = mon;
            if (turned) dome.run(mon, X, Y);
            if (has(iX)) X = ex[k];
            if (has(iY)) Y = ey[k];
            const double x1 = lowX.low(std::clamp(X * (has(iI) ? ei[k] : I) * 0.2, -rail, rail), gTc);
            const double y1 = lowY.low(std::clamp(Y * (has(iQ) ? eq[k] : Q) * 0.2, -rail, rail), gTc);
            made[oMon][k] = mon, made[oI][k] = I, made[oQ][k] = Q, made[oX][k] = x1, made[oY][k] = y1;
            made[oDiff][k] = std::clamp(x1 - y1, -rail, rail), made[oSum][k] = std::clamp(x1 + y1, -rail, rail);
            if (wanted >> oMag & 1u) made[oMag][k] = std::min(std::sqrt(x1 * x1 + y1 * y1), rail);
            if (wanted >> oPhase & 1u) made[oPhase][k] = degrees(y1, x1) * (1.0 / 18.0);
        }
        fmLast = fm;
        for (std::size_t o = 0; o < outs; ++o)
            if (wanted >> o & 1u) out[o] = down[o].run(made[o][0], made[o][1]);
            else if (o < oMag) out[o] = made[o][1];   // for its lamp
        last[0] = made[oX][1], last[1] = made[oY][1];
    }
    void end(const cell::Io&) override   // the lamps of outputs nobody listens to
    {
        if (!(wanted >> oMag & 1u)) out[oMag] = std::min(std::hypot(last[0], last[1]), rail);
        if (!(wanted >> oPhase & 1u)) out[oPhase] = degrees(last[1], last[0]) / 18.0;
    }
    bool text(bool isKnob, int index, float value, char* to, std::size_t size) const override
    {
        if (!isKnob) return false;
        const double v = static_cast<double>(value);
        const auto say = [&](const char* format, double x) { std::snprintf(to, size, format, x); return true; };
        const auto hz = [&](double f) { return f >= 1000.0 ? say("%.2f kHz", f * 0.001) : f >= 10.0 ? say("%.1f Hz", f) : f >= 0.1 ? say("%.2f Hz", f) : say("%.1f mHz", f * 1000.0); };
        switch (index) {
        case centre: return tracking ? say("%+.2f OCT", (v - 0.5) * 10.0) : hz(exp2(log22 + v * span));
        case width: return say("%.1f OCT", v * 10.0);
        case gain: return say("+%.1f dB", v * 60.0);
        case gainMod: return say("%+.1f dB/V", v * 12.0);
        case coarse: return hz(coarseHertz(v, 0.5, audio));
        case fine: return say(audio ? "%+.2f ST" : "%+.2f OCT", audio ? (v * 2.0 - 1.0) * 3.0 : (v * 2.0 - 1.0) * 0.4);
        case symm: return say("%+.0f%%", (v * 2.0 - 1.0) * 100.0);
        case efm: return say("%+.2f OCT/V", v * (audio ? 1.0 : 1.5));
        case ofm: return say("%+.0f%%", v * 100.0);
        case tc: return hz(exp2(tcOctaves(v, tcAudio)));
        default: return say("%.0f%%", v * 100.0);
        }
    }

private:
    static constexpr double log22 = 4.4594316186372973, span = 9.9657842846620870;   ///< 22 Hz, and the octaves to 22 kHz.
    double pole(double octaves) const { return tangent(pi * std::min(exp2(octaves), fast * 0.42) / fast); }

    double rate = 48000.0, fast = 96000.0;
    std::array<double, 11> knob{};
    double preGain = 0.0, base = 0.0, filterBase = 0.0;
    bool tracking = false, audio = true, tcAudio = true, turned = false;
    double couple = 0.0, fmCouple = 0.0, pingFall = 0.0;
    double cvMid = 1e9, cvWide = 0.0, cvOsc = 1e9, cvTc = 1e9, gHigh = 0.0, gLow = 0.0, gWide = 0.0, sharp = 0.0, gTc = 0.0, hertz = 0.0, gainDb = 1e9, amp = 1.0;
    Pole acPlus, acFm, high, low;
    TwoPole lowX, lowY;
    Clip clipIn, clipOut;
    Doubler upIn, upX, upY, upI, upQ;
    std::array<Halver, outs> down{};
    Dome dome;
    double ping = 0.0, y = 0.0, turns = 0.0, fmLast = 0.0;
    bool armed = true;
    std::array<double, 2> last{};
};

inline Panel collidePanel()
{
    return {"co",
            {{"centre", "CENTRE", 0, 1, 0.5f, {}, nullptr}, {"width", "WIDTH", 0, 1, 1, {}, nullptr}, {"res", "RES", 0, 1, 0, {}, nullptr}, {"gain", "GAIN", 0, 1, 0, {}, nullptr},
             {"gainmod", "GAIN MOD", -1, 1, 0, {}, nullptr}, {"coarse", "COARSE", 0, 1, 0.5f, {}, nullptr}, {"fine", "FINE", 0, 1, 0.5f, {}, nullptr}, {"symm", "SYMM", 0, 1, 1, {}, nullptr},
             {"efm", "EXP FM", -1, 1, 0, {}, nullptr}, {"ofm", "0 FM", -1, 1, 0, {}, nullptr}, {"tc", "TIME", 0, 1, 1, {}, nullptr}},
            {{"pre", "PREAMP", 0, 6, 3, {"OFF", "-20 dB", "-10 dB", "0 dB", "+10 dB", "+20 dB", "+30 dB"}, nullptr},
             {"track", "FILTER", 0, 1, 0, {"FREE", "TRACK"}, nullptr}, {"osc", "OSC", 0, 1, 1, {"LOW", "AUDIO"}, nullptr},
             {"tcr", "TIME", 0, 1, 1, {"LOW", "AUDIO"}, nullptr}, {"hilbert", "X/Y", 0, 1, 0, {"X=Y", "90 DEG"}, nullptr}},
            {{"ping", "PING"}, {"cvgain", "GAIN"}, {"cvcentre", "CNTR"}, {"cvwidth", "WIDTH"}, {"voct", "V/OCT"}, {"cvefm", "EFM"}, {"cvofm", "0FM"}, {"cvtc", "TC"},
             {"minus", "IN-"}, {"plus", "IN+"}, {"cvres", "RES"}, {"x", "X IN"}, {"y", "Y IN"}, {"i", "I IN"}, {"q", "Q IN"}},
            {{"mon", "MON"}, {"oi", "OSC I"}, {"oq", "OSC Q"}, {"ox", "X' OUT"}, {"oy", "Y' OUT"}, {"diff", "X'-Y'"}, {"sum", "X'+Y'"}, {"mag", "MAG"}, {"phase", "PHASE"}}};
}

}  // namespace rack
