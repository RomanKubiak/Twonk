// StardustCore.h - reimplementation of the audio path of "Stardust" v1.5.1,
// the 2005 freeware mastering plugin by Juan Antonio Arguelles Rius (Arguru).
// Written from scratch from the observed maths of the original; no original code or graphics.
//
// Signal flow, per stereo sample:
//   20 Hz highpass
//   -> bass enhancer   : phase rotator (0/1/2/4 all-pass @200 Hz)  -> peak EQ 50..150 Hz
//   -> treble enhancer : phase rotator (0/1/2/4 all-pass @10 kHz)  -> peak EQ 10..15 kHz
//   -> stereo enhancer : delayed (L-R)/2 added to L, subtracted from R
//   -> 8-band compressor (bands peeled off one by one with 12 dB/oct lowpasses)
//   -> wideband compressor
//
// Attack/Release quirk, kept on purpose: the envelope coefficient is threshold^(1/(t*sr)), so the
// real time constant depends on the threshold, and a compressor set to 0 dB threshold never acts.
// Nothing is smoothed, limited or "improved": this is meant to null against the original.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

#ifndef STARDUST_LINE
#define STARDUST_LINE 4096            // stereo delay memory, a power of two: 20 ms up to 192 kHz
#endif
#ifdef STARDUST_SINGLE_LIBM           // squares-and-circles (O_C): only the float functions of libm exist
#define STARDUST_SIN(x) double(sinf(float(x)))
#define STARDUST_COS(x) double(cosf(float(x)))
#define STARDUST_P10(db) double(exp2f(float(db) * .0830482024f))
#define STARDUST_EXP2(x) exp2f(x)
#define STARDUST_FLOOR(x) floorf(x)
#else
#define STARDUST_SIN(x) std::sin(x)
#define STARDUST_COS(x) std::cos(x)
#define STARDUST_P10(db) std::pow(10., (db) * .025)
#define STARDUST_EXP2(x) std::exp2(x)
#define STARDUST_FLOOR(x) std::floor(x)
#endif

