/// @file
/// @brief One Evolver voice: four oscillators into a stereo path.
#pragma once

#include "Config.hpp"
#include "DelayLines.hpp"
#include "Distortion.hpp"
#include "Env.hpp"
#include "ExternalInput.hpp"
#include "Feedback.hpp"
#include "Filter.hpp"
#include "Highpass.hpp"
#include "Lfo.hpp"
#include "Mod.hpp"
#include "Osc.hpp"
#include "Patch.hpp"
#include "PpgTable.hpp"
#include "Wavetable.hpp"

#include <cstdint>

namespace evolver {

/// @brief A single voice, which is what one chained Evolver amounts to.
///
/// The chain follows the instrument's own block diagram. Each channel has its
/// own oscillators - 1 and 3 on the left, 2 and 4 on the right - which are
/// summed with the noise, the external input and the feedback return, taken
/// through the filters, and only then amplified. The delay is fed from after
/// the filters and returns after the amplifiers, where the output distortion
/// meets it.
///
/// The two sides never meet inside the voice. That is the instrument: an
/// Evolver summed to mono is not one.
class Voice {
public:
    /// @brief Prepare the voice.
    /// @param fs sample rate in Hz.
    /// @param bank the Prophet VS waveshapes, which must outlive the voice.
    /// @param ppg the PPG-style tables, which must outlive the voice.
    void init(float fs, const WaveBank* bank, const PpgTable* ppg);

    /// @brief Give the voice the memory its loops need.
    /// @param feedbackLeft buffer for the left feedback loop.
    /// @param feedbackRight buffer for the right feedback loop.
    /// @param loopFrames how long each feedback buffer is.
    /// @param delayBuffer buffer for the delay, which is mono.
    /// @param delayFrames how long the delay buffer is.
    /// @note The buffers must outlive the voice. Nothing here allocates.
    void setMemory(float* feedbackLeft, float* feedbackRight, int loopFrames,
                   float* delayBuffer, std::size_t delayFrames);
    /// @brief The same with the delay on 16-bit memory (DelayLines::init).
    void setMemory(float* feedbackLeft, float* feedbackRight, int loopFrames,
                   std::int16_t* delayBuffer, std::size_t delayFrames);

    /// @brief The patch this voice plays, for the host to edit in place.
    /// @return a reference to the voice's own patch.
    Patch& patch() { return patchData; }

    /// @brief The patch this voice plays.
    /// @return a const reference to the voice's own patch.
    const Patch& patch() const { return patchData; }

    /// @brief Start a note.
    /// @param note MIDI note number.
    /// @param velocity MIDI velocity, 1 - 127.
    void noteOn(std::uint8_t note, std::uint8_t velocity);

    /// @brief Take a key's note and velocity without triggering anything: the sequencer's
    ///        steps will (Trigger Select Seq, Combo, the once and key-step modes).
    void setNote(std::uint8_t note, std::uint8_t velocity);
    /// @brief No key to play: the oscillators' own frequencies alone, until the next note.
    void setKeyless(bool on) { keyless = on; }

    /// @brief Release the note, if it is the one sounding.
    /// @param note MIDI note number.
    void noteOff(std::uint8_t note);

    /// @brief Render a block.
    /// @param[out] left receives @p frames samples.
    /// @param[out] right receives @p frames samples.
    /// @param externalLeft the external input's left channel, or nullptr.
    /// @param externalRight the external input's right channel, or nullptr.
    /// @param frames how many samples to render.
    /// @note Realtime-safe: no allocation, no locks.
    void renderBlock(float* left, float* right, const float* externalLeft,
                     const float* externalRight, int frames);

    /// @brief Whether the voice is still sounding.
    /// @return true until the amplifier envelope has finished releasing.
    bool active() const { return sounding; }

    /// @brief Which note the voice holds.
    /// @return the MIDI note number, meaningless when not @ref active.
    std::uint8_t note() const { return heldNote; }

    /// @brief A MIDI controller's value, for the modulation matrix.
    /// @param source which controller; anything else is ignored.
    /// @param value its value, -1..1.
    void setController(ModSource source, float value);

