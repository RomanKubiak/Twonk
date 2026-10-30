#pragma once

#include "Sample.hpp"

#include <cstdint>
#include <memory>

/// @file Engine.hpp
/// @brief Realtime audio + MIDI backend for the groovecan core.

/// @brief Owns the realtime audio device, the @ref Sampler and the MIDI output.
///
/// miniaudio runs the audio callback - the realtime thread that drains a lock-free event queue,
/// renders the sampler voices and advances the sample clock. The control thread (the UI/sequencer
/// loop) only enqueues events through @ref noteOn / @ref noteOff; it never touches the sampler
/// directly, so no locks are needed. RtMidi carries MIDI out to the Teensy/RP2350 later. The
/// miniaudio, RtMidi and Sampler types are kept out of this header through a private @ref Impl.
///
/// Output is stereo for now; the CM6206 six-channel routing comes once the card is in hand.
class Engine {
public:
    /// @brief Audio stream parameters requested when the device opens.
    struct Config {
        unsigned int sampleRate = 48000;  ///< Requested sample rate in Hz.
        unsigned int channels = 2;        ///< Output channel count; the CM6206's 6 comes later.
    };

    Engine();
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /// @brief Open and start the audio device and the MIDI output with default parameters.
    /// @return @c true once the audio device is running; @c false if it could not be opened.
    bool start();

    /// @brief Open and start the audio device and the MIDI output.
    /// @param config Requested stream parameters.
    /// @return @c true once the audio device is running; @c false if it could not be opened.
    /// @note A missing MIDI sequencer is logged but not fatal: audio still starts.
    bool start(const Config& config);

    /// @brief Stop and release the audio device and MIDI output. Safe to call when not running.
    void stop();

    /// @brief Load a sample into a sampler slot. Control thread only; the slot must be idle.
    /// @param slot   Slot index.
    /// @param sample Sample to move in.
    void loadSample(int slot, Sample sample);

    /// @brief Enqueue a note-on for the audio thread. Lock-free; safe from the control thread.
    /// @param slot     Sampler slot to trigger.
    /// @param velocity Gain in [0, 1].
    /// @param pitch    Playback rate multiplier (1.0 = original pitch).
    void noteOn(int slot, float velocity = 0.8f, float pitch = 1.0f);

    /// @brief Enqueue a note-off for the audio thread. Lock-free; safe from the control thread.
    /// @param slot Sampler slot to release.
    void noteOff(int slot);

    /// @brief Whether the audio device is currently running.
    bool isRunning() const { return running; }

    /// @brief The sample rate the device actually opened at, in Hz (0 until started).
    unsigned int sampleRate() const { return activeSampleRate; }

    /// @brief The channel count the device actually opened with (0 until started).
    unsigned int channels() const { return activeChannels; }

    /// @brief Total audio frames rendered since start; the sample clock, read from any thread.
    uint64_t framesRendered() const;

private:
    struct Impl;                          ///< Hides the miniaudio/RtMidi/Sampler types.
    std::unique_ptr<Impl> impl;           ///< Opaque backend state.
    bool running = false;                 ///< True between a successful start() and stop().
    unsigned int activeSampleRate = 0;    ///< Negotiated sample rate, reported by the device.
    unsigned int activeChannels = 0;      ///< Negotiated channel count, reported by the device.
};
