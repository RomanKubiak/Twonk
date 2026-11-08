#pragma once

#include "DrumSynth.hpp"
#include "Sequencer.hpp"

/// @file TrackParams.hpp
/// @brief Where each track's parameters sit in the @ref Parameters list.

/// @brief The layout of the parameter list: index 0 is the tempo, then each track's block.
///
/// Every block starts with the parameters all tracks have. The sampler tracks come first, then the
/// drum synth tracks.
namespace trackparams {

/// @brief What every track has.
enum Common { pLength, pDivision, pMute, pOutput, pLevel, pPan, pSolo, pCommonCount };

/// @brief What follows on a sampler track.
enum Sampler {
    pMachine = pCommonCount, pSound, pVelocity,  ///< Selection; the velocity picks the variation.
    pFilter, pCutoff, pReso,                     ///< Filter (OFF/LP/HP/BP, cutoff, resonance).
    pEnvA, pEnvD, pEnvS, pEnvR,                  ///< Amp envelope.
    pSamplerCount,
};

/// @brief What follows on a drum synth track: the preset, then one per @ref DrumSynth::Param.
enum Drum { pPreset = pCommonCount, pSynth, pDrumCount = pSynth + DrumSynth::paramCount };

/// @brief Index of parameter @p which of track @p track.
inline int trackParamIndex(int track, int which)
{
    constexpr int samplers = Sequencer::samplerTracks;
    const int base = track < samplers ? track * pSamplerCount : samplers * pSamplerCount + (track - samplers) * pDrumCount;
    return 1 + base + which;
}

}  // namespace trackparams
