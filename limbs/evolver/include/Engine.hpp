/// @file
/// @brief The whole instrument: voices, the chain, and the output.
#pragma once

#include "Config.hpp"
#include "DelayLines.hpp"
#include "PolyChain.hpp"
#include "PpgTable.hpp"
#include "Sequencer.hpp"
#include "Voice.hpp"
#include "Wavetable.hpp"

#include <cstddef>
#include <array>
#include <cstdint>

namespace evolver {

/// @brief Everything above the voices: note routing, mixing and the delay.
///
/// One of these runs on the board. It owns the waveshape banks, because every
/// voice reads the same ones, and it owns the chain, because deciding whose
/// note it is has to happen before a voice sees it.
class Engine {
public:
    /// @brief Bring the engine up.
    /// @param fs sample rate in Hz.
    /// @note Fills the waveshape banks, which is slow; call it before audio
    ///       starts, never from the callback.
    void init(float fs);

    /// @brief Give one voice the memory its delay and feedback loops need.
    /// @param index which voice.
    /// @param feedbackLeft buffer for the left feedback loop.
    /// @param feedbackRight buffer for the right feedback loop.
    /// @param loopFrames how long each feedback buffer is.
    /// @param delayBuffer buffer for that voice's delay, which is mono.
    /// @param delayFrames how long the delay buffer is.
    /// @note The buffers must outlive the engine. Where they live is the
    ///       board's business - internal RAM, or PSRAM once it is fitted.
    void setVoiceMemory(int index, float* feedbackLeft, float* feedbackRight, int loopFrames,
                        float* delayBuffer, std::size_t delayFrames);
    /// @brief The same with the delay on 16-bit memory (DelayLines::init).
    void setVoiceMemory(int index, float* feedbackLeft, float* feedbackRight, int loopFrames,
                        std::int16_t* delayBuffer, std::size_t delayFrames);

    /// @brief Hand the engine a block of external audio.
    /// @param left @ref audioBlock samples, or nullptr for none.
    /// @param right @ref audioBlock samples, or nullptr for none.
    /// @note The pointers are kept only for the next @ref renderBlock.
    void setExternalInput(const float* left, const float* right);

    /// @brief Send a voice to its own output pair as well as to the master.
    /// @param index which voice.
    /// @param pair which output pair carries it on its own, or -1 for none.
    /// @param toMaster how much of it also reaches the master pair, 0..1.
    ///
    /// A voice can go to both at once, which is the point: the master pair is
    /// what you listen to and the individual pair is what the recorder or the
    /// desk gets, and neither should cost the other anything.
    void routeVoice(int index, int pair, float toMaster);

    /// @brief Which pair is the master.
    /// @param pair the output pair everything with a master send arrives on.
    void setMasterPair(int pair) { masterPair = pair; }

    /// @brief Render one block into every output channel.
    /// @param[out] channels @ref outputChannels pointers, each to
    ///        @ref audioBlock samples; a null entry is skipped.
    /// @note Realtime-safe. Called from the audio interrupt.
    void renderChannels(float* const* channels);

    /// @brief Describe this board's place in the chain.
    /// @param unitsAhead voices taken by the units upstream.
    void setChain(int unitsAhead) { chain.configure(unitsAhead, voiceCount); }

    /// @brief Handle a note-on.
    /// @param note MIDI note number.
    /// @param velocity MIDI velocity; zero is a note-off.
    void noteOn(std::uint8_t note, std::uint8_t velocity);

    /// @brief Handle a note-off.
    /// @param note MIDI note number.
    void noteOff(std::uint8_t note);

    /// @brief Silence every voice.
    void allNotesOff();
    /// @brief A performance controller (mod wheel, pressure, breath, foot, expression: 0..1;
    ///        pitch bend: -1..1) to every voice.
    void controller(ModSource source, float value);

    /// @brief Render one block.
    /// @param[out] left receives @ref audioBlock samples.
    /// @param[out] right receives @ref audioBlock samples.
    /// @note Realtime-safe. Called from the audio interrupt.
    void renderBlock(float* left, float* right);

    /// @brief A voice, so a patch can be edited.
    /// @param index which voice.
    /// @return that voice, or voice 0 if @p index is out of range.
    Voice& voice(int index);

    /// @brief The Prophet VS waveshape bank, for loading dumps into.
    /// @return the bank.
    WaveBank& waveBank() { return bank; }

    /// @brief The PPG-style tables, for loading data into.
    /// @return the tables.
    PpgTable& ppgTables() { return ppg; }

