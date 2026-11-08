#pragma once

#include "ebur128.h"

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

/// @brief EBU R128 / ITU BS.1770 loudness of a stereo signal, through libebur128.
///
/// Uses libebur128's histogram mode, whose processing path does not allocate.
class LoudnessMeter {
public:
    /// @brief A snapshot, in LUFS; below -200 means there is nothing to measure yet.
    struct Reading {
        float momentary = -999.0f;   ///< 400 ms window.
        float shortTerm = -999.0f;   ///< 3 s window.
        float integrated = -999.0f;  ///< Gated, since the last reset.
    };

    LoudnessMeter() = default;
    ~LoudnessMeter();
    LoudnessMeter(const LoudnessMeter&) = delete;
    LoudnessMeter& operator=(const LoudnessMeter&) = delete;

    /// @brief Set the format and restart. Call while the audio callback is stopped.
    void configure(unsigned int rate, unsigned int channels);

    /// @brief Measure one block of interleaved samples. Realtime.
    void process(const float* interleaved, unsigned int frames);

    Reading read() const;  ///< @brief The current values (updated ten times a second).

    /// @brief Restart the measurement. Control thread; the audio thread picks it up without blocking.
    void reset();

private:
    ebur128_state* create() const;                 ///< @brief A new state for the current format.
    ebur128_state* state = nullptr;                ///< In use by the audio thread.
    std::atomic<ebur128_state*> incoming{nullptr}; ///< control -> audio: replace the state.
    std::atomic<ebur128_state*> retired{nullptr};  ///< audio -> control: free this state.
    std::atomic<float> momentary{-999.0f};         ///< Published momentary loudness.
    std::atomic<float> shortTerm{-999.0f};         ///< Published short-term loudness.
    std::atomic<float> integrated{-999.0f};        ///< Published integrated loudness.
    unsigned int sampleRate = 0;                   ///< Configured rate.
    unsigned int channelCount = 0;                 ///< Configured channels.
    unsigned int framesSincePublish = 0;           ///< Frames since the values were published.
};
