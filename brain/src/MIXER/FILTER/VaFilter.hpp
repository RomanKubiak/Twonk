#pragma once

#include <cmath>
#include <iterator>

/// @file VaFilter.hpp
/// @brief The FILTER cell's SALLEN-KEY and SVF: Fredemus' va-filter (github.com/Fredemus/va-filter,
///        GPL-3.0) ported from Rust - its two "fast" circuit models, its Newton solver with homotopy,
///        its DC filter and its 2x polyphase half-band oversampler - with the numbers unchanged.
///
/// This file and VaFilter.cpp are under the GPL-3.0, as the original; so is the FILTER cell built
/// with them (scripture/brain/cells/filter.md).
///
/// - SALLEN-KEY: a 2-pole low pass after the MS-20's second revision; an OTA core with nonlinear op
///   amp buffers and a diode pair limiting the resonance (va-filter's SallenKeyCoreFast). It
///   oscillates from a resonance of 0.8.
/// - SVF: a 2-pole multimode after the EDP Wasp's; an OTA core, nonlinear op amp buffers and a diode
///   clipper on the damping (SvfCoreFast). LP, HP, BP, NOTCH and BP NORM (BP2).
///
/// Both are solved per sample by Holters and Zoelzer's generalised DK method: the circuit's state
/// update is linear, its nonlinear elements (op amps as tanh, the diodes as Shockley's equation)
/// are found by Newton's method from the last sample's solution, and when Newton fails to converge
/// the input is walked there from the last converged one (homotopy).
namespace va {

double tanhLevien(double x);   ///< va-filter's cheap tanh (max error about 0.0002)

/// @brief The part of va-filter's DKSolver the fast models use.
template <int nN, int nP, int pLen>
struct Solver {
    double z[nN] = {}, lastZ[nN] = {}, lastP[nP] = {}, pFull[pLen] = {}, residue[nN] = {};
    double resMaxAbs = 0.0;
    void setOrigin(const double* p, const double* zz)
    {
        for (int i = 0; i < nP; ++i) lastP[i] = p[i];
        for (int i = 0; i < nN; ++i) lastZ[i] = zz[i];
    }
};

/// @brief The parameters both models read: va-filter's FilterParams (g, zeta, res, drive, mode).
struct Params {
    float g = 0.0f;       ///< tan(pi * cutoff / rate), at the oversampled rate
    float zeta = 0.0f;    ///< the SVF's damping: 5 - 4.9 * res
    float res = 0.5f;     ///< 0..1
    float drive = 1.0f;   ///< 1 .. 15.849 (0 .. 24 dB)
    int mode = 0;         ///< the SVF's: LP, HP, BP1, NOTCH, BP2
    void update(float cutoff, float resonance, float rate)
    {
        g = static_cast<float>(std::tan(3.14159265358979 * cutoff / rate));
        res = resonance;
        zeta = 5.0f - 4.9f * resonance;
    }
};

class SallenKey {
public:
    explicit SallenKey(const Params& p) : params(&p) { update(); reset(); }
    void update();
    void reset();
    float tick(float input);

private:
    void homotopy(const double* p);
    void contributions(const double* p);
    void solveLinear(const double* b, double* x) const;
    void evaluate(const double* z);

    const Params* params;   ///< the cell's, shared by both channels (a pointer: the model can be copied)
    float s[2] = {};
    float eq1 = 0.0f, b0 = 0.0f, c02 = 0.0f, c10 = 0.0f, c12 = 0.0f, fy00 = 0.0f;
    double fq20 = 0.0, fq22 = 0.0, fq30 = 0.0, fq40 = 0.25, fq42 = 0.0, fq50 = -1.25, fq52 = 0.0;
    double jq[6] = {0.0, -1.0, 0.0, -1.0, 0.0, 1.0};
    Solver<3, 2, 6> solver;
};

class Svf {
public:
    explicit Svf(const Params& p) : params(&p) { update(); reset(); }
    void update();
    void reset();
    float tick(float input);

private:
    void homotopy(const double* p);
    void contributions(const double* p);
    void solveLinear(const double* b, double* x) const;
    void evaluate(const double* z);
    float output(float input, float k) const;

    const Params* params;   ///< the cell's, shared by both channels (a pointer: the model can be copied)
    float vout[3] = {}, s[2] = {};
    double c1 = 0.0, c2 = 0.0;
    double jq[8] = {0.0, -1.0, 0.0, -1.0, 0.0, -1.0, 0.0, -1.0};
    Solver<4, 3, 8> solver;
};

/// @brief va-filter's half-band filter (musicdsp's polyphase IIR, order 8, steep: 2 x 4 allpasses on z^-2).
class Halfband {
public:
    Halfband();
    float process(float input);
    void reset();

private:
    struct Allpass {
        float a = 0.0f, x0 = 0.0f, x1 = 0.0f, x2 = 0.0f, y0 = 0.0f, y1 = 0.0f, y2 = 0.0f;
        float process(float input);
    };
    Allpass a[4], b[4];
    float oldOut = 0.0f;
};

/// @brief va-filter's DC filter (Lyons), before the oversampling.
struct DcFilter {
    float y0 = 0.0f, x0 = 0.0f;
    static constexpr float alpha = 0.9999f;
    float process(float input)
    {
        const float y = input - x0 + alpha * y0;
        x0 = input, y0 = y;
        return y;
    }
};

}  // namespace va
