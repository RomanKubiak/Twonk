#pragma once

#include "CORE/Parameters.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class ChannelMixer;
class InstrumentCell;
namespace cell { struct Transport; }

/// @file DrumSynth.hpp
/// @brief The synthesized drum voices played by the DRUMSYNTH tracks.

/// @brief One monophonic synth voice per track, built for drum sounds, in one of seven models.
///
/// MODEL picks how a track's voice is made: ATTACK, a sound of the Waldorf RackAttack (see
/// @ref RackDrum); BLAST, one voice of the Twisted Electrons Blast Beats - an OPL3 rhythm
/// instrument with the device's effects (see @ref BlastDrum); GEONKICK, geonkick's percussion
/// synthesis; WEIRDDRUMS, the WeirdDrums voice; BELL, Nijimon Bell's cowbell; MESH, a physically
/// modelled drum; or ACOUSTIC, a real kit's drums resynthesised from their measured modes. Each model has its own parameters; the others'
/// are kept, unused. The ATTACK parameters are the RackAttack's own 0..127 values.
///
/// Every model runs as a cell (@ref cellProgram), a process of its own
/// for each voice that plays it: a voice is a cell while its track is in use (@ref setVoiceActive)
/// and that model is chosen. A model switched away from rings out in its cell, which then stops.
/// The hits go over the cell's MIDI ring at their own frames (cell/Drum.hpp).
///
/// @ref setParam and @ref setVoiceActive are safe from any thread. @ref hit, @ref begin and
/// @ref end run only on the audio thread and never allocate.
class DrumSynth {
public:
    static constexpr int voiceCount = 16; ///< One voice per drum synth track.
    static constexpr int geonkickControls = 172;   ///< GEONKICK's controls (src/DRUMS/GEONKICK, Geonkick::controlCount)
    static constexpr int weirdDrumsControls = 16;  ///< WEIRDDRUMS' (src/DRUMS/WEIRDDRUMS, WeirdDrums::controlCount)
    static constexpr int bellControls = 6;         ///< BELL's (src/DRUMS/NIJIMONBELL, NijimonBell::controlCount)
    static constexpr int meshControls = 21;        ///< MESH's (src/DRUMS/MESHDRUM, MeshDrum::controlCount)
    static constexpr int acousticControls = 17;    ///< ACOUSTIC's (src/DRUMS/ACOUSTICDRUM, AcousticDrum::controlCount)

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
        // GEONKICK: the cell's controls in its order (globals, the three layers, the nine oscillators)
        gkFirst,
        gkLast = gkFirst + geonkickControls - 1,
        // WEIRDDRUMS: the same
        wdFirst,
        wdLast = wdFirst + weirdDrumsControls - 1,
        // BELL: Nijimon Bell's five knobs, then TUNE
        nbBite,
        nbDecay,
        nbTone,
        nbDrive,
        nbGain,
        nbTune,
        // MESH: the exciter, the body's modes, the mesh, their coupling, the output (MeshDrum's order)
        pmFirst,
        pmLast = pmFirst + meshControls - 1,
        // ACOUSTIC: the drum, how it is struck, its shell, its wires, the output (AcousticDrum's order)
        acFirst,
        acLast = acFirst + acousticControls - 1,
        paramCount,
    };

    /// @brief How a parameter's value maps to what it controls.
    enum class Curve {
        plain,        ///< Shown as a percentage of its range, or as a whole number or option.
        frequency,    ///< Exponential, from @ref ParamInfo::low to @ref ParamInfo::high Hz.
        ratio,        ///< Exponential frequency ratio, between the same bounds.
        seconds,      ///< Cubic time up to @ref ParamInfo::high seconds.
        openSeconds,  ///< As `seconds`, except the top of the range never decays.
        semitones,    ///< Linear, -1..1 is -@ref ParamInfo::high..+@ref ParamInfo::high semitones.
        octaves,      ///< Linear, -1..1 is -@ref ParamInfo::high..+@ref ParamInfo::high octaves.
        openSteps,    ///< A whole number whose top value never decays.
        rack,         ///< A RackAttack value, 0..127; @ref ParamInfo::low is its RackDrum::Display.
    };

    /// @brief The models a voice can be made with (values of @ref model).
    enum Model : int { modelAttack, modelBlast, modelGeonkick, modelWeirdDrums, modelBell, modelMesh, modelAcoustic, modelCount };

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

    /// @brief The program of model @p model's cell; as the two below, @p model is brought within the range.
    static const char* cellProgram(int model);
    /// @brief The first of the model's parameters.
    static int firstParam(int model);
    /// @brief How many it has: they follow one another from @ref firstParam.
    static int controlCount(int model);
    /// @brief The model whose parameter @p param is, or -1 (MODEL itself).
    static int modelOf(int param);
    /// @brief What the cell is sent for @p value of @p param: ATTACK and BLAST their values as they
    ///        are, GEONKICK and WEIRDDRUMS a choice as its index, a curve in its unit (Hz, seconds,
    ///        semitones: @ref physical), the rest as they are.
    static float cellValue(int param, float value);

    /// @brief Set a sound parameter of a voice. Any thread.
    void setParam(int voice, int param, float value);
    /// @brief Whether voice @p voice's track is in use: its model's cell runs only then. Any thread.
    void setVoiceActive(int voice, bool active);
    /// @brief Every voice's cell of every model, for the cell rack to start, stop and list.
    std::vector<InstrumentCell*> cells();

    /// @brief Strike a voice at @p frame of the next @ref begin block. Audio thread.
    ///
    /// Within a block the hits of one voice must come in non-decreasing @p frame order.
    void hit(int voice, const Hit& hit, unsigned int frame);

    /// @brief Hold parameter @p param of a voice at @p value (as @ref setParam takes it) from @p frame of the next
    ///        @ref begin block for @p frames. The cells read their controls once a block, so it is held for the
    ///        whole of the block it begins in, and let go for the one it ends in. Audio thread.
    void lock(int voice, int param, float value, unsigned int frame, std::uint32_t frames);

    /// @brief Send each voice through @p mixer as its drum synth track (not owned). Before start.
    void setMixer(ChannelMixer* mixer);

    /// @brief Hand this block's hits and controls to the cells, which render it meanwhile. Audio thread.
    void begin(unsigned int frameCount, const cell::Transport& transport);
    /// @brief Add every voice to the interleaved output, each through its track, waiting for the
    ///        cells until @p deadlineNs (CellHost::nowNs). Audio thread.
    void end(float* output, unsigned int frameCount, unsigned int channels, std::int64_t deadlineNs);

private:
    struct Impl;                 ///< Hides the voices.
    std::unique_ptr<Impl> impl;  ///< Opaque voice state.
};
