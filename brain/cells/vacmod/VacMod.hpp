#pragma once

#include <array>

/// @file VacMod.hpp
/// @brief The vacmod board (../vacmod, gen_vacmod.py) as a circuit simulation: the vacuum-tube
///        ring modulator, run in real time by the vacmod cell (main.cpp beside it).
///
/// Stage by stage, each solved every sample at twice the rate (Newton, warm-started):
///  - V1A, a 6N2P common-cathode stage: 68k plate load from BPLUS_A, 1k cathode bypassed by
///    22u (a slow state), 68k grid stopper with grid current, fed from the MOD_SUM node: the
///    source (the track, or the internal oscillator through RV7) and the feedback through R40,
///    with R9 to ground.
///  - V1B, the cathodyne: 47k plate, 1k + 47k cathode, its grid on C14 / R13 returned to the
///    tap; plate and cathode out through C15 / C16 into 470k as MOD_N and MOD_P.
///  - V2, a 6N1P long-tailed pair: 47k plate loads from BPLUS, RV2 (500R) balancing the
///    cathodes, the tail set by Q1 (MPSA42, Ebers-Moll Vbe, 470R emitter, 220k / 11k bias) whose
///    base the carrier drives through R20 - the product of carrier and modulator appears
///    across the plates. Its two triodes differ by 3 % in perveance, as real ones do, so the
///    BALANCE trim has a null to find.
///  - U3A, the difference amplifier (gain 0.214) through C19 / C20, clipping at the TL072's
///    swing on 15 V single supply; U3B inverting by 2.2 into the clipper.
///  - The feedback: 10k into the antiparallel diodes J7 chooses (1N4148, BAT41, or none), RV4
///    (1M log) as a divider with its source resistance, and 470k back to MOD_SUM. One sample
///    of delay closes the loop.
///  - B+: 150 V through R5 / C10 (BPLUS, the V2 plates) and R6 / C11 (BPLUS_A, V1): it sags
///    with the current drawn. The neon's ~0.27 mA is a load too.
///  - The Atari Punk Console (U5, NE556): an astable (R44 + RV5, R41, C30) triggering a
///    monostable (R45 + RV6, C33) - the stepped divisions when the pulse outlasts the period -
///    with its edges band-limited (polyBLEP), C34 / R42 / R43 / RV7 to the source switch, and
///    hard sync (U6, Q3) emptying C30 on each rising edge of the carrier.
///
/// The tubes are Koren models: Ip = E1^ex / kg1, E1 = Vpk / kp * ln(1 + exp(kp (1/mu + Vgk /
/// sqrt(kvb + Vpk^2)))). The 6N2P takes the 12AX7's published shape (ex 1.4, kp 600, kvb 300)
/// with its own mu (97.5) and kg1 fitted to its datasheet point (250 V, -1.5 V, 1.8 mA); the
/// 6N1P mu 35, and kg1 fitted to 250 V, -4.5 V, 7.5 mA. Grid current: 0.4 mA/V^1.5 above 0.
namespace vacmod {

/// @brief A Koren triode.
struct Triode {
    float mu, ex, kg1, kp, kvb;
    float invMu, invKp, invKg1;   ///< kept, so the model divides by none of them
    constexpr Triode(float mu, float ex, float kg1, float kp, float kvb)
        : mu(mu), ex(ex), kg1(kg1), kp(kp), kvb(kvb), invMu(1.0f / mu), invKp(1.0f / kp), invKg1(1.0f / kg1) {}
};
inline constexpr Triode tube6N2P{97.5f, 1.4f, 600.0f, 600.0f, 300.0f};
inline constexpr Triode tube6N1P{35.0f, 1.4f, 520.0f, 300.0f, 300.0f};

/// @brief Plate current, and its slopes against Vgk (g) and Vpk (p).
void koren(const Triode& t, float vgk, float vpk, float& ip, float& g, float& p);

/// @brief Tabulate the tubes and Q1 (about 1 MB, once for every board): the solves then look
///        up instead of evaluating. Control thread - Slot::setType calls it before the audio
///        thread can need it; prepare() does too, for a board made anywhere else.
void prepareTables();

/// @brief The board's panel, as the insert's values set it.
struct Settings {
    /// @brief What goes to the MOD jack, and what drives the carrier: the track, the oscillator
    ///        (free or synced), another track (read through @ref Circuit::process's @p mod) - and,
    ///        in the last two, the track itself as the carrier instead of the sine.
    enum Source { input, apc, apcSync, track, trackTimesInput, apcTimesInput, sourceCount };
    enum Clip { clean, silicon, schottky };
    int source = input;          ///< J12 (and J13): the track, or the oscillator, free or synced to the carrier
    int clip = silicon;          ///< J7
    float drive = 0.4f;          ///< the track's level at the MOD jack (1 mV .. 1 V for full scale), or RV7 for the oscillator
    float carrierHz = 417.0f;    ///< the carrier (a sine at the CAR jack)
    float carrierLevel = 0.7f;   ///< RV1, 0..1
    float balance = 0.5f;        ///< RV2's wiper, 0..1
    float feedback = 0.0f;       ///< RV4, 0..1
    float apcPitch = 0.5f;       ///< RV5, 0..1
    float apcPulse = 0.3f;       ///< RV6, 0..1
    float outputDb = 0.0f;       ///< RV3 and the line out, as a gain
    float apcHzPlayed = 0.0f;    ///< > 0: the oscillator's astable at this rate (a MIDI note), not RV5's
    float apcGate = 1.0f;        ///< the oscillator's level, 0 silent (no note held), smoothed
    bool carrierInput = false;   ///< the track (@p in) is the carrier instead of the sine, whatever the source
    /// @brief The oscillator is the modulator.
    bool usesApc() const { return source == apc || source == apcSync || source == apcTimesInput; }
    /// @brief Another track is the modulator.
    bool usesTrack() const { return source == track || source == trackTimesInput; }
    /// @brief The track itself is the carrier (the sine is not used).
    bool trackCarrier() const { return carrierInput || source == trackTimesInput || source == apcTimesInput; }
};

/// @brief Volts at the MOD jack for a full-scale track at @p drive.
float driveVolts(float drive);
/// @brief The oscillator's astable rate (Hz) and pulse length (s) at RV5 / RV6 settings.
float apcHz(float pitch);
float apcPulseSeconds(float pulse);

/// @brief The board's DC state.
struct Bias {
    float bplus, bplusA, v1aGrid, v1aPlate, v1aCathode, v1bPlate, v1bCathode, v2PlateA, v2PlateB, tail, tailCurrent;
};

/// @brief One board. Mono: the insert feeds it the channels' sum.
class Circuit {
public:
    /// @brief Ready it for @p sampleRate: the filters, and the DC operating point. Any thread
    ///        (the audio thread when a slot turns into one: no allocation).
    void prepare(float sampleRate);
    /// @brief @p frames of @p in to @p out (may be the same buffer); @p mod is the other track,
    ///        for the sources that take one (silence when null).
    void process(const float* in, float* out, unsigned int frames, const Settings& s, const float* mod = nullptr);
    Bias bias() const;

private:
    struct HighPass {   ///< a one-pole high-pass, x - lowpass(x)
        float a = 0.0f, lp = 0.0f;
        void set(float hz, float rate);
        float run(float x)
        {
            lp += a * (x - lp);
            return x - lp;
        }
    };
    float step(float in, float modIn, const Settings& s);   ///< one sample at the oversampled rate
    /// @brief The 2x upsampler's state for one input (the track, or the other track).
    struct Up {
        std::array<float, 32> history{};
        int pos = 0;
    };
    void upsample(Up& u, float x, float& even, float& odd) const;
    Up upMod;
    float gateNow = 1.0f;
    float apcStep(bool syncEdge, const Settings& s);
    void solveDc(float balance);