namespace stardust {

enum Param { BassRot, BassFreq, BassGain, BassQ, TrebRot, TrebFreq, TrebGain, TrebQ, Wide, Delay,
             MbIn, MbThr, MbRatio, MbAtk, MbRel, MbOut, WbIn, WbThr, WbRatio, WbAtk, WbRel, WbOut, kParams };
constexpr int kBands = 8;

// --- parameter mapping (0..1 knob value -> unit), as in the original ---
inline int   rotStages(float v) { return v < .25f ? 0 : v < .5f ? 1 : v < .75f ? 2 : 4; }
inline float bassHz(float v)    { return 50.f + 100.f * v; }
inline float trebHz(float v)    { return 10000.f + 5000.f * v; }
inline float eqQ(float v)       { return .2f + 1.8f * v; }
inline float eqDb(float v)      { return 12.f * v; }
inline float delayMs(float v)   { return 20.f * v * v; }
inline float attackMs(float v)  { return .1f + 199.9f * v * v * v; }
inline float releaseMs(float v) { return 50.f + 2950.f * v * v * v; }
inline float gainLin(float v)   { return STARDUST_EXP2((v - .5f) * 12.f); }   // -36..+36 dB
inline float threshLin(float v) { return STARDUST_EXP2((v - 1.f) * 6.f); }    // -36..0 dB

// --- fast log2/exp2 (error < 0.0002 dB over the range used) ---
inline float fastLog2(float x) {
    uint32_t u; std::memcpy(&u, &x, 4);
    int e = int(u >> 23) - 127; u = (u & 0x7fffffu) | 0x3f800000u;
    float m; std::memcpy(&m, &u, 4);
    if (m > 1.41421356f) { m *= .5f; ++e; }
    const float t = (m - 1.f) / (m + 1.f), t2 = t * t;
    return float(e) + t * (2.88539129f + t2 * (.961800694f + t2 * (.576584343f + t2 * .43425997f)));
}
inline float fastExp2(float x) {
    if (x < -120.f) return 0.f;
    if (x > 120.f) x = 120.f;
    const float fl = STARDUST_FLOOR(x + .5f), f = x - fl;
    const uint32_t u = uint32_t(int(fl) + 127) << 23;
    float s; std::memcpy(&s, &u, 4);
    return s * (1.f + f * (.693147182f + f * (.240226462f + f * (.0555032f + f * (.00961817f + f * (.00133335f + f * .000154f))))));
}

struct Coef { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
enum Type { LowPass, HighPass, AllPass, Peak };
inline Coef design(Type t, double f, double sr, double q, double db = 0) {
    if (f > .49 * sr) f = .49 * sr;
    const double w = 2 * 3.14159265358979323846 * f / sr, sh = STARDUST_SIN(w * .5), c = 1 - 2 * sh * sh,
                 al = sh * STARDUST_COS(w * .5) / q;        // half angle: exact enough at 20 Hz in single precision too
    double b0, b1, b2, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    switch (t) {
        case LowPass:  b1 = 2 * sh * sh; b0 = b2 = b1 * .5; break;
        case HighPass: b1 = -(1 + c); b0 = b2 = -b1 * .5; break;
        case AllPass:  b0 = a2; b1 = a1; b2 = a0; break;
        default: { const double A = STARDUST_P10(db);
            b0 = 1 + al * A; b1 = a1; b2 = 1 - al * A; a0 = 1 + al / A; a2 = 1 - al / A; }
    }
    const double k = 1 / a0;
    return { b0 * k, b1 * k, b2 * k, a1 * k, a2 * k };
}
struct State { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
inline double run(const Coef& c, State& s, double x) {
    const double y = c.b0 * x + c.b1 * s.x1 + c.b2 * s.x2 - c.a1 * s.y1 - c.a2 * s.y2;
    s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y;
    return y;
}

struct Comp {
    float env = 0, gain = 1;          // gain = last gain reduction, for meters
    inline float tick(float peak, float thr, float log2thr, float slope, float atk, float rel) {
        env = peak + (env - peak) * (peak > env ? atk : rel);
        return gain = env <= thr ? 1.f : fastExp2((fastLog2(env) - log2thr) * -slope);
    }
};
struct CompSet { float thr, lt, slope, atk, rel, in, out; };

class Core {
public:
    float p[kParams];
    float inPeak[2] = {0, 0}, outPeak[2] = {0, 0}; // reset by whoever draws the meters
    float bandMin[kBands], wideMin = 1;            // lowest gain since last reset

