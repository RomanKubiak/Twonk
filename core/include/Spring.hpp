#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// @file Spring.hpp
/// @brief A spring reverb tank: four springs, each a delay loop through a chain of allpasses
///        that disperses it - the chirp, the "boing" every hit comes back with.
///
/// After Välimäki, Parker & Abel, "Parametric spring reverberation effect" (JAES 2010), and
/// the structure of ÆLAPSE's springs (github.com/smiarx/aelapse) - written here from those
/// ideas, not from that code:
///  - The input, mono, through DAMP's low-pass (10th-order Chebyshev I) and decimated: a
///    spring passes little above a few kHz, so the loop runs at the rate that band needs,
///    down to an eighth. The dispersion lives in that band: one first-order allpass at the
///    low rate is a "stretched" allpass at the high one, its delay peaking at the top of the
///    band, as a spring's low-frequency chirp does.
///  - Four springs in one 4-wide vector (a NEON register on the Pi): each a modulated
///    delay (cubic, LENGTH, spread by SCATTER, wandered by CHAOS), mixed into the others
///    by a 4x4 Householder reflection, soft-clipped (DRIVE), DC-blocked, damped (one pole,
///    so highs die first) and dispersed by 160 / rate-divider allpasses (SHAPE: how much and
///    which way the chirp goes). Each pass loses what DECAY's RT60 asks for.
///  - Out: the springs to stereo (WIDTH), a tilt (TONE), and back up to the full rate
///    through the same low-pass.
///  - SHAKE: rising past half way kicks the tank, as knocking a real one does.
///
/// About 300 KB a unit, made the first time a slot is given one. The cost falls with DAMP:
/// at the default (4.5 kHz, a quarter rate) about a percent of a Pi 4 core.
namespace spring {

/// @brief The panel, each 0..1 (the slot's values).
enum Param { length, decay, damp, shape, scatter, chaos, tone, width, drive, predelay, mix, shake, paramCount };

float lengthSeconds(float v);    ///< 20 .. 200 ms
float decaySeconds(float v);     ///< RT60, 0.3 .. 10 s
float dampHz(float v);           ///< 500 Hz .. 12 kHz
float shapeCoefficient(float v); ///< the allpasses' coefficient, -0.75 .. +0.75 (0 at half way: no chirp)
float driveDb(float v);          ///< -6 .. +24 dB into the springs
float predelaySeconds(float v);  ///< 0 .. 200 ms

class Tank {
public:
    typedef float f4 __attribute__((vector_size(16)));   ///< the four springs, one lane each
    static constexpr int maxSections = 160;
    static constexpr int maxDivider = 8;

    /// @brief Allocate for @p rate. Not on the audio thread.
    void prepare(float rate);
    void reset();   ///< @brief Silence. Audio thread.
    /// @brief Add the reverb to a stereo block, in place, with the slot's values.
    void process(float* left, float* right, unsigned int frames, const float* values);
    int divider() const { return div; }   ///< @brief The loop's rate divider now (for the bench).

private:
    /// @brief A biquad in double: DAMP's low-pass can sit at 1 % of the rate.
    struct Section {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };
    struct State {
        double z1 = 0, z2 = 0;
    };
    static constexpr int lpSections = 5;
    void design(float hz);   ///< the low-pass's sections, @p hz at the full rate
    double lowpass(std::array<State, lpSections>& st, double x) const;

    float rate = 48000.0f;
    int div = 4;                       ///< the loop's rate divider
    int phase = 0;                     ///< where the full rate is in the divider's count
    float designedHz = -1.0f;
    std::array<Section, lpSections> lp{};
    std::array<State, lpSections> down{}, upL{}, upR{};
    // the loop, at rate / div
    std::vector<f4> line;              ///< the springs' delays, interleaved
    unsigned int lineMask = 0, linePos = 0;
    std::vector<float> pre;            ///< PREDELAY, mono
    unsigned int preMask = 0, prePos = 0;
    std::array<f4, maxSections> ap{};  ///< the allpasses' states
    f4 dcX{}, dcY{}, damped{};
    f4 lengthNow{};                    ///< each spring's delay in loop samples, smoothed
    f4 coefNow{};                      ///< the allpasses' coefficient, smoothed
    bool primed = false;               ///< lengthNow and coefNow are set
    // CHAOS: smoothed noise per spring
    f4 wander{}, wanderTarget{};
    int wanderCount = 0;
    std::uint32_t seed = 0x2545F491u;
    // out
    float toneL = 0.0f, toneR = 0.0f;
    // SHAKE
    bool shakeArmed = true;
    float shakeEnv = 0.0f;
};

}  // namespace spring
