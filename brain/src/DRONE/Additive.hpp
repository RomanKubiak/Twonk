#pragma once

#include <array>
#include <atomic>
#include <cstdint>

/// @file Additive.hpp
/// @brief PARTIALS: an additive synth - each voice a sum of up to 128 sine partials - shaped as a
///        spectrum (tilt, odd / even, stretch, comb, a formant), with a damping that lets the high
///        partials die first, an envelope that brightens the attack, a shimmer that moves each
///        partial on its own, and an outside hand on every partial's level (FEEDBACK: the VJ
///        loop's analysis, later).

/// @brief The DRONE page's third synth.
///
/// A partial n (1 the fundamental) sounds at n * f0 * sqrt(1 + B n^2) - B from STRETCH, the
/// stiff-string law, set so the 128th partial is displaced by up to +-1200 cents - and at the
/// level the spectrum gives it:
///
///   n^-tilt (0 flat .. 2 steep; ENV->BRIGHT lowers the tilt while the envelope is up)
///   x the odd or the even ones (ODD/EVEN, -1 only odd .. +1 only even)
///   x a comb (COMB: notches every 1 / COMB FREQ partials)
///   x a formant (a peak around FORMANT Hz - fixed in Hz, so it stays put as the notes move)
///   x the shimmer (a slow random walk of its own, SHIMMER deep at SHIMMER RATE)
///   x the outside level (FEEDBACK of the way to it)
///   x its damping (DAMP: partial n decays the faster the higher it is)
///
/// normalised to one loudness, under one ADSR; partials past 0.42 of the rate fade out by 0.49
/// (never alias). Odd and even partials pan apart by SPREAD. Eight voices, the oldest stolen.
/// The levels are worked out every 64 samples and ramped within them.
///
/// Settings and notes from any thread (notes through a small queue), rendered on the audio
/// thread; nothing allocates there.
class Additive {
public:
    /// Partials a voice, voices, and samples between two workings-out of the levels.
    static constexpr int maxPartials = 128, voiceCount = 8, block = 64;
    /// @brief The knobs, each 0..1; ODD/EVEN and STRETCH do nothing at 0.5.
    enum Knob : int {
        partials, tilt, oddEven, stretch, combFreq, comb, formant, formantDepth,
        damp, bright, attack, decay, sustain, release,
        shimmer, shimmerRate, vibrato, vibratoRate, spread, feedback, volume,
        knobCount
    };
    /// @brief A knob: its key in the parameters' ids, its name, its default (0..1).
    struct Spec { const char* key; const char* name; float def; };
    static const Spec& spec(int k);   ///< of knob @p k, clamped into the list

    Additive();
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and drop every voice. While the audio device is stopped.
    void prepare(unsigned int sampleRate);

    // --- settings, any thread -------------------------------------------------------------------
    /// @brief Knob @p k to @p v, 0..1; an unknown @p k is ignored.
    void set(int k, float v) { if (k >= 0 && k < knobCount) knobs[static_cast<std::size_t>(k)].store(v, std::memory_order_relaxed); }
    float get(int k) const { return knobs[static_cast<std::size_t>(k)].load(std::memory_order_relaxed); }   ///< @p k is not checked
    std::atomic<bool> on{false};   ///< off, it fades out and takes no notes
    /// @brief The outside level of partial @p n (0-based): 1 leaves it, 0 silences it (FEEDBACK
    ///        sets how far it counts). Any thread.
    void setExternal(int n, float level) { if (n >= 0 && n < maxPartials) external[static_cast<std::size_t>(n)].store(level, std::memory_order_relaxed); }

    // --- notes, one producer (MIDI, the screen's keys) --------------------------------------------
    /// @brief A MIDI note down (velocity 0: up), for the next block. Harder is louder and brighter.
    /// A full queue (128) drops the event.
    void noteOn(int note, int velocity);
    void noteOff(int note);   ///< it releases
    void allNotesOff();   ///< every voice releases

    // --- audio thread ---------------------------------------------------------------------------
    /// @brief Render a block (stereo). @return false when silent.
    bool render(float* left, float* right, unsigned int frames);