    float rate = 96000.0f, dt = 1.0f / 96000.0f;
    // the slow states
    float bplus = 150.0f, bplusA = 150.0f, v1aK = 1.0f;
    // the Newton solves' last answers (warm starts)
    float v1aG = 0.0f, v1aP = 80.0f, v1bI = 1e-3f, ltpT = 2.0f, ltpIa = 5e-4f, qIe = 1e-3f, diodeV = 0.0f;
    float lastI1a = 0.0f, lastI1b = 0.0f, lastIa = 0.0f, lastIb = 0.0f;
    // coupling capacitors
    HighPass c15, c16, c19, c20, c34;
    float c14v = 0.0f;   ///< what C14 holds: V1A's plate less V1B's grid
    float lastOut = 0.0f;   ///< U3A, for the feedback
    // the carrier
    double carrierPhase = 0.0;
    float lastCarrier = 0.0f;
    // the APC
    float apcCap = 4.0f, apcPending = 0.0f, apcOut = 0.0f;
    bool apcCharging = true, monoHigh = false;
    float monoLeft = 0.0f;
    // 2x oversampling: a half-band FIR each way, polyphase (its zero taps skipped)
    static constexpr int taps = 31, half = (taps + 1) / 2;
    std::array<float, taps> fir{};
    std::array<float, 2 * half> upHistory{};       ///< the input, twice over so a window is contiguous
    std::array<float, 2 * taps> downHistory{};
    int upPos = 0, downPos = 0;
    Bias dc{};
};

}  // namespace vacmod
