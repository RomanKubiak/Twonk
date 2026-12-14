#pragma once


#include <array>
#include <atomic>
#include <cstdint>

/// @file LevelMeter.hpp
/// @brief Level measurement that runs on the audio thread and is read from the control thread.

/// @brief Peak, RMS and VU of a stereo signal.
///
/// @ref process runs on the audio thread (no locks or allocation); @ref read is safe from any
/// thread. Peak falls at 20 dB per 1.7 s; RMS integrates over 300 ms and reads a full-scale sine
/// as -3 dB; VU has the standard 300 ms ballistics and reads a sine's peak level.
class LevelMeter {
public:
    /// @brief A snapshot of the meter. Levels are linear, 1.0 = full scale.
    struct Reading {
        std::array<float, 2> peak{};  ///< Falling peak, left and right.
        std::array<float, 2> rms{};   ///< RMS, left and right.
        float vu = 0.0f;              ///< VU level; 0 VU is 10^(-18/20) (-18 dBFS).
        std::uint32_t clips = 0;      ///< Counts blocks that reached full scale.
    };

    /// @brief Set the sample rate and clear the meter. Call while the audio callback is stopped.
    void setSampleRate(unsigned int rate);

    /// @brief Measure one block. Realtime.
    /// @param left   First left sample.
    /// @param right  First right sample (may equal @p left for mono).
    /// @param frames Frames in the block.
    /// @param stride Distance between a channel's samples (2 for interleaved stereo).
    void process(const float* left, const float* right, unsigned int frames, unsigned int stride);

    Reading read() const;  ///< @brief The current values.

private:
    std::array<std::atomic<float>, 2> peak{};  ///< Published falling peak.
    std::array<std::atomic<float>, 2> rms{};   ///< Published RMS.
    std::atomic<float> vu{0.0f};               ///< Published VU level.
    std::atomic<std::uint32_t> clips{0};       ///< Published clip count.
    std::array<float, 2> energy{};             ///< RMS integrator state (audio thread).
    float vuLevel = 0.0f;                      ///< VU filter output (audio thread).
    float vuSpeed = 0.0f;                      ///< VU filter velocity (audio thread).
    float rmsCoef = 0.0f;                      ///< Per-sample RMS integrator coefficient.
    float sampleRate = 48000.0f;               ///< Sample rate in Hz.
};

/// @brief EBU R128 / ITU BS.1770 loudness of a stereo signal.
///
/// K-weighting (the BS.1770 shelf and high-pass, run in float), mean square over 100 ms steps,
/// momentary over 400 ms, short-term over 3 s, and integrated with the absolute (-70 LUFS) and
/// relative (-10 LU) gates over a 0.1 LU histogram, so memory stays fixed however long it runs.
/// Nothing allocates after @ref configure.
class LoudnessMeter {
public:
    /// @brief A snapshot, in LUFS; below -200 means there is nothing to measure yet.
    struct Reading {
        float momentary = -999.0f;   ///< 400 ms window.
        float shortTerm = -999.0f;   ///< 3 s window.
        float integrated = -999.0f;  ///< Gated, since the last reset.
    };

    /// @brief Set the format and restart. Call while the audio callback is stopped.
    void configure(unsigned int rate, unsigned int channels);

    /// @brief Measure one block of interleaved samples. Realtime.
    void process(const float* interleaved, unsigned int frames);

    Reading read() const;  ///< @brief The current values (updated ten times a second).

    /// @brief Restart the integrated measurement. Any thread; the audio thread picks it up.
    void reset() { resetWanted.store(true, std::memory_order_release); }

private:
    static constexpr int maxChannels = 2;      ///< Channels measured (the first two).
    static constexpr int shortSteps = 30;      ///< 100 ms steps in the 3 s window.
    static constexpr int bins = 750;           ///< Histogram: -70 to +5 LUFS in 0.1 LU.

    /// @brief One biquad section of the K-weighting, per channel.
    struct Section {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        std::array<float, maxChannels> z1{}, z2{};
    };

    void publish();  ///< @brief End a 100 ms step: store it, gate it, publish the values.

    Section shelf, highPass;                         ///< The two K-weighting stages.
    std::array<double, shortSteps> steps{};          ///< Mean-square sum of the last steps.
    int stepCount = 0;                               ///< Steps measured so far (up to shortSteps).
    int stepAt = 0;                                  ///< Next slot in @ref steps.
    double sum = 0.0;                                ///< Mean-square sum of the step in progress.
    unsigned int stepFrames = 4800;                  ///< Frames in a step.
    unsigned int framesInStep = 0;                   ///< Frames of the step in progress.
    std::array<std::uint32_t, bins> histogram{};     ///< Gating blocks per 0.1 LU.
    unsigned int channelCount = 0;                   ///< Configured channels.
    std::atomic<bool> resetWanted{false};            ///< @ref reset asked for a restart.
    std::atomic<float> momentary{-999.0f};           ///< Published momentary loudness.
    std::atomic<float> shortTerm{-999.0f};           ///< Published short-term loudness.
    std::atomic<float> integrated{-999.0f};          ///< Published integrated loudness.
};
