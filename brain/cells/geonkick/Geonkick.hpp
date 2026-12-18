#pragma once

#include <atomic>
#include <cstdint>

struct geonkick;

/// @file Geonkick.hpp
/// @brief Geonkick's percussion synthesis (cells/geonkick/upstream, GPL-3.0) behind the interface
///        an instrument cell wants (cells/runtime/Instrument.hpp).
///
/// Geonkick is not a voice that is rendered as it sounds. Changing a parameter re-synthesises the
/// whole hit into a buffer on a worker thread of its own, and playing a note plays that buffer back.
/// That suits a cell well - the audio thread only reads a finished buffer - but it decides the shape
/// of this class: a setter is a re-synthesis, so @ref set only passes a value on when it has really
/// moved. The core writes every control into the panel block every block, and the cell runtime hands
/// all of them over every block, so without that guard every block would re-render the hit.
///
/// What is not here: the envelopes. Geonkick's sound is mostly the shape of its amplitude and
/// frequency envelopes, which are lists of points, and the cell ABI carries values rather than
/// curves (@ref cell::ParamInfo). Envelopes therefore come from presets, not from the knobs, and a
/// control changes what a preset set rather than drawing it afresh.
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
    };

    /// @brief What a control is, as the core needs it to host this as a cell (@ref SynthCell).
    struct Spec {
        const char* key;    ///< stable name, for saving and for binding
        const char* name;   ///< short name for the screen
        int positions;      ///< 0 for a knob, otherwise how many places a switch has
        float def;          ///< where it starts, as a panel value in 0 to 1
    };

    /// @brief The description of control @p c; out of range gives the first.
    ///
    /// Built rather than written out: there are nine oscillators with the same thirteen controls
    /// each, and a table of a hundred and seventy-two lines would be a hundred and seventy-two
    /// chances to put one in the wrong row.
    static const Spec& spec(int c);

    Geonkick();
    ~Geonkick();
    Geonkick(const Geonkick&) = delete;
    Geonkick& operator=(const Geonkick&) = delete;

    /// @brief Makes the synthesiser for this rate; called again for a new rate.
    void prepare(unsigned int sampleRate);

    /// @brief Sets control @p index, and only passes it on when the value has really moved.
    void set(int index, float value);

    void noteOn(std::uint8_t note, std::uint8_t velocity);
    void noteOff(std::uint8_t note);
    void allNotesOff();

    /// @brief Fills @p left and @p right; false when it made no sound, which lets the cell runtime
    ///        clear the block instead.
    bool render(float* left, float* right, unsigned int frames);

    /// @brief The transport, which geonkick does not use: a hit is a hit, whatever the beat.
    void setTransport(double beat, double beatsPerFrame, bool running);

    bool gateShown() const { return sounding; }

    /// @brief Geonkick has no sequencer of its own; the brain's steps play it.
    void sqReset() {}
    void sqAdvance() {}
    void sqJump(int) {}
    int sqStepShown() const { return 0; }
    bool sqHaltedShown() const { return false; }

    /// @brief POWER, which the cell runtime drives.
    std::atomic<bool> on{true};

private:
    /// @brief Passes a control on to geonkick; @p index is one of @ref controlCount.
    void apply(int index, float value);

    struct geonkick* kick = nullptr;
    unsigned int rate = 0;
    float held[controlCount];
    bool known = false;        ///< whether @ref held has been filled in once
    bool sounding = false;
    int playingKey = -1;
};
