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
/// MODEL picks how a track's voice is made: ATTACK, a sound of the Waldorf RackAttack (see
/// @ref RackDrum), or BLAST, one voice of the Twisted Electrons Blast Beats - an OPL3 rhythm
/// instrument with the device's effects (see @ref BlastDrum). Each model has its own parameters;
/// the other's are kept, unused. The ATTACK parameters are the RackAttack's own 0..127 values.
///
/// @ref setParam is safe from any thread. @ref hit and @ref render
/// run only on the audio thread and never allocate.
class DrumSynth {
public:
    static constexpr int voiceCount = 16; ///< One voice per drum synth track.

    /// @brief The sound parameters of a voice.
    enum Param : int {
        // ATTACK: the RackAttack sound, in the device's order - oscillator 1 with its FM, oscillator 2
        raO1Shape, raO1Pitch, raO1Fine, raO1Start, raO1PitchMod, raO1PitchCtl, raO1PitchSrc, raO1PitchCtlSrc,
        raFm, raFmMod, raFmCtl, raFmSrc, raFmCtlSrc,
        raO2Shape, raO2Pitch, raO2Fine, raO2Start, raO2PitchMod, raO2PitchCtl, raO2PitchSrc, raO2PitchCtlSrc,
        // the mixer and the crack modulator
        raMix1, raMix2, raRing, raO2Mod, raO2Ctl, raO2Src, raO2CtlSrc, raCrackMix, raCrackSpeed, raCrackLength,
        // the filter
        raFilterType, raCutoff, raReso, raDrive, raKeytrack,
        raCut1Mod, raCut1Ctl, raCut1Src, raCut1CtlSrc, raCut2Mod, raCut2Ctl, raCut2Src, raCut2CtlSrc,
        // the amplifier
        raVolume, raVolMod, raVolSrc, raPan, raPanMod, raPanCtl, raPanSrc, raPanCtlSrc,
        // the envelopes (2 is the amplifier's) and the LFOs
        raE1Attack, raE1Decay, raE1Sustain, raE1Release, raE1Shape,
        raE2Attack, raE2Decay, raE2Sustain, raE2Release, raE2Shape,
        raL1Speed, raL1Shape, raL1Sync, raL1OneShot, raL2Speed, raL2Shape, raL2Sync, raL2Mod, raL2CtlSrc,
        raTranspose,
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
        rack,         ///< A RackAttack value, 0..127; @ref ParamInfo::low is its RackDrum::Display.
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
    /// @brief The tempo the ATTACK model's synced LFOs follow, in BPM. Any thread.
    void setTempo(float bpm);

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
