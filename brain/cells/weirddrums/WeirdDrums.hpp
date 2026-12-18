#pragma once

#include <atomic>
#include <cstdint>

/// @file WeirdDrums.hpp
/// @brief WeirdDrums' drum voice, ported from dfilaretti/WeirdDrums (MIT, see LICENSE).
///
/// One hit is two sections mixed and then driven:
/// - an oscillator (sine, saw or square) whose pitch is swept by an envelope and wobbled by an LFO,
///   under its own attack-decay envelope;
/// - white noise through a low, band or high pass, under an attack-decay envelope of its own;
/// mixed by MIX, through `tanh` with a pre-gain, and out at LEVEL.
///
/// It is a **port, not a copy**. Upstream is a JUCE plugin and its DSP is built out of
/// `juce::dsp::ProcessorChain`, `AudioBlock`, `Oscillator`, `Gain`, `WaveShaper` and
/// `StateVariableFilter`, with `juce::Synthesiser` around it, and the brain has no JUCE at all - so
/// none of it could be vendored the way cells/geonkick/upstream was. What is reproduced here is the
/// signal path, the parameter ranges and the envelope's own arithmetic; the JUCE primitives are
/// written out directly. Two knowing differences from upstream are marked in the implementation.
class WeirdDrums {
public:
    /// @brief The sixteen controls, in the order upstream's SynthVoice takes them.
    enum Control : int {
        oscAttack = 0,     ///< 0.0001 .. 1 s
        oscDecay,          ///< 0.0001 .. 2 s
        oscFreq,           ///< 20 .. 20000 Hz
        oscWave,           ///< sine, saw, square
        pitchEnvAmount,    ///< 0 .. 1; sweeps up to 1000 Hz above the note
        pitchEnvRate,      ///< 0.001 .. 1 s
        pitchLfoAmount,    ///< 0 .. 1
        pitchLfoRate,      ///< 0.1 .. 80 Hz
        filterType,        ///< low, band, high
        filterCutoff,      ///< 20 .. 18000 Hz
        filterResonance,   ///< 1 .. 5
        noiseAttack,       ///< 0.0001 .. 1 s
        noiseDecay,        ///< 0.0001 .. 2 s
        mix,               ///< 0: all oscillator, 1: all noise
        distort,           ///< pre-gain into tanh, dB
        level,             ///< output, dB
        controlCount,
    };

    /// @brief The oscillator's shapes (values of @ref oscWave).
    enum Wave : int { sine = 0, saw, square };
    /// @brief The noise filter's shapes (values of @ref filterType).
    enum Filter : int { lowPass = 0, bandPass, highPass };

    /// @brief What a control is, as the core needs it to host this as a cell (@ref SynthCell).
    struct Spec {
        const char* key;    ///< stable name, for saving and for binding
        const char* name;   ///< short name for the screen
        int positions;      ///< 0 for a knob, otherwise how many places a switch has
        float def;          ///< where it starts, as a panel value in 0 to 1
    };

    /// @brief The description of control @p c; out of range gives the first.
    static const Spec& spec(int c);

    void prepare(unsigned int sampleRate);

    /// @brief Sets control @p index from a panel value in 0 to 1, mapped to the range above.
    void set(int index, float value);

    void noteOn(std::uint8_t note, std::uint8_t velocity);
    void noteOff(std::uint8_t note);
    void allNotesOff();

    /// @brief Fills @p left and @p right; false when the hit has played out.
    bool render(float* left, float* right, unsigned int frames);

    /// @brief WeirdDrums does not follow the beat: a hit is a hit.
    void setTransport(double, double, bool) {}

    bool gateShown() const { return voiceOn; }

    /// @brief It has no sequencer of its own; the brain's steps play it.
    void sqReset() {}
    void sqAdvance() {}
    void sqJump(int) {}
    int sqStepShown() const { return 0; }
    bool sqHaltedShown() const { return false; }

    /// @brief POWER, which the cell runtime drives.
    std::atomic<bool> on{true};

private:
    /// @brief Upstream's own attack-decay envelope, arithmetic and all (Source/Envelope.h).
    ///
    /// It climbs and falls by a fixed multiplier a sample, from @ref floorValue to 1 and back, and a
    /// note let go of is faded by a tail that itself decays. The multiplier is upstream's:
    /// `1 + (log(end) - log(start)) / length`, which is the first two terms of the exponential the
    /// name suggests rather than the exponential itself. It is kept because it is the curve the
    /// instrument actually has, and a true exponential would not sound the same.
    class Envelope {
    public:
        void setSampleRate(double rate) { sr = rate > 0.0 ? rate : 44100.0; recalculate(); }
        void setTimes(float attackSeconds, float decaySeconds);
        void noteOn();
        void noteOff();
        void reset();
        bool active() const { return state != idle; }
        double next();

    private:
        void recalculate();

        enum State { idle, attacking, decaying, tailingOff };
        static constexpr double floorValue = 0.0001;

        double sr = 44100.0;
        float attackSeconds = 0.1f, decaySeconds = 0.1f;
        std::size_t attackSamples = 0, decaySamples = 0, at = 0;
        double attackStep = 0.0, decayStep = 0.0;
        double value = floorValue, tail = 0.0;
        State state = idle;
    };

    /// @brief A two-pole state variable filter: one output each for low, band and high.
    class StateVariable {
    public:
        void setSampleRate(double rate) { sr = rate > 0.0 ? rate : 44100.0; }
        void set(float cutoffHz, float resonance);
        void reset() { low = band = 0.0f; }
        float process(float in, int type);

    private:
        double sr = 44100.0;
        float g = 0.1f, damping = 1.0f;
        float low = 0.0f, band = 0.0f;
    };

    void updateModulation();

    float controls[controlCount] = {};
    double rate = 44100.0;

    Envelope ampEnvelope, noiseEnvelope, pitchEnvelope;
    StateVariable noiseFilter;

    double oscPhase = 0.0, lfoPhase = 0.0;
    std::uint32_t noiseSeed = 0x9E3779B9u;
    float velocity = 1.0f;
    int note = -1;
    bool voiceOn = false;
};
