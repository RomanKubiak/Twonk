#pragma once

#include "DrumSynth.hpp"
#include "Sequencer.hpp"

/// @file TrackParams.hpp
/// @brief Where each track's parameters sit in the @ref Parameters list.

/// @brief The layout of the parameter list: index 0 is the tempo, then each track's block.
///
/// Every block starts with the parameters all tracks have. The blocks follow the pool: the
/// alternating sampler and drum synth blocks, the MIDI tracks, the sampler tracks after them, the drum machines'.
namespace trackparams {

/// @brief What every track has. The MIDI out: where its steps also go as notes (a
///        MidiHub destination; OFF on the audio tracks unless chosen), on which channel, at
///        which note.
enum Common { pLength, pDivision, pMute, pOutput, pLevel, pPan, pSolo, pMidiDest, pMidiChannel, pMidiNote, pCommonCount };

/// @brief What follows on a MIDI track: the velocity of a full-level step and how long a note
///        holds, as a share of its step.
enum Midi { pMidiVelocity = pCommonCount, pMidiGate, pMidiCount };

/// @brief What follows on a sampler track.
enum Sampler {
    pMachine = pCommonCount, pSound, pVelocity,  ///< Selection; the velocity picks the variation.
    pFilter, pCutoff, pReso,                     ///< Filter (OFF/LP/HP/BP, cutoff, resonance).
    pEnvA, pEnvD, pEnvS, pEnvR,                  ///< Amp envelope.
    pSamplerCount,
};

/// @brief What follows on a drum machine's track: how hard a full-level step hits.
enum MachineSound { pMachineVelocity = pCommonCount, pMachineCount };

/// @brief What follows on a drum synth track: the preset, then one per @ref DrumSynth::Param.
enum Drum { pPreset = pCommonCount, pSynth, pDrumCount = pSynth + DrumSynth::paramCount };

/// @brief Index of parameter @p which of track @p track (blocks follow the pool's kinds).
inline int trackParamIndex(int track, int which)
{
    constexpr int group = Sequencer::groupSize;
    constexpr int pair = group * (pSamplerCount + pDrumCount);  // one sampler block and one drum synth block
    constexpr int audio = 1 + (Sequencer::audioPoolSize / (2 * group)) * pair;   // past the alternating blocks
    if (track >= Sequencer::machineBase)   // after all of those
        return audio + Sequencer::capacity * pMidiCount + Sequencer::extraSamplers * pSamplerCount + (track - Sequencer::machineBase) * pMachineCount + which;
    if (track >= Sequencer::extraSamplerBase)   // after the MIDI tracks
        return audio + Sequencer::capacity * pMidiCount + (track - Sequencer::extraSamplerBase) * pSamplerCount + which;
    if (track >= Sequencer::midiBase)
        return audio + (track - Sequencer::midiBase) * pMidiCount + which;
    const int inPair = track % (2 * group);
    const int base = (track / (2 * group)) * pair +
                     (inPair < group ? inPair * pSamplerCount : group * pSamplerCount + (inPair - group) * pDrumCount);
    return 1 + base + which;
}

}  // namespace trackparams
