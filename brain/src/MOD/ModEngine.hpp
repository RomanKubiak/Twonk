#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

/// @file ModEngine.hpp
/// @brief The core's own modulation: LFOs and multi-stage envelopes, run on the audio thread.

/// @brief Four LFOs and four envelopes, computed sample by sample, and the routes that take them
///        to the effects' values.
///
/// They run with the audio, not with the screen, so an LFO can go up to audio rate and an
/// envelope lands on its sample. Each fills a block-long buffer every block; a route hands one
/// to an effect slot's value (fx::Slot::setMod), which takes it as its mean over the block or,
/// where it matters (the BBD's TIME), sample by sample.
///
/// Times can follow the transport: a synced LFO's phase is the transport's beat over its note
/// value, so it stays where the music is; a synced envelope stage lasts its note value at the
/// tempo, and an envelope can be started on the transport's divisions.
///
/// The settings are atomics, written by the control thread (App, from the "mod.*" parameters)
/// and read here; what the sources are now is published back for the screens.
class ModEngine {
public:
    static constexpr int lfoCount = 4;   ///< sources 0 ..
    static constexpr int envCount = 4;   ///< the sources after them
    static constexpr int sourceCount = lfoCount + envCount;   ///< LFO 1-4, then ENV 1-4
    static constexpr int maxStages = 8;   ///< an envelope's stages at most
    static constexpr int routeCount = 16;   ///< routes to effects' values
    static constexpr int maxFrames = 8192;   ///< the longest block; what is past it is not filled

    /// @brief An LFO's wave. SAMPLE & HOLD takes a new random value each cycle, SMOOTH RANDOM glides to it.
    enum Shape : int { sine, triangle, sawUp, sawDown, square, pulse, sampleHold, smoothRandom, shapeCount };
    static const char* shapeName(int shape);   ///< as the screen shows it; an index out of range is taken as the nearest one
    /// @brief How an envelope stage travels from where it starts to its level: @ref travel.
    enum Curve : int { bend, sCurve, step, hold, curveCount };
    static const char* curveName(int curve);   ///< as @ref shapeName
    /// @brief What starts an envelope.
    enum Trigger : int { manual, transportStart, sixteenth, eighth, beat, twoBeats, bar, twoBars, fourBars, triggerCount };
    static const char* triggerName(int trigger);   ///< as @ref shapeName
    /// @brief The note values a synced time can take, slowest first, and their beats.
    static constexpr int divisionCount = 18;
    static const char* divisionName(int division);   ///< "1/4", as @ref shapeName
    /// @brief How long note value @p division is, in quarter notes: 32 (8/1) .. 0.125 (1/32).
    static double divisionBeats(int division);

    /// @brief One LFO's settings.
    struct Lfo {
        std::atomic<int> shape{sine};   ///< a @ref Shape
        std::atomic<float> hz{1.0f};           ///< free rate, 0.01 Hz .. audio rate
        std::atomic<bool> sync{false};   ///< its cycle is a note value, locked to the beat; else free, in Hz
        std::atomic<int> division{8};          ///< synced: its cycle, a note value
        std::atomic<float> phase{0.0f};        ///< where its cycle starts, 0..1
        std::atomic<float> width{0.5f};        ///< PULSE's duty cycle
        std::atomic<bool> unipolar{false};     ///< 0..1 instead of -1..1
        std::atomic<bool> retrigger{true};     ///< back to its phase when the transport starts
    };
    /// @brief One stage of an envelope: where to, how long, along what curve.
    struct Stage {
        std::atomic<float> level{0.0f};        ///< where it goes, 0..1
        std::atomic<float> seconds{0.1f};      ///< how long, free
        std::atomic<int> division{14};         ///< how long, synced
        std::atomic<float> bendAmount{0.0f};   ///< BEND: -1 (fast then slow) .. 1 (slow then fast)
        std::atomic<int> curve{bend};   ///< a @ref Curve
    };
    /// @brief One envelope's settings: @ref stages stages, one after the other. No stage waits for a key.
    struct Env {
        std::atomic<int> stages{4};   ///< in use, 1..maxStages
        std::atomic<int> trigger{bar};   ///< a @ref Trigger
        std::atomic<bool> loop{false};   ///< after the last stage back to @ref loopFrom; else it ends there
        std::atomic<int> loopFrom{1};          ///< 0-based stage the loop goes back to
        std::atomic<bool> sync{false};         ///< the stages last note values
        std::atomic<unsigned> pressed{0};      ///< bumped by trigger(): a manual start
        std::array<Stage, maxStages> stage;   ///< only the first @ref stages count
    };
    /// @brief From a source to a value of an effect.
    struct Route {
        std::atomic<int> source{-1};           ///< 0..sourceCount-1, -1 off
        std::atomic<int> slot{-1};             ///< ChannelMixer slot, -1 none
        std::atomic<int> param{0};   ///< which of the effect's values
        std::atomic<float> depth{0.0f};        ///< -1..1 of the value's range
    };

