#pragma once

#include "Sample.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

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

    /// @brief Enqueue a synth-engine note-on. Lock-free; safe from the control thread.
    /// @param slot         Sampler slot to trigger.
    /// @param velocity     Gain in [0, 1].
    /// @param pitch        Playback rate multiplier (the "tune" control; 1.0 = original pitch).
    /// @param decaySeconds Extra per-note amp decay (the "decay" control); large = the sample's own.
    void noteOn(int slot, float velocity = 0.8f, float pitch = 1.0f, float decaySeconds = 100.0f);

    /// @brief Enqueue a note-off for the audio thread. Lock-free; safe from the control thread.
    /// @param slot Sampler slot to release.
    void noteOff(int slot);

    /// @brief Load an SFZ instrument into a sample-engine slot. Control thread; not realtime-safe.
    /// @param slot    Sample-engine slot.
    /// @param sfzPath Path to the .sfz file.
    /// @return @c true if the instrument loaded.
    bool loadSfz(int slot, const std::string& sfzPath);

    /// @brief Enqueue an SFZ note-on (the sample engine). Lock-free; safe from the control thread.
    /// @param slot     Sample-engine slot (a loaded SFZ instrument).
    /// @param key      MIDI key selecting the variation/pitch.
    /// @param velocity MIDI velocity in [1, 127].
    void sampleNoteOn(int slot, int key, int velocity = 100);

    /// @brief Enqueue an SFZ note-off (the sample engine). Lock-free; safe from the control thread.
    void sampleNoteOff(int slot, int key);

    /// @brief An audio output device offered by the backend.
    struct AudioDevice {
        std::string name;        ///< Human-readable device name.
        bool isDefault = false;  ///< Whether the backend marks it the system default.
    };

    /// @brief Enumerate the available audio output devices. Control thread; the engine must be running.
    /// @return Devices in backend order; the index is used by @ref setAudioDevice.
    std::vector<AudioDevice> audioDevices();

    /// @brief Switch the audio output to an enumerated device, reopening the stream. Control thread.
    /// @param index Index into the last @ref audioDevices result, or -1 for the system default.
    /// @return @c true if the chosen device opened and started.
    bool setAudioDevice(int index);

    /// @brief Index of the current audio device in the last enumeration, or -1 for the default.
    int currentAudioDevice() const;

    /// @brief Enumerate the available MIDI output ports. Control thread.
    std::vector<std::string> midiPorts();

    /// @brief Open a MIDI output port, or close the current one. Control thread.
    /// @param index Port index into the last @ref midiPorts result, or -1 to send to none.
    /// @return @c true on success.
    bool setMidiPort(int index);

    /// @brief Index of the currently open MIDI port, or -1 if none is open.
    int currentMidiPort() const;

    /// @brief Set the file the chosen audio device and MIDI port are saved to and restored from.
    /// @param path Config file path; empty disables persistence. Set before @ref start.
    void setConfigPath(std::string path);

    /// @brief Whether the audio device is currently running.
    bool isRunning() const { return running; }

    /// @brief The sample rate the device actually opened at, in Hz (0 until started).
    unsigned int sampleRate() const { return activeSampleRate; }

    /// @brief The channel count the device actually opened with (0 until started).
    unsigned int channels() const { return activeChannels; }

    /// @brief Total audio frames rendered since start; the sample clock, read from any thread.
    uint64_t framesRendered() const;

private:
    /// @brief Re-select the audio device and MIDI port saved by name in the config file.
    void applyPersistedSelection();

    struct Impl;                          ///< Hides the miniaudio/RtMidi/Sampler types.
    std::unique_ptr<Impl> impl;           ///< Opaque backend state.
    bool running = false;                 ///< True between a successful start() and stop().
    unsigned int activeSampleRate = 0;    ///< Negotiated sample rate, reported by the device.
    unsigned int activeChannels = 0;      ///< Negotiated channel count, reported by the device.
};