    /// @brief Master Transpose, in semitones: every note sounds (and tracks the filter) as if
    ///        played this far up. Takes effect at once, a held note included.
    void setTranspose(float semitones) { transposeSemis = semitones; }

private:
    /// @brief What the control rate works out and the sample loop then uses.
    struct Controls {
        float increment[oscCount] = {};
        float level[oscCount] = {};
        float width[2] = {0.5f, 0.5f};      ///< the analog oscillators' pulse width
        float cutoffLeft = 1000.0f;
        float cutoffRight = 1000.0f;
        float highpassHz = 0.0f;
        float highpassQ = 0.85f;   ///< each section's (more once modulated, at low corners)
        float resonanceLeft = 0.0f;
        float resonanceRight = 0.0f;
        float distortion = 0.0f;   ///< the amount with its modulation, 0..1
        float noise = 0.0f;
        float externalLevel = 0.0f;
        float vca = 0.0f;
        float panLeft = 0.7f;   ///< the left channel into the left output
        float panRight = 0.7f;  ///< the right channel into the right output
        float leftToRight = 0.7f;   ///< the left channel into the right output
        float rightToLeft = 0.7f;   ///< the right channel into the left output
    };

    /// @brief Run the modulation matrix and work out this block's controls.
    /// @param frames how many samples the block covers.
    /// @return the controls for this block.
    Controls updateControls(int frames);

    /// @brief Envelope @p e (0 filter, 1 amplifier, 2 Env 3) with the matrix's attack, decay and
    ///        release destinations added to its steps (as they stood last block).
    EnvPatch modulatedEnvelope(const EnvPatch& e, int which) const;

    /// @brief One digital oscillator's sample, whichever mode it is in.
    /// @param which 2 or 3, for oscillators 3 and 4.
    /// @param increment phase increment per sample, in turns.
    /// @return a sample in [-1, 1].
    float renderDigital(int which, float increment);

    /// @brief White noise, which is also a modulation source.
    /// @return a sample in [-1, 1].
    float noise();

    /// @brief Let each oscillator wander a little further.
    ///
    /// A random walk per oscillator, nudged once per control block and pulled
    /// gently back towards true, which is what an analog oscillator's drift
    /// looks like over seconds rather than the jitter a noise source gives.
    void driftOscillators();

    Patch patchData;
    const WaveBank* waves = nullptr;
    const PpgTable* ppgWaves = nullptr;

    float fs = 44100.0f;
    Osc analog[2];              ///< oscillators 1 and 2
    DigitalOsc digital[2];      ///< oscillators 3 and 4
    float lastDigital[2] = {};  ///< for cross FM and ring modulation
    float fmExtra[2] = {};      ///< FM 4->3 / 3->4 added by the matrix this block, octaves
    float ringK[2] = {};        ///< ring product coefficient this block, osc 3 / 4
    float ringC[2] = {1.0f, 1.0f};   ///< what is left of osc 3 / 4 under ring modulation
    float lfoFreqMod[4] = {};   ///< the matrix's LFO frequency destinations, last block
    float distortionSet = -1.0f;   ///< the amount the distortion was last set to (-1: not yet)
    float lfoAmountMod[4] = {}; ///< the matrix's LFO amount destinations, last block
    float smooth3 = 0.0f, smooth4 = 0.0f;   ///< the digital oscillators after the DAC's smoothing
    float smoothNoise = 0.0f;               ///< the noise likewise
    float digitalSmoothing = 1.0f;          ///< its one-pole coefficient
    float loopTapLeft = 0.0f, loopTapRight = 0.0f;   ///< the voice's output a sample ago: what the tuned loop takes
    float drift[oscCount] = {}; ///< each oscillator's wander, in cents
    Filter lowpassLeft;
    Filter lowpassRight;
    Highpass highpassLeft;
    Highpass highpassRight;
    Feedback feedbackLeft;
    Feedback feedbackRight;
    DelayLines delay;
    ExternalInput external;
    Distortion distortion;
    Hack outputHack;

    Env filterEnv;
    Env vcaEnv;
    Env env3;
    Lfo lfo[lfoCount];
    ModMatrix matrix;
    ModValues sources;

    std::uint8_t heldNote = 60;
    float velocity = 1.0f;
    bool keyless = false;       ///< see setKeyless()
    bool sounding = false;
    float tailPeak = 0.0f;      ///< the loudest echo this block
    float glideSemis[oscCount] = {};   ///< each oscillator's slide still to cover, semitones
    /// @brief Start each gliding oscillator's slide from @p oldHz to @p newHz (legato or not).
    void slideFrom(float oldHz, float newHz, bool legato);
    int quietSamples = 0;       ///< how long the echoes have been silent since the amplifier closed
    float baseHz = 261.63f;
    float transposeSemis = 0.0f;   ///< Master Transpose
    unsigned noiseSeed = 0x2545u;
};

}  // namespace evolver
