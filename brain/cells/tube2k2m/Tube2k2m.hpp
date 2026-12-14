#pragma once

#include <cstdint>

/// @file Tube2k2m.hpp
/// @brief The 2K2M drum compressor (../../2k2m, 2k2m_fixed.net and FIXED.md) as a circuit
///        simulation: a variable-mu compressor on the Soviet 2K2M remote-cutoff pentode, run in
///        real time as the 2K2M cell (main.cpp) and, with its @ref k2m::Circuit constants, as a
///        bench to test the design on.
///
/// Stage by stage, every sample:
///  - T1 and V1, the gain cell: the audio at the grid rides on the control voltage (T1's
///    secondary returns to C_t). Single-ended (one V1 into R2, as the netlist), or push-pull
///    (two V1s on a centre-tapped T1 into a centre-tapped interstage), where the control
///    voltage moves both plates together and cancels.
///  - V2, the output stage: DRIVE (RV_DRV) from V1's plate through C2, biased by RB3 / RB4, its
///    screen at 75 V or 47 V (CLEAN / CRUNCH), into the series-fed output transformer T3.
///    Grid current above 0 V clips it through the pot's resistance and charges C2 (blocking).
///  - The sidechain: V1's output through 470k / 220k (rev 2, feedback), V1's grid node (rev 1),
///    or another track (EXT), through the SC high-pass into V3,
///    then C1, THRESHOLD (RV_THR) and T2 into the BAT46 full-wave rectifier. The rectifier
///    charges C_t through the source's resistance (V3's plate and the pot, seen through T2) plus
///    R_ATT and RV_ATT; C_t returns to the idle bias through R_REL and RV_REL.
///
/// The tube: the 2K2M's transconductance falls from 0.95 mA/V at -0.5 V to 0.025 mA/V at -10 V
/// (datasheet, qsl.net/sp7jkw/2k2m.htm). An exponential through both points fits that:
/// S = 0.95 mA/V * exp(0.383 (Vg + 0.5)), so Ia = 2.48 mA * exp(0.383 (Vg + 0.5)) with the
/// screen at 75 V, about 3.33 dB of gain per volt of bias. Another screen voltage scales a
/// pentode as Ia(Vg, Vg2) = s^1.5 Ia(Vg / s), s = Vg2 / 75. Above Ia the plate's knee: V1's
/// plate cannot fall below about 15 V. Positive grid: a diode of ~1.5k into the source.
namespace k2m {

/// @brief The design's values: the netlist's, and a few the bench can change to compare.
struct Circuit {
    float bplus = 150.0f;        ///< J4
    float r2 = 22000.0f;         ///< V1's plate load (each, push-pull: half of the interstage)
    float c2 = 0.1e-6f;          ///< V1 to the DRIVE pot
    float rDrive = 1.0e6f;       ///< RV_DRV
    float v2Bias = -1.36f;       ///< RB3 / RB4 from -15 V
    float t3Load = 10000.0f;     ///< T3's primary as V2's plate sees it (600 ohms reflected)
    float t3Ratio = 0.245f;      ///< T3's voltage ratio, 10k:600
    float t3LowHz = 25.0f;       ///< T3's low corner (its primary inductance)
    float scHpC[2] = {10e-9f, 3.3e-9f};   ///< C_HP, C_HP2
    float rHp = 220000.0f;       ///< R_HP (in parallel with R5, 1M, on INT)
    float r4 = 22000.0f;         ///< V3's plate load
    float rThr = 100000.0f;      ///< RV_THR
    float t2Half = 1.0f;         ///< T2: each secondary half's voltage over the primary's (1:1+1)
    float diodeDrop = 0.3f;      ///< BAT46 at a fraction of a mA
    float rAttMin = 1000.0f;     ///< R_ATT
    float rAtt = 50000.0f;       ///< RV_ATT, linear
    float ct = 1.0e-6f;          ///< C_t
    float rRelMin = 47000.0f;    ///< R_REL
    float rRel = 1.0e6f;         ///< RV_REL, log
    float biasMax = -2.6f;       ///< RV_BIAS's range from 0 V
    float inputGridR = 8000.0f;  ///< V1's grid source: R1 4k7 and T1 with RV_IN
    bool pushPull = false;       ///< two V1s, the control voltage common to both
    float mismatch = 1.04f;      ///< push-pull: the second V1's current over the first's (real pairs differ)
    /// @brief Where the sidechain listens: V1's grid node (the control voltage under the audio,
    ///        rev 1), T1's primary (the input, feed-forward), or V1's output (feedback: the
    ///        detector hears the gain it has already taken off, as the Fairchild's does).
    enum ScSource { scGrid, scInput, scOutput };
    int scSource = scGrid;
    float scOutputDivider = 0.32f;   ///< scOutput: V1's output down to V3's grid (470k over 220k)
    bool thresholdLog = true;        ///< RV_THR log (rev 1); linear, the knob's whole travel useful (rev 2)
};

/// @brief rev 1: 2k2m_fixed.net as drawn.
inline Circuit rev1() { return Circuit{}; }
/// @brief rev 2: what the bench argued for - V1 a push-pull pair (the control voltage cancels at
///        the interstage: thump from +3 dB over the signal to -30 dB), the sidechain from its
///        output through 470k / 220k (feedback: about 2:1, where rev 1's feed-forward detector
///        on the exponential tube over-compressed - more in, less out), T2 a 10k:10k
///        centre-tapped (each half 0.5: a quarter of the source's resistance, attack from 2 ms
///        where rev 1's could not go under 8), RV_THR linear.
inline Circuit rev2()
{
    Circuit c;
    c.pushPull = true;
    c.scSource = Circuit::scOutput;
    c.t2Half = 0.5f;
    c.thresholdLog = false;
    c.scHpC[0] = 5.6e-9f;   // with the divider's 150k ahead of R_HP: 86 Hz and 270 Hz again
    c.scHpC[1] = 1.8e-9f;
    return c;
}

/// @brief The panel.
struct Settings {
    float inputDb = 0.0f;        ///< the track into T1: 0 dB puts 1.0 at 1 V peak on V1's grid
    float threshold = 0.5f;      ///< RV_THR's rotation, 0..1 (log)
    float attack = 0.3f;         ///< RV_ATT's rotation, 0..1 (linear)
    float release = 0.4f;        ///< RV_REL's rotation, 0..1 (log)
    float drive = 0.5f;          ///< RV_DRV's rotation, 0..1 (log)
    int scHpf = 0;               ///< SW3: 0 C_HP (~90 Hz), 1 C_HP2 (~270 Hz)
    bool external = false;       ///< SW1: EXT, the sidechain from another track
    bool crunch = false;         ///< SW2: V2's screen at 47 V instead of 75 V
    float bias = 0.55f;          ///< RV_BIAS's rotation: 0 V .. biasMax
    float mix = 1.0f;            ///< the circuit against the dry track (not on the board)
    float outputDb = 0.0f;       ///< after the circuit (not on the board)
};

/// @brief The 2K2M's plate current (amps) at grid @p vg with the screen at 75 V * @p s.
float plateCurrent(float vg, float s = 1.0f);
/// @brief A log (audio) pot's resistance fraction at rotation @p x: 10 % at half way.
float logTaper(float x);

/// @brief One unit, stereo-linked: a signal path per channel, one sidechain for both (their
///        sum, or the external track).
class Unit {
public:
    explicit Unit(const Circuit& c = rev2()) : circuit(c) {}
    void prepare(float rate);   ///< @brief The sample rate; settles the circuit to idle.
    void reset();               ///< @brief Back to idle: C_t at the bias, the filters empty.
    /// @brief Process a stereo block in place. @p external: the EXT sidechain (mono, @p frames)
    ///        or null. @return the most gain reduction in the block, dB (from V1's slope).
    float process(float* left, float* right, unsigned int frames, const Settings& s, const float* external);
    float controlVoltage() const { return cv; }   ///< @brief C_t, volts (for the bench).
    float lastV2Grid() const { return v2GridPeak; } ///< @brief the most positive V2 grid in the last block
    Circuit circuit;

private:
    struct Path {   // one channel's audio
        float v1HpX = 0.0f, v1HpY = 0.0f;   ///< C2 and RV_DRV: the high-pass into V2 (V2's grid current charges it)
        float t3X = 0.0f, t3Y = 0.0f;       ///< T3's low corner (the DC it does not pass)
        float x1 = 0.0f;                    ///< V1's output, AC (C2 / RV_DRV's top), for a feedback sidechain
    };
    /// @brief One channel's sample: @p a volts at V1's grid. Returns V2's plate current's AC
    ///        through T3 as volts out; adds V1's grid current to @p gridCurrent.
    float stage(Path& p, float a, float drive, float driveR, float s2, float& gridCurrent);
    float rate = 48000.0f, dt = 1.0f / 48000.0f;
    float cv = -1.4f;                       ///< C_t
    float scHpX = 0.0f, scHpY = 0.0f;       ///< the SC high-pass (V3's grid current charges it)
    float c1X = 0.0f, c1Y = 0.0f;           ///< C1 into THRESHOLD
    float v2GridPeak = -100.0f;
    float biasNow = -1.4f;                  ///< the idle bias the last block ran at
    float screenNow = 1.0f;                 ///< V2's screen (over 75 V) the last block ran at
    Path paths[2];
};

}  // namespace k2m
