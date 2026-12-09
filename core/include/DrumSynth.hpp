#pragma once

#include "Parameters.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class ChannelMixer;

/// @file DrumSynth.hpp
/// @brief The synthesized drum voices played by the DRUMSYNTH tracks.

/// @brief One monophonic synth voice per track, built for drum sounds, in one of two models.
///
/// MODEL picks how a track's voice is made: ATTACK, the signal path below, or BLAST, one voice
/// of the Twisted Electrons Blast Beats - an OPL3 rhythm instrument with the device's effects
/// (see @ref BlastDrum). Each model has its own parameters; the other's are kept, unused.
///
/// Signal path of an ATTACK voice:
///
///     FM modulator -> oscillator -> ring mod -> tone decay --+
///                                                            +-> filter -> amp ADSR -> + click -> drive
///     noise (with bursts) -> tone control -> noise decay ----+
///
/// The amp and pitch envelopes always finish attack and decay; the sustain then holds for the
/// length of the gate (the step) and the release follows.
///
/// @ref setParam is safe from any thread. @ref hit and @ref render
/// run only on the audio thread and never allocate.
class DrumSynth {
public:
    static constexpr int voiceCount = 16; ///< One voice per drum synth track.

    /// @brief The sound parameters of a voice.
    enum Param : int {
        oscShape, oscPitch, oscLevel, oscDecay,
        pitchAmount, pitchAttack, pitchDecay, pitchSustain, pitchRelease,
        ampAttack, ampDecay, ampSustain, ampRelease,
        fmShape, fmRatio, fmAmount, fmDecay, fmFeedback,
        ringShape, ringRatio, ringAmount,
        noiseType, noiseLevel, noiseTone, noiseDecay, noiseBursts, noiseGap,
        click,
        filterType, filterCutoff, filterReso, filterEnv, filterDecay,
        drive,
        model,
        // BLAST: the sounding operator, then the second one (BD modulator, HAT / CYM partner)
        bbInstrument, bbLevel, bbWave, bbMult, bbTune, bbFall, bbAttack, bbDecay,
        bbModLevel, bbModWave, bbModMult, bbModTune, bbModFall, bbModAttack, bbModDecay, bbFeedback,
        // BLAST effects
        bbBend, bbTremRate, bbTremDepth, bbTremShape, bbVibRate, bbVibDepth, bbVibShape, bbDrill, bbFreeze, bbWiggle,
        paramCount,
    };

    /// @brief How a parameter's value maps to what it controls.
    enum class Curve {
        plain,        ///< Shown as a percentage of its range, or as a whole number or option.
        frequency,    ///< Exponential, from @ref ParamInfo::low to @ref ParamInfo::high Hz.
        ratio,        ///< Exponential frequency ratio, between the same bounds.
        seconds,      ///< Cubic time up to @ref ParamInfo::high seconds.
        openSeconds,  ///< As @ref seconds, except the top of the range never decays.
        semitones,    ///< Linear, -1..1 is -@ref ParamInfo::high..+@ref ParamInfo::high semitones.
        octaves,      ///< Linear, -1..1 is -@ref ParamInfo::high..+@ref ParamInfo::high octaves.
        openSteps,    ///< A whole number whose top value never decays.
    };

    /// @brief The models a voice can be made with (values of @ref model).
    enum Model : int { modelAttack, modelBlast };

    /// @brief What a parameter is: enough to register it and to show it.
    struct ParamInfo {
        const char* id;                    ///< Last part of the parameter's id.
        const char* label;                 ///< Short name for the screen.
        ParamKind kind;                    ///< Value type.
        float min;                         ///< Lowest value.
        float max;                         ///< Highest value.
        float def;                         ///< Value of a voice that has not been set up.
        Curve curve;                       ///< How the value maps to what it controls.
        float low;                         ///< Curve's lower bound.
        float high;                        ///< Curve's upper bound.
        std::vector<std::string> options;  ///< Choices, for @ref ParamKind::option.
    };

    /// @brief One hit, with the settings of the step that fired it.
    struct Hit {
        float level = 1.0f;      ///< Level in [0, 1].
        float pitch = 0.0f;      ///< Pitch offset, semitones.
        float cutoff = 0.0f;     ///< Offset of the filter cutoff, in [-1, 1] of its range.
        float reso = 0.0f;       ///< Offset of the resonance, in [-1, 1] of its range.
        float decay = 0.0f;      ///< Offset of the decays, in [-1, 1] of their range.
        std::uint32_t gate = 0;  ///< Frames the sustain holds for.
    };

    DrumSynth();
    ~DrumSynth();
    DrumSynth(const DrumSynth&) = delete;
    DrumSynth& operator=(const DrumSynth&) = delete;

    /// @brief What parameter @p param is.
    static const ParamInfo& info(int param);
    /// @brief The value of @p param that gives @p physical (Hz, seconds, ratio, semitones, octaves).
    static float valueFor(int param, float physical);
    /// @brief What @p value of @p param stands for: Hz, seconds, a ratio, semitones or octaves.
    static float physical(int param, float value);
    /// @brief Write @p value of @p param as short text, such as "48Hz" or "120ms".
    static void valueText(int param, float value, char* out, std::size_t size);

    /// @brief Set the output sample rate, while the audio device is stopped.
    void setSampleRate(unsigned int rate);

    /// @brief Set a sound parameter of a voice. Any thread.
    void setParam(int voice, int param, float value);

    /// @brief Strike a voice at @p frame of the next @ref render block. Audio thread.
    ///
    /// Within a block the hits of one voice must come in non-decreasing @p frame order.
    void hit(int voice, const Hit& hit, unsigned int frame);

    /// @brief Send each voice through @p mixer as its drum synth track (not owned). Before start.
    void setMixer(ChannelMixer* mixer);

    /// @brief Add every voice to the interleaved output. Audio thread.
    void render(float* output, unsigned int frameCount, unsigned int channels);

private:
    struct Impl;                 ///< Hides the voices.
    std::unique_ptr<Impl> impl;  ///< Opaque voice state.
};