    std::array<Lfo, lfoCount> lfo;   ///< their settings; any thread
    std::array<Env, envCount> env;   ///< their settings; any thread
    std::array<Route, routeCount> route;   ///< kept here for the mixer, which applies them

    ModEngine();
    void prepare(unsigned int sampleRate);   ///< @brief While the audio device is stopped.
    /// @brief Start envelope @p index now (its MANUAL trigger, or any time). Any thread.
    void trigger(int index) { if (index >= 0 && index < envCount) env[static_cast<std::size_t>(index)].pressed.fetch_add(1); }

    // --- audio thread -------------------------------------------------------------------------
    /// @brief Fill every source's buffer for a block of @p frames.
    /// @param beat the transport's beat at the block's first frame; @p beatsPerFrame its pace;
    ///        @p running whether it plays (stopped, synced times keep the tempo on their own).
    /// @param frames the block's length.
    /// @param beatsPerFrame beats the transport moves each frame.
    /// @param running the transport is playing.
    void process(unsigned int frames, double beat, double beatsPerFrame, bool running);
    /// @brief Source @p source's values for the block just processed.
    const float* buffer(int source) const { return buffers[static_cast<std::size_t>(source)].data(); }

    // --- any thread: what they are now, for the screens --------------------------------------
    /// @brief Source @p source at the end of the last block: an LFO -1..1 (0..1 unipolar), an envelope 0..1.
    float value(int source) const { return shown[static_cast<std::size_t>(source)].load(std::memory_order_relaxed); }
    /// @brief Where LFO @p index is in its cycle, 0..1.
    float lfoPhase(int index) const { return phaseShown[static_cast<std::size_t>(index)].load(std::memory_order_relaxed); }
    /// @brief Envelope @p index's stage now (-1 idle) and how far through it, 0..1.
    int envStage(int index) const { return stageShown[static_cast<std::size_t>(index)].load(std::memory_order_relaxed); }
    /// @brief How far envelope @p index is through its stage, 0..1; idle, where it was last.
    float envProgress(int index) const { return progressShown[static_cast<std::size_t>(index)].load(std::memory_order_relaxed); }

    /// @brief Where a stage of @p curve, @p bendAmount, is at @p x (0..1 of its time): 0..1 of its way.
    static float travel(int curve, float bendAmount, float x);

private:
    struct LfoState {
        double phase = 0.0;
        float held = 0.0f, from = 0.0f, to = 0.0f;   ///< S&H and the smooth random's ends
        std::uint32_t seed = 1;
    };
    struct EnvState {
        int stage = -1;                 ///< -1 idle
        double elapsed = 0.0;           ///< seconds into the stage
        float start = 0.0f;             ///< the level it started from
        float value = 0.0f;
        unsigned seenPressed = 0;
    };
    float lfoValue(int index, LfoState& s, double phase, bool wrapped) const;
    std::array<LfoState, lfoCount> lfoState;
    std::array<EnvState, envCount> envState;
    std::array<std::vector<float>, sourceCount> buffers;
    double ownBeat = 0.0;               ///< the beat, kept moving while the transport is stopped
    bool wasRunning = false;
    float rate = 48000.0f;
    std::array<std::atomic<float>, sourceCount> shown{};
    std::array<std::atomic<float>, lfoCount> phaseShown{};
    std::array<std::atomic<int>, envCount> stageShown{};
    std::array<std::atomic<float>, envCount> progressShown{};
};