    /// @brief Set program parameter @p number (0 - 127) to its raw @p value, as a Program
    ///        Parameter SysEx message carries it, on every voice.
    void setProgramParam(int number, int value);
    /// @brief Set sequencer step @p step (0 - 63) to its raw @p value; kept for dumps.
    void setSequenceStep(int step, int value);
    /// @brief Take a whole program: 128 parameters then 64 sequencer steps, as a dump carries them.
    void loadProgram(const std::uint8_t* bytes);
    /// @brief The program as it stands, 128 parameters then 64 steps, for an edit-buffer dump.
    const std::uint8_t* program() const { return programBytes; }
    /// @brief Start over from the basic program (every parameter at its default).
    void initProgram();

    /// @brief Main parameter 2, Master Volume: 0 - 100 (100 the level it had before there was one).
    void setMasterVolume(int value);
    /// @brief Main parameter 3, Master Transpose: 0 - 72 semitones, 36 as played. Moves every
    ///        note it plays (its pitch and its key tracking), as if the keys were transposed.
    void setMasterTranspose(int value);

    /// @brief The step sequencer, for the board's MIDI clock and Start / Stop.
    Sequencer& sequencer() { return seq; }
    /// @brief Keys held on this instance now (the board's poly link asks whether it is free).
    int keysHeld() const { return seq.held(); }

    /// @brief How many voices are sounding.
    /// @return the count, for telemetry.
    int activeVoices() const;

    /// @brief One MIDI message the sequencer sends (its MIDI Note / Velocity / Mod Wheel /
    ///        Pressure / Breath / Foot destinations): the status with no channel - 0x80, 0x90,
    ///        0xB0, 0xD0 - for the board to put this instance's channel and port on.
    struct MidiOut {
        std::uint8_t status = 0, data1 = 0, data2 = 0;
    };
    /// @brief Take the oldest message waiting to go out. Called from the main loop while the
    ///        audio interrupt adds to the queue (one writer, one reader). @return false if none.
    bool takeMidiOut(MidiOut& out);

private:
    float fs = 44100.0f;
    WaveBank bank;
    PpgTable ppg;
    Voice voices[voiceCount];
    PolyChain chain;
    Sequencer seq;
    bool noKey = false;                ///< all notes off came and no key since: the steps have no note
    std::uint8_t lastVelocity = 100;   ///< the last key's, for the steps it does not play
    /// Key Mode (71): 0 low note first, 1 the same retriggering, 2 / 3 high, 4 / 5 the last played
    /// (the default) - which held key a mono voice plays, and whether a change restarts its envelopes.
    int keyMode = 4;
    std::array<std::uint8_t, 16> held{};       ///< the keys held, in the order they went down
    std::array<std::uint8_t, 16> heldVelocity{};
    int heldCount = 0;
    int chooseKey() const;                     ///< the held key Key Mode plays (-1: none)
    /// @brief One block of the sequencer: the rows' values to every voice, its steps' gates.
    void runSequencer();
    std::uint8_t programBytes[192] = {};   ///< the raw program: parameters 0 - 127, then the steps

    // --- the sequencer's own destinations (69 - 75), which the voices' matrix has no place for
    int seqDest[4] = {};                   ///< Seq 1 - 4 Destination as set, 0 - 75
    int programTempo = 120;                ///< the program's tempo, before a Tempo row adds to it
    int noteOut = -1;                      ///< the note the MIDI Note row has sounding (-1: none)
    int ccOut[4] = {-1, -1, -1, -1};       ///< the last Mod Wheel, Pressure, Breath, Foot sent
    bool wasRunning = false;
    /// @brief The sequencer's MIDI: notes on its steps, controllers as their values change.
    void sequencerMidi(const Sequencer::Events& e, bool applying);
    void queueMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);
    static constexpr int midiQueueSize = 32;
    MidiOut midiQueue[midiQueueSize];
    volatile std::uint32_t midiWritten = 0;   ///< by the audio interrupt only
    volatile std::uint32_t midiRead = 0;      ///< by the main loop only
    const float* externalLeft = nullptr;
    const float* externalRight = nullptr;
    float masterLevel = 0.8f;
    int masterPair = 0;
    int voicePair[voiceCount] = {};     ///< -1 when a voice has no pair of its own
    float voiceToMaster[voiceCount] = {};

    float mixLeft[audioBlock] = {};
    float mixRight[audioBlock] = {};
};

}  // namespace evolver
