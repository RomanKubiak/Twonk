#pragma once

#include "cell/Drum.hpp"

#include <cstdint>
#include <vector>

struct geonkick;

/// @file Geonkick.hpp
/// @brief Geonkick's percussion synthesis (cells/geonkick/upstream, GPL-3.0) behind the interface
///        a drum cell wants (cells/runtime/Drum.hpp).
///
/// Geonkick is not a voice that is rendered as it sounds. Changing a parameter re-synthesises the
/// whole hit into a buffer on a worker thread of its own, and playing a note plays that buffer back.
/// That suits a cell well - the audio thread only reads a finished buffer - but it decides the shape
/// of this class: a setter is a re-synthesis, so @ref set only passes a value on when it has really
/// moved. The core writes every control into the panel block every block, and the cell runtime hands
/// all of them over every block, so without that guard every block would re-render the hit.
///
/// The envelopes are not controls. Geonkick's sound is mostly the shape of its envelopes, which are
/// lists of points, and the cell ABI carries values rather than curves (@ref cell::ParamInfo). So
/// they come with a preset: @ref gPreset names one of the factory presets built in (Shapes.inc,
/// made by tools/geonkick_presets.py), whose envelopes, FM amounts, noise seeds and samples are
/// loaded when it changes; the knobs then scale what it drew, as upstream's do.
///
/// One instrument, one stereo pair: geonkick is a kit of sixteen with sixteen outputs, and a cell is
/// one voice in one slot (@ref cell::maxInstances, @ref cell::maxChannelsOut), which is also how the
/// drum tracks are built - a voice to a track.
class Geonkick {
public:
    /// @brief Layers, and oscillators within a layer, as geonkick counts them.
    static constexpr int layers = 3;
    static constexpr int oscPerLayer = 3;   ///< GKICK_OSC_GROUP_SIZE
    static constexpr int oscillators = layers * oscPerLayer;

    /// @brief Where each run of controls starts. Laid out in runs so a control's number does not
    ///        move when a later one is added.
    enum Layout : int {
        globalBase = 0,
        globalCount = 16,
        layerBase = globalBase + globalCount,    ///< 16
        layerStride = 4,
        oscBase = layerBase + layers * layerStride,   ///< 28
        oscStride = 16,
        controlCount = oscBase + oscillators * oscStride,   ///< 172
    };

    /// @brief The controls come as the core keeps them (DrumSynth, gk.*): a switch or a choice as
    ///        its index, a frequency in Hz, a length in seconds, a pitch in semitones, the rest in 0..1.
    ///
    /// @brief The global controls, from @ref globalBase.
    enum Global : int {
        gLength = 0,      ///< how long the hit is, seconds
        gAmplitude,
        gLimiter,
        gFilterOn,
        gFilterType,      ///< low, high, band
        gFilterCutoff,    ///< Hz
        gFilterQ,
        gDistortionOn,
        gDistortionDrive,
        gDistortionIn,
        gDistortionOut,
        gPlaybackMode,    ///< full length, note off, cut
        gHumanizeVelocity,
        gHumanizeTiming,
        gDistortionType,  ///< gkick_distortion_type
        gPreset,          ///< the preset whose shape is loaded (Shapes.inc, 1-based), 0 geonkick's defaults
    };

    /// @brief A layer's controls, from @ref layerBase + layer * @ref layerStride.
    enum LayerControl : int { lOn = 0, lAmplitude };

    /// @brief An oscillator's controls, from @ref oscBase + osc * @ref oscStride.
    enum OscControl : int {
        oOn = 0,
        oFunction,        ///< sine, square, triangle, saw, white, pink, brownian, sample
        oAmplitude,
        oFrequency,       ///< Hz
        oPhase,
        oPitchShift,      ///< semitones
        oNoiseDensity,
        oFilterOn,
        oFilterType,
        oFilterCutoff,    ///< Hz
        oFilterQ,
        oDistortionOn,
        oDistortionDrive,
        oFm,              ///< frequency-modulates the next oscillator up
    };

    Geonkick();
    ~Geonkick();
    Geonkick(const Geonkick&) = delete;
    Geonkick& operator=(const Geonkick&) = delete;

    /// @brief Makes the synthesiser for this rate; called again for a new rate.
    void prepare(unsigned int sampleRate);

    /// @brief Sets control @p index, and only passes it on when the value has really moved.
    void set(int index, float value);

    /// @brief Once a block, before any of it sounds: nothing to do, a hit is a hit.
    void block(double /*tempo*/, bool /*hits*/) {}
    static constexpr bool gateWithHit = false;   ///< it lets go by a release

    /// @brief Strikes: the key 69 + the hit's pitch (the output is tuned, so a key is a pitch), as
    ///        hard as its level.
    void hit(const cell::DrumHit& h);
    /// @brief The gate has run out: the key is let go (heard in NOTE OFF playback).
    void release();
    void silence();

    /// @brief Fills @p left and @p right; false when it made no sound, which lets the cell runtime
    ///        clear the block instead.
    bool render(float* left, float* right, unsigned int frames);

private:
    /// @brief Passes a control on to geonkick; @p index is one of @ref controlCount.
    void apply(int index, float value);
    /// @brief Loads preset @p number's shape (0: geonkick's own defaults, as @ref prepare found them).
    void loadShape(int number);

    /// @brief One envelope as geonkick had it when made: @ref loadShape starts from these.
    struct Envelope {
        int owner;   ///< an oscillator, or @ref oscillators for the kick
        int type;    ///< geonkick_envelope_type
        std::vector<float> points;   ///< x, y, control, x, y, control...
    };
    std::vector<Envelope> defaults;
    int shape = 0;   ///< the shape loaded
    struct geonkick* kick = nullptr;
    unsigned int rate = 0;
    float held[controlCount];
    std::vector<float> scratch = std::vector<float>(4096);   ///< where the pairs that are not ours go
    bool known = false;        ///< whether @ref held has been filled in once
    bool sounding = false;
    int playingKey = -1;
};
