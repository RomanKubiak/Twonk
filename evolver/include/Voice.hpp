/// @file
/// @brief One Evolver voice: four oscillators into a stereo analog path.
#pragma once

#include "Config.hpp"
#include "Env.hpp"
#include "Filter.hpp"
#include "Lfo.hpp"
#include "Osc.hpp"
#include "Patch.hpp"
#include "PpgTable.hpp"
#include "Wavetable.hpp"

#include <cstdint>

namespace evolver {

/// @brief A single voice, which is what one chained Evolver amounts to.
///
/// The stereo path is the point of the instrument and so it is the shape of
/// this class: the oscillator mix is summed once, then each side gets its own
/// filter and amplifier, and the two sides are what leave. Anything that
/// collapses them to mono has thrown away the thing being simulated.
class Voice {
public:
    /// @brief Prepare the voice.
    /// @param fs sample rate in Hz.
    /// @param bank the Prophet VS waveshapes, which must outlive the voice.
    /// @param ppg the PPG-style tables, which must outlive the voice.
    void init(float fs, const WaveBank* bank, const PpgTable* ppg);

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

    /// @brief Release the note, if it is the one sounding.
    /// @param note MIDI note number.
    void noteOff(std::uint8_t note);

    /// @brief Render a block into the stereo buses.
    /// @param[out] left receives @p frames samples, added to nothing.
    /// @param[out] right receives @p frames samples.
    /// @param frames how many samples to render.
    /// @note Realtime-safe: no allocation, no locks.
    void renderBlock(float* left, float* right, int frames);

    /// @brief Whether the voice is still sounding.
    /// @return true until the amplifier envelope has finished releasing.
    bool active() const { return sounding; }

    /// @brief Which note the voice holds.
    /// @return the MIDI note number, meaningless when not @ref active.
    std::uint8_t note() const { return heldNote; }

private:
    /// @brief What the control rate works out and the sample loop then uses.
    struct Controls {
        float increment[oscCount] = {0.0f, 0.0f, 0.0f, 0.0f};
        float cutoffHz = 1000.0f;
        float amp = 0.0f;
        float panLeft = 0.7f;
        float panRight = 0.7f;
    };

    /// @brief Work out the per-block controls.
    /// @param frames how many samples the block covers.
    /// @return the controls for this block.
    Controls updateControls(int frames);

    /// @brief One digital oscillator's sample, whichever mode it is in.
    /// @param which 0 or 1, for oscillators 1 and 2.
    /// @param increment phase increment per sample, in turns.
    /// @return a sample in [-1, 1].
    float renderDigital(int which, float increment);

    Patch patchData;
    const WaveBank* waves = nullptr;
    const PpgTable* ppgWaves = nullptr;

    float fs = 44100.0f;
    DigitalOsc digital[2];
    Osc analog[2];
    Filter filterLeft;
    Filter filterRight;
    Env filterEnv;
    Env vcaEnv;
    Env env3;
    Lfo lfo[lfoCount];

    std::uint8_t heldNote = 60;
    float velocity = 1.0f;
    bool sounding = false;
    float baseHz = 261.63f;     ///< the played note, before per-oscillator tuning
};

}  // namespace evolver
