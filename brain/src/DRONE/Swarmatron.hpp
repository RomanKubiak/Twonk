#pragma once

#include <array>
#include <atomic>
#include <cstdint>

/// @file Swarmatron.hpp
/// @brief A drone synth after the Dewanatron Swarmatron: eight oscillators tuned to one note, a
///        pitch ribbon to move them and a swarm ribbon to spread them into a chord, through a
///        driven resonant filter and one envelope.

/// @brief The SWARM drone (the DRONE page's second synth).
///
/// As the Swarmatron's Operator's Guide has it (swarmatron_manual.pdf):
///
/// - Eight voices, each a slightly different pitch (its TUNING TRIM), sounding about one note -
///   the pitch ribbon's - or, spread by the swarm ribbon, a chord of equidistant pitches across
///   as much of the spectrum as the SWARM RANGE allows. The CLUSTER control replaces the ribbon's
///   spread with four presets: major thirds, fifths, major sixths, octaves. Each voice switches
///   on and off; they are saws or sines (WAVE).
/// - The pitch ribbon's left end is the PITCH FLOOR (down to about 1 Hz), its right end the
///   floor plus the PITCH RANGE (up to 10 octaves more). Pressing it triggers the envelope; the
///   pitch holds where it was pressed through the release.
/// - One ADSR: the volume and, by ENV (+/-), the filter's cutoff.
/// - A four-pole lowpass: FILTER FLOOR (its lowest cutoff), F/SW (the cutoff above the floor), Q,
///   DRIVE (into chaos at high Q), tracking the pitch when T is up by TRACK (+/-).
/// - X down crosses them: the swarm ribbon sets the cutoff and F/SW the spread, the envelope and
///   the tracking then moving the spread instead of the cutoff.
/// - A and B choose what triggers the envelope: the ribbon, the external trigger (here: the MIDI
///   notes on the DRONE destination's channel 2, which also set the pitch), either, or both.
///
/// Settings from any thread, rendered on the audio thread; nothing allocates there.
class Swarmatron {
public:
    static constexpr int voiceCount = 8;   ///< oscillators
    /// @brief The knobs, each 0..1 as turned (ENV and TRACK are +/-: 0.5 the middle).
    enum Knob : int {
        volume, trackAmount, cluster, swarmRange, filterFloor, resonance, filterSwarm, envAmount, drive,
        pitchFloor, attack, decay, sustain, release, pitchRange, knobCount
    };
    static const char* knobName(int k);  ///< its letter on the panel ("F/SW")
    static const char* knobKey(int k);   ///< the parameter's key ("drone.2.v.<key>")

    Swarmatron();
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start from silence. While the audio device is stopped.
    void prepare(unsigned int sampleRate);

    // --- settings, any thread ---------------------------------------------------------------
    /// @brief Knob @p k to @p v, 0..1; an unknown @p k is ignored.
    void setKnob(int k, float v) { if (k >= 0 && k < knobCount) knobs[static_cast<std::size_t>(k)].store(v, std::memory_order_relaxed); }
    float knob(int k) const { return knobs[static_cast<std::size_t>(k)].load(std::memory_order_relaxed); }   ///< @p k is not checked
    std::atomic<bool> on{false};   ///< the power key: off, it plays its release out
    std::atomic<bool> interrupt{false};          ///< I: the audio cut while it is held
    std::array<std::atomic<bool>, voiceCount> voiceOn;   ///< the voices' switches
    std::array<std::atomic<float>, voiceCount> trim;   ///< each voice's tuning trim, -1..1 (+-25 cents)
    std::atomic<bool> tracking{true};            ///< T
    std::atomic<bool> cross{false};              ///< X down
    /// What opens the envelope: A the ribbon or a note, B only both at once, A and B a note, neither the ribbon.
    std::atomic<bool> trigA{true}, trigB{false};
    std::atomic<bool> sine{false};               ///< the voices' wave: sines, else saws

    // --- the ribbons, from the screen ---------------------------------------------------------
    std::atomic<float> pitchRibbon{0.3f};        ///< where the pitch ribbon is (or was last) pressed, 0..1
    std::atomic<float> swarmRibbon{0.0f};        ///< the swarm ribbon, 0..1 (it stays where it was left)
    std::atomic<bool> pitchDown{false};          ///< a finger on the pitch ribbon: the gate
    /// @brief A MIDI note, on (@p velocity > 0) or off: the external trigger, and the pitch while it is the
    ///        last thing played. One thread only (the MIDI hub's).
    void noteEvent(int note, int velocity);

    // --- audio thread ------------------------------------------------------------------------
    /// @brief Render a block (mono, into both). @return false when silent.
    bool render(float* left, float* right, unsigned int frames);

    // --- for the screen ----------------------------------------------------------------------
    float levelShown() const { return envShown.load(std::memory_order_relaxed); }   ///< the envelope, 0..1
    float pitchShown() const { return centreShown.load(std::memory_order_relaxed); }    ///< Hz, the cluster's centre
    float spreadShown() const { return spreadSemis.load(std::memory_order_relaxed); }   ///< semitones between voices
    float cutoffShown() const { return cutoffHz.load(std::memory_order_relaxed); }   ///< Hz

    static float trimCents(float t) { return t * 25.0f; }   ///< a trim's -1..1 in cents, +-25

private:
    std::array<std::atomic<float>, knobCount> knobs;
    float rate = 48000.0f;
    std::array<double, voiceCount> phase{};
    std::array<float, voiceCount> drift{}, driftTo{};
    // the envelope
    enum Stage { idle, attackStage, decayStage, sustainStage, releaseStage };
    Stage stage = idle;
    float env = 0.0f;
    bool gateWas = false;
    // the filter: four one-pole stages and the feedback
    std::array<float, 4> st{};
    float ladderOut = 0.0f;                      ///< its output a sample ago (the feedback)
    float drivenSmooth = 1.0f, cutSmooth = 1000.0f, levelSmooth = 0.0f;
    // MIDI: the note held and whether it is the pitch
    std::array<int, 16> stack{};
    int depth = 0;
    std::atomic<int> midiNote{-1};
    std::atomic<bool> midiPitch{false};          ///< the last thing played was a note, not the ribbon
    bool ribbonWas = false;
    float heldCentre = 130.0f;
    std::uint32_t seed = 0x9E3779B9u;
    std::atomic<float> envShown{0.0f}, centreShown{0.0f}, spreadSemis{0.0f}, cutoffHz{1000.0f};
    float random();                              ///< -1..1
};
