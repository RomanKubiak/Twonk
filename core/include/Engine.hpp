#pragma once

#include "Tb303.hpp"

#include "DrumSynth.hpp"
#include "LevelMeter.hpp"


#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/// @file Engine.hpp
/// @brief Realtime audio + MIDI backend for the groovecan core.

/// @brief Owns the realtime audio device, the @ref SfzEngine and the MIDI output.
///
/// miniaudio runs the audio callback - the realtime thread that drains a lock-free event queue,
/// renders the SFZ instruments and advances the sample clock. The control thread (the UI/sequencer
/// loop) only enqueues events through @ref sampleNoteOn and friends; it never touches the voices
/// directly, so no locks are needed. RtMidi carries MIDI out to the Teensy/RP2350 later. The
/// miniaudio, RtMidi and liquidsfz types are kept out of this header through a private @ref Impl.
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

    /// @brief Load an SFZ instrument into a sample-engine slot. Control thread; not realtime-safe.
    /// @param slot    Sample-engine slot.
    /// @param sfzPath Path to the .sfz file.
    /// @return @c true if the instrument loaded.
    bool loadSfz(int slot, const std::string& sfzPath);

    /// @brief Free a sample-engine slot's instrument. Control thread.
    void unloadSfz(int slot);

    /// @brief Enqueue an SFZ note-on (the sample engine). Lock-free; safe from the control thread.
    /// @param slot     Sample-engine slot (a loaded SFZ instrument).
    /// @param key      MIDI key selecting the variation/pitch.
    /// @param velocity MIDI velocity in [1, 127].
    /// @param delaySeconds Play this long after the event reaches the audio thread (see @ref noteOn).
    void sampleNoteOn(int slot, int key, int velocity = 100, double delaySeconds = 0.0);

    /// @brief Enqueue an SFZ note-off (the sample engine). Lock-free; safe from the control thread.
    void sampleNoteOff(int slot, int key);

    /// @brief Enqueue a CC for a sample-engine slot, driving the SFZ @c _oncc modulations (filter
    ///        cutoff/resonance and amp envelope). Lock-free; safe from the control thread.
    /// @param slot  Sample-engine slot (= track).
    /// @param cc    MIDI controller number.
    /// @param value Controller value in [0, 127].
    void sampleCc(int slot, int cc, int value);

    /// @brief Enqueue a pitch bend for a sample-engine slot (14-bit, 8192 = centre). The track SFZ
    ///        maps the full bend to +-12 semitones. Lock-free; safe from the control thread.
    void samplePitchBend(int slot, int value);

    /// @brief Enqueue a drum synth hit. Lock-free; safe from the control thread.
    /// @param voice        Drum synth voice (= drum synth track).
    /// @param hit          The step's settings; its gate is filled in from @p gateSeconds.
    /// @param gateSeconds  How long the hit's sustain holds.
    /// @param delaySeconds Play this long after the event reaches the audio thread.
    void drumHit(int voice, DrumSynth::Hit hit, double gateSeconds, double delaySeconds = 0.0);

    /// @brief Modulate a track's sound with the audio input for one step. Lock-free; control thread.
    /// @param mode Track::Step::inputMod (0 does nothing).
    /// @param depth In [0, 1].
    /// @param lengthSeconds How long the step lasts.
    void inputMod(int track, int mode, float depth, double lengthSeconds);

    /// @brief Set a drum synth sound parameter (see @ref DrumSynth::Param). Safe from any thread.
    void setDrumParam(int voice, int param, float value);

    /// @brief A track's send to a bus (linear gain). Safe from any thread.
    void setSend(int track, int bus, float gain);
    void setTrackTrim(int track, float gain);   ///< @brief IN TRIM as a gain; negative inverts the phase.
    /// @brief A send bus's return level (linear gain). Safe from any thread.
    void setBusLevel(int bus, float gain);
    /// @brief The input's fader and pan as two gains; 0, 0 keeps it out of the mix. Any thread.
    void setInputMix(float gainLeft, float gainRight);
    void setInputSend(int bus, float gain);    ///< @brief The input's send to a bus. Any thread.
    void setMasterLevel(float gain);           ///< @brief The master fader. Any thread.

    static constexpr int tb303Count = 4;       ///< TB-303 voices, each with its own sequencer
    /// @brief Set knob @p param (Tb303::Param, in its own units) of 303 @p voice. Any thread.
    void setTb303Param(int voice, int param, float value);
    /// @brief Set step @p step of 303 @p voice's pattern. Any thread.
    void setTb303Step(int voice, int step, int key, int octave, bool accent, bool slide, bool gate, bool tie = false);
    /// @brief 303 @p voice's level, pan and mute as two gains into the mix. Any thread.
    /// @brief Run the 303s' sequencers with the transport, at its tempo. Any thread.
    /// @brief What 303 @p voice played last (MOD sources, MIDI out). Any thread.
    Tb303::Status tb303Status(int voice) const;
    void setTb303Transport(bool running, double bpm);
    /// @brief A send bus's level.
    LevelMeter::Reading busLevels(int bus) const;
    /// @brief An insert slot's effect type (see ChannelMixer::trackSlot, fx::Type). Safe from any thread.
    void setInsertType(int slot, int type);
    /// @brief One value of an insert slot. Safe from any thread.
    void setInsertParam(int slot, int param, float value);
    /// @brief A slot's compressor gain reduction in dB. Safe from any thread.
    float insertReduction(int slot) const;

    /// @brief A stereo bus: its levels plus its loudness.
    struct BusLevels {
        LevelMeter::Reading level;       ///< Peak, RMS, VU.
        LoudnessMeter::Reading loudness; ///< LUFS.
        bool available = false;          ///< The bus exists (the device opened).
    };

    BusLevels inputLevels() const;   ///< @brief The audio interface's input.
    BusLevels outputLevels() const;  ///< @brief The mixdown.
    /// @brief A track's post-fader level (any kind; by track number).
    LevelMeter::Reading trackLevels(int track) const;
    /// @brief Set a track's left and right gain (any kind; by track number). Safe from the control thread.
    void setTrackMix(int track, float gainLeft, float gainRight);
    /// @brief Restart the integrated loudness of the input and the mixdown.
    void resetLoudness();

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

    /// @brief Enumerate the audio input devices (hardware cards only). Control thread.
    /// @return Devices in backend order; the index is used by @ref setAudioInput.
    std::vector<AudioDevice> audioInputs();

    /// @brief Choose the audio input, reopening it. Control thread.
    /// @param index Index into the last @ref audioInputs result, or -1 for the input of
    ///              the interface being played through (the default).
    /// @return @c true if an input is open afterwards.
    bool setAudioInput(int index);

    /// @brief Index of the chosen input in the last @ref audioInputs, or -1 when it follows the output.
    int currentAudioInput() const;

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

    /// @brief The share of real time each audio stage took since the last call, as one line of text.
    std::string loadReport();

    /// @brief Total audio frames rendered since start; the sample clock, read from any thread.
    uint64_t framesRendered() const;

    /// @brief Linear levels of the output mix measured over the last audio block.
    struct AudioLevels {
        float rms = 0.0f;   ///< RMS of the full mix.
        float peak = 0.0f;  ///< Absolute peak of the full mix.
        float low = 0.0f;   ///< RMS below ~200 Hz (kick/bass).
        float mid = 0.0f;   ///< RMS between ~200 Hz and ~3 kHz.
        float high = 0.0f;  ///< RMS above ~3 kHz (hats/air).
    };

    /// @brief The latest output levels (zero while stopped). Lock-free; safe from any thread.
    AudioLevels levels() const;

private:
    /// @brief Re-select the audio device and MIDI port saved by name in the config file.
    void applyPersistedSelection();

    struct Impl;                          ///< Hides the miniaudio/RtMidi/liquidsfz types.
    std::unique_ptr<Impl> impl;           ///< Opaque backend state.
    bool running = false;                 ///< True between a successful start() and stop().
    unsigned int activeSampleRate = 0;    ///< Negotiated sample rate, reported by the device.
    unsigned int activeChannels = 0;      ///< Negotiated channel count, reported by the device.
};