    Core() { pumpingHouse(p); clearMeters(); }
    static void pumpingHouse(float* d) {
        static const float v[kParams] = { .6125f, .3f, .5f, 2/3.f, 0, .5f, .25f, .5f, .5f, .5f,
            .5f, 1, 0, 1/3.f, 1/3.f, .5f, .5f, 2/3.f, 1, .313f, .27f, .5f };
        std::memcpy(d, v, sizeof v);
    }
    void clearMeters() { for (auto& b : bandMin) b = 1; wideMin = 1; inPeak[0] = inPeak[1] = outPeak[0] = outPeak[1] = 0; }
    void prepare(float sampleRate) {
        sr = sampleRate;
        hp = design(HighPass, 20, sr, .5);
        apB = design(AllPass, 200, sr, 1);
        apT = design(AllPass, 10000, sr, 1);
        static const double split[kBands - 1] = { 125, 400, 900, 2000, 4500, 8000, 12000 };
        for (int i = 0; i < kBands - 1; ++i) lp[i] = design(LowPass, split[i], sr, .5);
        reset(); update();
    }
    void reset() {
        std::memset(static_cast<void*>(st), 0, sizeof st); std::memset(line, 0, sizeof line);
        for (auto& c : band) c = Comp();
        wide = Comp(); pos = 0;
    }
    // Recompute coefficients from p[]; call when a parameter changed.
    void update() {
        nB = rotStages(p[BassRot]); nT = rotStages(p[TrebRot]);
        pkB = design(Peak, bassHz(p[BassFreq]), sr, eqQ(p[BassQ]), eqDb(p[BassGain]));
        pkT = design(Peak, trebHz(p[TrebFreq]), sr, eqQ(p[TrebQ]), eqDb(p[TrebGain]));
        widen = p[Wide] * 1.5f;
        dly = uint32_t(delayMs(p[Delay]) * .001f * sr); if (dly > kLine - 1) dly = kLine - 1;
        mb = comp(p + MbIn); wb = comp(p + WbIn);
    }
    inline void tick(float inL, float inR, float& outL, float& outR) {
        const float in[2] = { inL, inR }; float x[2];
        for (int c = 0; c < 2; ++c) {
            // the original adds rand() * 1e-14 (denormal guard, about -190 dB)
            seed = seed * 214013u + 2531011u;
            const float n = in[c] + float((seed >> 16) & 0x7fff) * 1e-14f;
            const float a = std::fabs(n); if (a > inPeak[c]) inPeak[c] = a;
            State* s = st[c];
            double v = run(hp, s[0], n);
            for (int i = 0; i < nB; ++i) v = run(apB, s[1 + i], v);
            v = run(pkB, s[5], v);
            for (int i = 0; i < nT; ++i) v = run(apT, s[6 + i], v);
            x[c] = float(run(pkT, s[10], v));
        }
        line[pos & (kLine - 1)] = (x[0] - x[1]) * .5f * widen;
        const float side = line[(pos - dly) & (kLine - 1)]; ++pos;
        x[0] += side; x[1] -= side;

        float sum[2] = { 0, 0 };
        for (int b = 0; b < kBands; ++b) {
            float y[2];
            for (int c = 0; c < 2; ++c) {
                if (b < kBands - 1) { y[c] = float(run(lp[b], st[c][11 + b], x[c])); x[c] -= y[c]; }
                else y[c] = x[c];
                y[c] *= mb.in;
            }
            const float g = band[b].tick(peak(y), mb.thr, mb.lt, mb.slope, mb.atk, mb.rel);
            if (g < bandMin[b]) bandMin[b] = g;
            sum[0] += y[0] * g; sum[1] += y[1] * g;
        }
        sum[0] *= mb.out * wb.in; sum[1] *= mb.out * wb.in;
        const float g = wide.tick(peak(sum), wb.thr, wb.lt, wb.slope, wb.atk, wb.rel);
        if (g < wideMin) wideMin = g;
        outL = sum[0] * g * wb.out; outR = sum[1] * g * wb.out;
        const float l = std::fabs(outL), r = std::fabs(outR);
        if (l > outPeak[0]) outPeak[0] = l;
        if (r > outPeak[1]) outPeak[1] = r;
    }
private:
    static constexpr uint32_t kLine = STARDUST_LINE;
    // The original keys its compressors from the QUIETER channel: min(|L|,|R|). Kept.
    static inline float peak(const float* v) { const float a = std::fabs(v[0]), b = std::fabs(v[1]); return a < b ? a : b; }
    CompSet comp(const float* q) const {      // in, thr, ratio, atk, rel, out
        CompSet c; c.thr = threshLin(q[1]); c.lt = (q[1] - 1.f) * 6.f; c.slope = q[2];
        const float na = attackMs(q[3]) * .001f * sr, nr = releaseMs(q[4]) * .001f * sr;
        c.atk = STARDUST_EXP2(c.lt / na);
        c.rel = STARDUST_EXP2(c.lt / nr);
        c.in = gainLin(q[0]); c.out = gainLin(q[5]); return c;
    }
    float sr = 44100, widen = 0, line[kLine] = {};
    uint32_t pos = 0, dly = 0, seed = 1;
    int nB = 0, nT = 0;
    Coef hp, apB, apT, pkB, pkT, lp[kBands - 1];
    State st[2][11 + kBands - 1];
    Comp band[kBands], wide;
    CompSet mb, wb;
};
} // namespace stardust
