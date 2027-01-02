#pragma once

#include "GAME/ArcadeSynth.hpp"
#include "MIXER/ExternalLoop.hpp"
#include "LOOP/Looper.hpp"
#include "DRONE/Drone.hpp"
#include "DRONE/Additive.hpp"
#include "ACID/MC202/Mc202.hpp"
#include "CELLS/SynthCell.hpp"
#include "LOOP/Slicer.hpp"
#include "DRONE/Swarmatron.hpp"
#include "MOD/ModEngine.hpp"
#include "ACID/TB303/Tb303.hpp"
#include "CHIP/ChipRack.hpp"

#include "DRUMS/DrumSynth.hpp"
#include "LevelMeter.hpp"


#include "TRANSPORT/TransportLine.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/// @file Engine.hpp
/// @brief Realtime audio + MIDI backend for the twonk core.

class CellRack;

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
        unsigned int channels = 0;        ///< Output channels: 0 all the interface has (the US-16x08's 8).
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
    /// @param delaySeconds Play this long after the event reaches the audio thread (see `noteOn`).
    void sampleNoteOn(int slot, int key, int velocity = 100, double delaySeconds = 0.0);
    /// @brief A note on at frame @p frame of the sample clock (see framesRendered()), on that
    ///        very sample; a frame already rendered plays at once.
    void sampleNoteOnAt(int slot, int key, int velocity, std::uint64_t frame);

    /// @brief Enqueue an SFZ note-off (the sample engine). Lock-free; safe from the control thread.
    void sampleNoteOff(int slot, int key);

    /// @brief Enqueue a CC for a sample-engine slot, driving the SFZ @c _oncc modulations (filter
    ///        cutoff/resonance and amp envelope). Lock-free; safe from the control thread.
    /// @param slot  Sample-engine slot (= track).
    /// @param cc    MIDI controller number.
    /// @param value Controller value in [0, 127].
    /// @param frame The audio clock's frame it applies at; 0 = as soon as it arrives.
    void sampleCc(int slot, int cc, int value, std::uint64_t frame = 0);

    /// @brief Enqueue a pitch bend for a sample-engine slot (14-bit, 8192 = centre). The track SFZ
    ///        maps the full bend to +-12 semitones. Lock-free; safe from the control thread.
    void samplePitchBend(int slot, int value, std::uint64_t frame = 0);

    /// @brief Enqueue a drum synth hit. Lock-free; safe from the control thread.
    /// @param voice        Drum synth voice (= drum synth track).
    /// @param hit          The step's settings; its gate is filled in from @p gateSeconds.
    /// @param gateSeconds  How long the hit's sustain holds.
    /// @param delaySeconds Play this long after the event reaches the audio thread.
    void drumHit(int voice, DrumSynth::Hit hit, double gateSeconds, double delaySeconds = 0.0);
    /// @brief The same at frame @p frame of the sample clock.
    void drumHitAt(int voice, DrumSynth::Hit hit, double gateSeconds, std::uint64_t frame);
    /// @brief A parameter lock of a drum synth voice: @p param at @p value from stream frame @p frame for @p frames.
    void drumLock(int voice, int param, float value, std::uint64_t frame, std::uint32_t frames);
    /// @brief The same of a sampler slot's controller @p cc: what it is set to meanwhile is heard once it is over.
    void sampleLock(int slot, int cc, int value, std::uint64_t frame, std::uint32_t frames);

    /// @brief Modulate a track's sound with the audio input for one step. Lock-free; control thread.
    /// @param mode Track::Step::inputMod (0 does nothing).
    /// @param depth In [0, 1].
    /// @param lengthSeconds How long the step lasts.
    /// @param track The track modulated.
    /// @param frame The audio clock's frame it starts at; 0 = as soon as it arrives.
    void inputMod(int track, int mode, float depth, double lengthSeconds, std::uint64_t frame = 0);

    /// @brief Set a drum synth sound parameter (see @ref DrumSynth::Param). Safe from any thread.
    void setDrumParam(int voice, int param, float value);
    /// @brief Whether drum synth voice @p voice's track is in use: its model's cell runs only then.
    void setDrumVoiceActive(int voice, bool active);
    /// @brief The drum voices' cells, one per voice and model (DrumSynth::cells), for the cell rack.
    std::vector<InstrumentCell*> drumCells();

    /// @brief A track's send to a bus (linear gain). Safe from any thread.
    void setSend(int track, int bus, float gain);
    void setSendPre(int track, int bus, bool pre);   ///< @brief ChannelMixer::setSendPre. Any thread.
    void setTrackGroup(int track, int group);        ///< @brief ChannelMixer::setTrackGroup. Any thread.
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
    /// @brief What 303 @p voice played last (MOD sources, MIDI out). Any thread.
    Tb303::Status tb303Status(int voice) const;
    /// @brief A 303 switched on or off (off: not rendered or mixed at all). Any thread.
    void setTb303Enabled(int voice, bool on);
    /// @brief The ticks in which 303 @p voice's pattern is heard (Tb303::setWindow). Any thread.
    void setTb303Window(int voice, double from, double to);
    /// @brief Run the 303s' sequencers with the transport, at its tempo @p bpm (the drum synth's LFOs
    ///        take the tempo too). Any thread.
    void setTb303Transport(bool running, double bpm);
    /// @brief Play @p note on 303 @p voice, or let it go: notes from outside its pattern.
    void tb303Note(int voice, int note, bool on, std::uint64_t frame = 0);   ///< @p frame: on that sample (0: next block)
    /// @brief The LOOP page's looper (its control-thread side).
    Looper& looper();
    /// @brief The core's LFOs and envelopes, and their routes to the effects (settings: any thread).
    ModEngine& mods();
    static constexpr int droneCount = 1;   ///< the grain / wavetable drone (the DRONE page's first synth)
    /// @brief Drone synth @p index (settings: any thread; its source: the control thread).
    Drone& drone(int index);
    /// @brief The SWARM drone, the DRONE page's second synth (mixer track ChannelMixer::droneTrack(1)).
    Swarmatron& swarm();
    /// @brief Where the master goes: the output pair @p main (0: 1/2 .. 3: 7/8) and @p phones
    ///        (-1: nowhere else; the same pair: once). Any thread.
    void setOutputPairs(int main, int phones);
    /// @brief A mixer track's or bus's output (ChannelMixer::setTrackOut / setBusOut). Any thread.
    void setTrackOut(int track, int code);
    /// @brief The same for send bus @p bus's return.
    void setBusOut(int bus, int code);
    unsigned int outputChannels() const { return activeChannels; }   ///< what the device opened with
    /// @brief The sample rate and the buffer (a period, in frames; three of them) the device opens
    ///        with: reopened at once while running, else kept for the start.
    void setStreamFormat(unsigned int sampleRate, unsigned int periodFrames);
    unsigned int periodFrames() const;    ///< the period the device runs with (frames)
    double outputLatencySeconds() const;  ///< what a rendered frame waits to be heard
    /// @brief Output @p channel's level (linear peak, falling), as the device gets it. Any thread.
    float outputPeak(int channel);
    /// @brief Output @p channel's gain (an output strip's fader and CUT), applied last. Any thread.
    void setOutputGain(int channel, float gain);
    // the ACID page's synths that come and go (Synths.hpp), @p index from 0: stand-ins for cells (SynthCell.hpp)
    /// @name The synths by their type
    /// Each kind has @c synths::each of them; an @p index past the ends is taken as the nearest one.
    /// The engine owns them, for as long as it lives.
    /// @{
    ProOneCell& proOne(int index);
    InstrumentCell& synth(int kind, int index);   ///< Any of them by its synths::Kind (not the POLY page's: they are the CellRack's).
    SynthCell<Pif>& pif(int index);
    SynthCell<Laika>& laika(int index);
    SynthCell<Lama>& lama(int index);
    SynthCell<Vcs3>& vcs3(int index);
    SynthCell<Mangler>& mangler(int index);
    SynthCell<Avr>& avr(int index);
    /// @}
    class NoteSampler& clipSampler();   ///< the same for the ARRANGE page's sound files
    unsigned stripsInUse() const;       ///< the racks' mixer tracks that sounds other than the racks' own are on, a bit each
    class NoteSampler& noteSampler();   ///< the sounds linked to the piano roll's notes, on the racks' mixer tracks
    SlicerCell& slicerCell();    ///< the LOOP page's SLICER, its cell (mixer track ChannelMixer::slicerTrack)
    Slicer& slicer();            ///< ... and its kit (the control thread's)
    void setCells(CellRack* rack);   ///< @brief What runs the POLY page's synth (mixer track ChannelMixer::polyTrack); null: none. Not owned.
    void setRackOut(int out, bool on);   ///< @brief Whether output @p out of the 99€ page's rack has a strip (mixer track ChannelMixer::rackTrack). Any thread.
    /// @brief Wasp @p index, as the synths above.
    SynthCell<Wasp>& wasp(int index);
    Mc202& mc202();   ///< the ACID page's MC-202 (mixer track ChannelMixer::mc202Track)
    Additive& partials();   ///< the DRONE page's additive synth (mixer track ChannelMixer::partialsTrack)
    /// @brief The CHIP page's slots.
    ChipRack& chips();
    /// @brief The strip's GAME: its sound effects (mixer track ChannelMixer::gameTrack).
    arcade::Synth& sfx();
    /// @brief A send bus's level.
    LevelMeter::Reading busLevels(int bus) const;
    /// @brief An insert slot's effect type (see ChannelMixer::trackSlot, fx::Type). Safe from any thread.
    void setInsertType(int slot, int type);
    /// @brief One value of an insert slot. Safe from any thread.
    void setInsertParam(int slot, int param, float value);
    /// @brief The loop of the EXTERNAL insert in slot @p slot, or null (ChannelMixer::externalLoop). Control thread.
    external::Loop* externalLoop(int slot);
    /// @brief A slot's compressor gain reduction in dB. Safe from any thread.
    float insertReduction(int slot) const;
    /// @brief Meter one strip before and after its inserts (see ChannelMixer::setWatch); -1 none.
    void watchEffects(int target);
    /// @brief That strip's level before (@p post false) or after its inserts.
    LevelMeter::Reading effectsLevel(bool post) const;

    /// @brief A stereo bus: its levels plus its loudness.
    struct BusLevels {
        LevelMeter::Reading level;       ///< Peak, RMS, VU.
        LoudnessMeter::Reading loudness; ///< LUFS.
        bool available = false;          ///< The bus exists (the device opened).
    };

    BusLevels inputLevels() const;   ///< @brief The audio interface's input.
    /// @brief Which input pairs are linked into stereo strips (bit p: channels 2p+1 and 2p+2; from bit
    ///        8 the twonk mixer's). Any thread.
    void setInputLinks(unsigned links);
    unsigned inputLinks() const;   ///< as @ref setInputLinks was given; all linked to start with
    /// @brief How many channels the input device gives (0 until it has given any).
    int inputChannels() const;
    /// @brief Whether the twonk mixer's sound card is linked (MixerLink), and how it runs, for CONFIG.
    bool mixerLinked() const;
    /// @brief Its rate, the drift of its clock, the ms in hand and the gaps, in words; "" when it is not linked.
    std::string mixerStatus() const;
    /// @brief The master on pair @p pair (0 - 7) of the twonk mixer's channels too; -1 not. Any thread.
    void setMixerMaster(int pair);
    /// @brief Whether input channel @p channel (0-based; from ChannelMixer::inputTracks up the
    ///        twonk mixer's) starts a strip now; @p stereo: a linked pair.
    bool inputStrip(int channel, bool& stereo) const;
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
    ///        Also the first frame an event can still be placed on.
    uint64_t framesRendered() const;
    /// @brief The transport as the audio thread reads it (the 303s, the looper). The Transport
    ///        publishes into it.
    TransportLine& transportLine();
    /// @brief When frame @p frame of the sample clock comes out of the speakers, on the steady
    ///        clock: for MIDI to leave with the audio it belongs to.
    std::chrono::steady_clock::time_point heardAt(double frame) const;
    /// @brief The other way: the frame heard at @p when (fractional; network sync).
    double frameHeardAt(std::chrono::steady_clock::time_point when) const;
    /// @brief A reader of the stereo master (slot 0 the loop recorder, 1 the streamer, 2 the
    ///        Bluetooth headphones, 3 the computer on the network), or nullptr. Any thread; the tap must outlive its time here.
    void setMasterTap(int slot, class MasterTap* tap);
    /// @brief Events that reached the audio thread after their frame had been rendered (played
    ///        at once, late) since the last call, and in @p mostFrames the latest one's lateness.
    std::uint32_t takeLateEvents(std::uint32_t& mostFrames);
    /// @brief The frame @p delaySeconds from now, or 0 (at once) for none.
    std::uint64_t frameIn(double delaySeconds) const;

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
