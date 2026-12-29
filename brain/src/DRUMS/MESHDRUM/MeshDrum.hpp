#pragma once

#include "cell/Drum.hpp"
#include "cell/MeshBodies.hpp"

#include <array>
#include <cstdint>
#include <vector>

/// @file MeshDrum.hpp
/// @brief MESH: a physically modelled percussion voice. An exciter (a stick, a mallet, a hand, a
///        brush, a bow) drives a body - sixteen resonant modes at the ratios of a membrane, a tom,
///        a bar, a plate, a bell... - and an 8 x 8 waveguide mesh whose rim filters its waves and
///        bends them through a nonlinear allpass; each can feed the other.
///
/// The techniques are the published ones: banded resonators for the modes (Essl and Cook), the
/// rectilinear waveguide mesh (Van Duyne and Smith), the passive nonlinear allpass for the
/// shimmer that spreads through a gong or a cymbal (Pierce and Van Duyne; Smith and Michon), the
/// bow's friction as STK's table, and a head's tension that falls as it rings. The idea of the
/// whole - modes and a mesh, coupled, struck or bowed - is sozbtn's physical-modelling-percussion-
/// instrument (SMC 2018); none of its code is here (it carries no licence).
class MeshDrum {
public:
    enum Control : int {
        exciter = 0,   ///< 0 STICK, 1 MALLET, 2 HAND, 3 BRUSH, 4 BOW
        hardness,      ///< 0 .. 1: the strike's width, the brush's brightness
        position,      ///< 0 .. 1: the centre to the rim
        pressure,      ///< 0 .. 1: the bow's
        attack,        ///< seconds: the bow's and the brush's swell
        body,          ///< 0 .. 7 (mesh::Body)
        freq,          ///< Hz: the lowest mode
        decay,         ///< seconds: the lowest mode's, to -60 dB
        damp,          ///< 0 .. 1: how much sooner the higher modes die
        spread,        ///< 0 .. 1: the modes squeezed together (0) or stretched apart (1), 0.5 as the body has them
        bend,          ///< 0 .. 1: the pitch a hard hit starts above, falling as it rings
        meshMix,       ///< 0 .. 1: the modes (0) against the mesh (1)
        meshSize,      ///< 0 .. 1: the mesh's segments, 1 to 16 samples: high and small to low and large
        meshDecay,     ///< seconds
        meshTone,      ///< Hz: its rim's lowpass
        nonlinear,     ///< 0 .. 1: its rim's allpass, bent by what passes
        toMesh,        ///< 0 .. 1: the modes driving the mesh
        toModes,       ///< 0 .. 1: the mesh driving the modes
        drive,         ///< 0 .. 1
        level,         ///< 0 .. 1
        tune,          ///< -24 .. 24 semitones
        controlCount,
    };
    enum Exciter : int { stick, mallet, hand, brush, bow, exciterCount };

    MeshDrum();
    void prepare(unsigned int sampleRate);
    void set(int index, float value);
    void block(double /*tempo*/, bool /*hits*/) {}
    static constexpr bool gateWithHit = false;   ///< a bow is held for the hit's gate

    void hit(const cell::DrumHit& h);
    void release();
    void silence();
    /// @brief Fills @p left and @p right; false once it has rung out.
    bool render(float* left, float* right, unsigned int frames);

    static constexpr float defaults[controlCount] = {0.0f, 0.55f, 0.3f, 0.5f, 0.05f, 1.0f, 110.0f, 0.7f, 0.45f, 0.5f,
                                                     0.15f, 0.25f, 0.45f, 0.6f, 6000.0f, 0.0f, 0.15f, 0.0f, 0.1f, 0.8f, 0.0f};

private:
    static constexpr int side = 8;                 ///< the mesh's junctions a side
    static constexpr int junctions = side * side;
    static constexpr int maxSegment = 16;          ///< samples a segment, at most
    static constexpr int ports = 4 * side;         ///< where the mesh meets its rim
    static constexpr int retune = 16;              ///< samples between the modes' new coefficients (their tension)

    struct Mode {
        double y1 = 0.0, y2 = 0.0;   ///< the resonator's last two outputs
        double b1 = 0.0, b2 = 0.0;   ///< its feedback
        double drive = 0.0;          ///< what a unit of force puts in (0: above the band)
        double ratio = 1.0, t60 = 1.0, weight = 1.0;
    };
    struct Rim {
        double low = 0.0;          ///< the lowpass's state
        double x1 = 0.0, y1 = 0.0; ///< the allpass's
    };

    void strikeModes();          ///< the hit's modes: ratios, decays, weights
    void tuneModes(double factor);
    double exciterSample();
    double meshStep(double in, double& right);
    double noise();

    float c[controlCount];
    double rate = 48000.0;

    // the hit, as it was struck
    Mode modes[mesh::modeCount];
    double f0 = 110.0, strength = 1.0, hard = 0.5, nonlinearNow = 0.0;
    int kind = stick;
    double age = 0.0;            ///< samples since the hit
    double width = 1.0;          ///< the strike's, in samples
    double brushLow = 0.0;       ///< the brush noise's lowpass
    double tension = 0.0;        ///< the bend still to fall (1 at the hit)
    double tensionFall = 1.0;    ///< its fall a sample
    int sinceRetune = 0;

    // the bow
    double bowLevel = 0.0, bowTarget = 0.0, bowRise = 0.0, bowFall = 0.0;
    double bowMinimum = 0.0, liftAt = 0.0;   ///< samples: the shortest bowing, when a lift waits until
    double lastModes = 0.0;

    // the mesh: what each junction sent towards each side (0 north, 1 east, 2 south, 3 west), the
    // last @ref segment samples of it, a plane of junctions a side and a sample
    std::vector<float> lines;    ///< [side][maxSegment][junction]
    alignas(16) float incoming[4][junctions] = {};
    alignas(16) float node[junctions] = {};
    Rim rims[ports];
    int rimJunction[ports] = {}, rimSide[ports] = {};
    int segment = 4, at = 0;
    int strikeAt = 0, pickLeft = 0, pickRight = 0;
    double rimLoss = 0.99, rimLow = 0.5;
    double lastMesh = 0.0;

    double dc[2] = {0.0, 0.0}, dcIn[2] = {0.0, 0.0};
    std::uint32_t dice = 0x9E3779B9u;
    unsigned int quiet = 0;     ///< samples it has been silent for
    bool ringing = false;
};
