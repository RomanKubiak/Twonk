#pragma once

#include "cell/AcousticDrums.hpp"
#include "cell/Drum.hpp"

#include <cstdint>

/// @file AcousticDrum.hpp
/// @brief ACOUSTIC: the drums of a real kit, made of what was measured on recordings of it
///        (tools/acousticdrum/fit.py) and no recorded sample: sixty-four ringing modes and sixteen
///        bands of noise a drum, at three strengths of hit, blended by how hard it is struck.
///
/// A mode is a point turning on a circle that shrinks (a rotation and a decay a sample), so its
/// pitch can fall without its level moving and single precision is enough at 40 Hz. The noise bands
/// are the same thing twice over, fed white noise. Four of either are computed at once.
class AcousticDrum {
public:
    /// The controls. "0.5: as recorded" ones leave the measured drum alone at half way.
    enum Control : int {
        drum = 0,     ///< 0 .. 12 (acoustic::drums)
        hardness,     ///< 0 .. 1: felt to wood, how bright the stroke; 0.5: as recorded
        position,     ///< 0 .. 1: the centre (the lowest mode) to the rim (the others); 0.5: as recorded
        stroke,       ///< 0 .. 1: the noise of the stroke itself; 0.5: as recorded
        bend,         ///< 0 .. 1: how far the pitch falls after a hit; 0.5: as recorded
        tune,         ///< -24 .. 24 semitones
        size,         ///< 0 .. 1: an octave up and short to an octave down and long; 0.5: as recorded
        shell,        ///< 0 .. 1: the modes' level; 0.5: as recorded
        decay,        ///< 0 .. 1: the modes' ringing, a quarter to four times; 0.5: as recorded
        damp,         ///< 0 .. 1: cloth on the head: all of it shorter, the high modes most
        wires,        ///< 0 .. 1: the lasting noise, the snare's wires or the cymbal's wash; 0.5: as recorded
        wiresDecay,   ///< 0 .. 1: its decay, a quarter to four times; 0.5: as recorded
        rattle,       ///< 0 .. 1: more wires, buzzing for as long as the head moves
        human,        ///< 0 .. 1: no two hits alike
        width,        ///< 0 .. 1: mono to wide
        drive,        ///< 0 .. 1
        level,        ///< 0 .. 1
        controlCount,
    };

    AcousticDrum();
    void prepare(unsigned int sampleRate);
    void set(int index, float value);
    void block(double /*tempo*/, bool /*hits*/) {}
    static constexpr bool gateWithHit = false;

    void hit(const cell::DrumHit& h);
    void release() {}   ///< a drum rings on
    void silence();
    /// @brief Fills @p left and @p right; false once it has rung out.
    bool render(float* left, float* right, unsigned int frames);

    static constexpr float defaults[controlCount] = {1.0f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.5f, 0.5f, 0.5f, 0.0f,
                                                     0.5f, 0.5f, 0.0f, 0.3f, 0.3f, 0.0f, 0.8f};

private:
    typedef float Four __attribute__((vector_size(16)));
    typedef std::uint32_t Bits __attribute__((vector_size(16)));
    typedef std::int32_t Ints __attribute__((vector_size(16)));
    static constexpr int modeGroups = acoustic::modeCount / 4, bandGroups = acoustic::bandCount / 4;
    static constexpr int stretch = 16;   ///< samples computed at a time, the pitch and the noise's levels steady over it

    void turnModes(double factor);
    float dice();   ///< -1 .. 1

    float c[controlCount];
    double rate = 48000.0;
    int struck = -1;                          ///< the drum ringing

    // the modes, as they were struck
    float frequency[acoustic::modeCount] = {}, shrink[acoustic::modeCount] = {};
    Four x[modeGroups] = {}, y[modeGroups] = {};                    ///< where each point is
    Four turnCos[modeGroups] = {}, turnSin[modeGroups] = {};        ///< its turn and decay a sample
    Four modeLeft[modeGroups] = {}, modeRight[modeGroups] = {};
    bool still[modeGroups] = {};
    double fall = 0.0, fallBy = 1.0;                                ///< the pitch's bend now, and what is left of it after a stretch

    // the noise: two rotations in a row a band
    Four ax[bandGroups] = {}, ay[bandGroups] = {}, bx[bandGroups] = {}, by[bandGroups] = {};
    Four bandCos[bandGroups] = {}, bandSin[bandGroups] = {};
    Bits seeds[bandGroups] = {};
    float quickPower[acoustic::bandCount] = {}, slowPower[acoustic::bandCount] = {};
    float quickFall[acoustic::bandCount] = {}, slowFall[acoustic::bandCount] = {};
    float bandGain[acoustic::bandCount] = {}, bandLevel[acoustic::bandCount] = {};   ///< to unit RMS; the level now
    float rattles[acoustic::bandCount] = {};
    float moving = 0.0f;                      ///< how much the head moves, RMS

    std::uint32_t seed = 0x2545F491u;
    unsigned int quiet = 0;
    bool ringing = false;
};