    // --- for the screen (and the C2) ------------------------------------------------------------
    /// @brief Partial @p n's level now, the loudest voice's, 0..1.
    float partialShown(int n) const { return shown[static_cast<std::size_t>(n)].load(std::memory_order_relaxed); }
    /// @brief The fundamental of the voice last started, Hz (0: none sounding).
    float fundamentalShown() const { return f0Shown.load(std::memory_order_relaxed); }
    int voicesSounding() const { return soundingShown.load(std::memory_order_relaxed); }   ///< releasing ones too
    int partialCount() const;   ///< as PARTIALS sets it, 8 .. 128

    // --- the VJ loop -------------------------------------------------------------------------------
    /// The partials the C2 draws (eyes/shaders/partials.frag) and the grabber reads back.
    static constexpr int videoPartials = 32;
    /// @brief Where partial @p n (1-based) sits on the spiral partials.frag draws: one turn an
    ///        octave clockwise from the top, 0.06 of the height out at the fundamental and 0.076
    ///        more an octave, turned on by @p turn (turns); @p x, @p y the frame's 0..1 (y down),
    ///        @p aspect its width over its height. The shader and the grabber's probes share it.
    static void videoSpot(int n, float aspect, float turn, float& x, float& y);

    // the knobs' meanings
    static float attackSeconds(float k);   ///< 1 ms .. 5 s
    static float decaySeconds(float k);   ///< 5 ms .. 10 s
    static float releaseSeconds(float k);   ///< 5 ms .. 10 s
    static float formantHz(float k) { return 150.0f * powHalf(k); }   ///< 150 Hz .. 6.8 kHz
    static float stretchCents(float k) { return (k - 0.5f) * 2400.0f; }   ///< the top partial's shift
    static float shimmerHz(float k);   ///< 0.05 .. 8 Hz
    static float vibratoHz(float k);   ///< 0.2 .. 10 Hz

private:
    static float powHalf(float k);   ///< 2^(k * 5.5): the formant's 150 Hz .. 6.8 kHz
    std::array<std::atomic<float>, knobCount> knobs;
    std::array<std::atomic<float>, maxPartials> external;
    float rate = 48000.0f;

    struct KeyEvent { std::uint8_t kind, note, velocity; };   ///< kind: 0 off, 1 on, 2 all off
    std::array<KeyEvent, 128> keys{};
    std::atomic<unsigned> keyHead{0}, keyTail{0};
    void push(KeyEvent e);

    enum Stage { idle, attackStage, decayStage, sustainStage, releaseStage };
    struct Voice {
        int note = -1;
        float velocity = 0.0f;
        bool gate = false;
        Stage stage = idle;
        float env = 0.0f;
        float age = 0.0f;                         ///< seconds since its note began
        std::uint64_t started = 0;                ///< for stealing the oldest
        // each partial a quadrature oscillator (cos, sin), turned by (rc, rs) a sample; four at a time
        alignas(16) std::array<float, maxPartials> c{}, s{}, rc{}, rs{};
        alignas(16) std::array<float, maxPartials> amp{};   ///< the level reached at the last block's end
        float tunedF0 = -1.0f;                    ///< the f0 (and stretch) rc / rs were worked out for
        float tunedStretch = -1.0f;
    };
    std::array<Voice, voiceCount> voices;
    std::uint64_t noteCounter = 0;
    void start(int note, int velocity);
    void stop(int note);

    // shared per block
    std::array<float, maxPartials> ratio{};       ///< n * sqrt(1 + B n^2)
    std::array<float, maxPartials> logN{};        ///< ln n
    alignas(16) std::array<float, maxPartials> panL{}, panR{};
    std::array<float, maxPartials> shim{}, shimTo{};   ///< the shimmer's walk, -1..1
    float shimClock = 0.0f;
    double vibPhase = 0.0;
    std::uint32_t seed = 0x2545F491u;
    float random();   ///< -1..1
    float levelSmooth = 0.0f;

    std::array<std::atomic<float>, maxPartials> shown{};
    std::atomic<float> f0Shown{0.0f};
    std::atomic<int> soundingShown{0};
};
