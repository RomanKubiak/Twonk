#include "SynthPresets.hpp"

#include "ParamInfo.hpp"

#include <array>

/// @file SynthPresets.cpp
/// @brief The table of presets.

namespace {

using P = odyssey::Param;
using S = SynthPreset::Setting;
using M = SynthPreset::Mod;
using Src = odyssey::ModSrc;

// Option indices, named so the tables read as the panel does.
constexpr float sawWave = 0.0f, pulseWave = 1.0f, triWave = 2.0f;
constexpr float lfoTri = 1.0f, lfoSquare = 2.0f;
constexpr float vcf12 = 0.0f, vcf24rev2 = 1.0f, vcf24rev3 = 2.0f;
constexpr float duo = 1.0f;
constexpr float adsrVca = 1.0f;
constexpr float driveRat = 4.0f, driveMuff = 5.0f, driveFold = 6.0f;
constexpr float shFromLfo = 0.0f;

// --- PAD ---------------------------------------------------------------------
// Two detuned saws, slow either end, the 24 dB filter kept low, and the LFO on
// both pulse widths so it moves while it is held.
constexpr S padSet[] = {
    {P::vco1Wave, sawWave}, {P::vco1Mix, 0.0f}, {P::mixVco1, 0.75f},
    {P::vco2Wave, sawWave}, {P::vco2Mix, 0.0f}, {P::mixVco2, 0.75f}, {P::vco2Tune, 0.12f},
    {P::subLevel, 0.25f},
    {P::cutoff, 900.0f}, {P::reso, 0.25f}, {P::kbdTrack, 0.4f}, {P::vcfType, vcf24rev3},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.9f}, {P::adsrD, 1.2f}, {P::adsrS, 0.75f}, {P::adsrR, 2.0f},
    {P::lfoRate, 0.25f}, {P::lfoWave, lfoTri},
    {P::outLevel, 0.7f}, {P::sendChorus, 0.6f}, {P::sendDelay, 0.25f},
};
constexpr M padMods[] = {
    {SynthPatches::slotVco1Pwm, Src::lfo, 0.35f},
    {SynthPatches::slotVco2Pwm, Src::lfo, -0.3f},
    {SynthPatches::slotCutoff, Src::adsr, 0.25f},
};

// --- PLUCK -------------------------------------------------------------------
// The envelope on the cutoff is the whole patch: a short decay to a closed
// filter, no sustain, so it is all attack.
constexpr S pluckSet[] = {
    {P::vco1Wave, sawWave}, {P::mixVco1, 0.9f},
    {P::vco2Wave, pulseWave}, {P::vco2Mix, 1.0f}, {P::mixVco2, 0.35f}, {P::vco2Tune, -0.08f},
    {P::cutoff, 260.0f}, {P::reso, 0.55f}, {P::kbdTrack, 0.7f}, {P::vcfType, vcf24rev2},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.002f}, {P::adsrD, 0.22f}, {P::adsrS, 0.0f}, {P::adsrR, 0.18f},
    {P::outLevel, 0.8f}, {P::sendDelay, 0.3f},
};
constexpr M pluckMods[] = {
    {SynthPatches::slotCutoff, Src::adsr, 0.8f},
};

// --- DUO RING ----------------------------------------------------------------
// The reason for duophony on this instrument. Two keys take a VCO each, and the
// ring modulator sits across their squares - so the interval you play is what
// you hear, not a fixed timbre. Play thirds and fifths against seconds.
constexpr S duoRingSet[] = {
    {P::duoMode, duo},
    {P::vco1Wave, pulseWave}, {P::vco1Mix, 1.0f}, {P::mixVco1, 0.35f},
    {P::vco2Wave, pulseWave}, {P::vco2Mix, 1.0f}, {P::mixVco2, 0.35f},
    {P::ring, 0.8f},
    {P::cutoff, 3000.0f}, {P::reso, 0.2f}, {P::kbdTrack, 0.3f}, {P::vcfType, vcf12},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.01f}, {P::adsrD, 0.4f}, {P::adsrS, 0.6f}, {P::adsrR, 0.4f},
    {P::outLevel, 0.65f}, {P::sendDelay, 0.2f},
};
constexpr M duoRingMods[] = {
    {SynthPatches::slotCutoff, Src::adsr, 0.3f},
};

// --- SWEEP -------------------------------------------------------------------
// A slow LFO across a resonant filter, to hear the cutoff move. This is the one
// to load if a sweep is not audible: if this moves, the filter and the matrix
// are fine and the fault is upstream.
constexpr S sweepSet[] = {
    {P::vco1Wave, sawWave}, {P::mixVco1, 0.8f},
    {P::vco2Wave, sawWave}, {P::mixVco2, 0.5f}, {P::vco2Tune, 0.1f},
    {P::cutoff, 400.0f}, {P::reso, 0.8f}, {P::kbdTrack, 0.2f}, {P::vcfType, vcf24rev3},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.01f}, {P::adsrD, 0.5f}, {P::adsrS, 0.9f}, {P::adsrR, 0.5f},
    {P::lfoRate, 0.35f}, {P::lfoWave, lfoTri},
    {P::outLevel, 0.7f},
};
constexpr M sweepMods[] = {
    {SynthPatches::slotCutoff, Src::lfo, 0.75f},
};

// --- SAMPLE & HOLD -----------------------------------------------------------
// The S&H clocked from the LFO, stepping the cutoff. Its lag is up a little, so
// the steps glide rather than jump - the 33k into the filter's mixer against
// everything else's 100k means it has more authority here than the LFO does.
constexpr S shSet[] = {
    {P::vco1Wave, pulseWave}, {P::vco1Mix, 1.0f}, {P::vco1Pw, 0.35f}, {P::mixVco1, 0.8f},
    {P::noise, 0.1f},
    {P::cutoff, 500.0f}, {P::reso, 0.7f}, {P::kbdTrack, 0.3f}, {P::vcfType, vcf24rev2},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.005f}, {P::adsrD, 0.3f}, {P::adsrS, 0.7f}, {P::adsrR, 0.3f},
    {P::lfoRate, 7.0f}, {P::lfoWave, lfoSquare},
    {P::shSrc, shFromLfo}, {P::shLag, 0.35f},
    {P::outLevel, 0.7f}, {P::sendDelay, 0.3f},
};
constexpr M shMods[] = {
    {SynthPatches::slotCutoff, Src::sh, 0.6f},
};

// --- SYNC LEAD ---------------------------------------------------------------
// VCO2 hard-synced to VCO1 with the envelope sweeping VCO2's pitch: the sync
// tear. Through the RAT, which has the gain to make it bite.
constexpr S syncSet[] = {
    {P::vco1Wave, sawWave}, {P::mixVco1, 0.2f},
    {P::vco2Wave, sawWave}, {P::mixVco2, 0.9f}, {P::vco2Sync, 1.0f}, {P::vco2Tune, 7.0f},
    {P::cutoff, 6000.0f}, {P::reso, 0.15f}, {P::kbdTrack, 0.5f}, {P::vcfType, vcf12},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.004f}, {P::adsrD, 0.6f}, {P::adsrS, 0.5f}, {P::adsrR, 0.3f},
    {P::driveModel, driveRat}, {P::driveAmt, 0.55f}, {P::driveTone, 0.7f}, {P::driveLevel, 0.8f},
    {P::outLevel, 0.6f}, {P::sendDelay, 0.25f},
};
constexpr M syncMods[] = {
    {SynthPatches::slotVco2Fm, Src::adsr, 0.5f},
};

// --- MUFF BASS ---------------------------------------------------------------
// The sub an octave down into the Big Muff, filter low. The tone control is
// centred, which on a Muff is the scooped setting - back it off either way for
// more level.
constexpr S bassSet[] = {
    {P::vco1Wave, sawWave}, {P::mixVco1, 0.8f},
    {P::subOct, 0.0f}, {P::subLevel, 0.9f},
    {P::cutoff, 420.0f}, {P::reso, 0.3f}, {P::kbdTrack, 0.6f}, {P::vcfType, vcf24rev2},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.003f}, {P::adsrD, 0.35f}, {P::adsrS, 0.55f}, {P::adsrR, 0.2f},
    {P::driveModel, driveMuff}, {P::driveAmt, 0.7f}, {P::driveTone, 0.35f}, {P::driveLevel, 0.7f},
    {P::outLevel, 0.75f},
};
constexpr M bassMods[] = {
    {SynthPatches::slotCutoff, Src::adsr, 0.35f},
};

// --- FOLDER ------------------------------------------------------------------
// A triangle into the wavefolder, with the LFO on the fold depth by way of the
// VCA slot, so the harmonics come and go while the level stays put. Folding
// adds harmonics without adding level, which is what separates it from drive.
constexpr S foldSet[] = {
    {P::vco1Wave, triWave}, {P::mixVco1, 0.9f},
    {P::vco2Wave, triWave}, {P::mixVco2, 0.4f}, {P::vco2Tune, 0.05f},
    {P::cutoff, 9000.0f}, {P::reso, 0.1f}, {P::kbdTrack, 0.4f}, {P::vcfType, vcf12},
    {P::vcaAdsr, adsrVca},
    {P::adsrA, 0.15f}, {P::adsrD, 0.8f}, {P::adsrS, 0.8f}, {P::adsrR, 0.8f},
    {P::lfoRate, 0.5f}, {P::lfoWave, lfoTri},
    {P::driveModel, driveFold}, {P::driveAmt, 0.6f}, {P::driveTone, 0.8f}, {P::driveLevel, 0.7f},
    {P::outLevel, 0.7f}, {P::sendChorus, 0.4f},
};
constexpr M foldMods[] = {
    {SynthPatches::slotCutoff, Src::lfo, 0.25f},
};

#define PRESET(n, b, s, m) {n, b, s, std::size(s), m, std::size(m)}

constexpr SynthPreset table[] = {
    PRESET("PAD",      "detuned saws, LFO on both PWs"     , padSet, padMods),
    PRESET("PLUCK",    "envelope on the cutoff, no sustain",      pluckSet, pluckMods),
    PRESET("DUO RING", "duophonic ring mod, two keys"      , duoRingSet, duoRingMods),
    PRESET("SWEEP",    "slow LFO across a resonant filter",       sweepSet, sweepMods),
    PRESET("S&H",      "sample & hold stepping the cutoff",       shSet, shMods),
    PRESET("SYNC",     "VCO2 hard sync, env on its pitch"  , syncSet, syncMods),
    PRESET("MUFF",     "sub octave into the Big Muff",            bassSet, bassMods),
    PRESET("FOLDER",   "triangle into the wavefolder",            foldSet, foldMods),
};

#undef PRESET

}  // namespace

const SynthPreset* synthPresets() { return table; }

std::size_t synthPresetCount() { return std::size(table); }

void applySynthPreset(SynthPatches& patches, int voice, std::size_t index)
{
    if (index >= std::size(table)) return;
    const SynthPreset& preset = table[index];

    // Start from the defaults so nothing survives from whatever was loaded before.
    for (std::size_t i = 0; i < odyssey::paramInfoCount; ++i) {
        const odyssey::ParamInfo& info = odyssey::paramInfoTable[i];
        if (SynthPatches::isGlobal(info.id)) continue;      // shared; a preset is one voice
        patches.set(voice, info.id, odyssey::paramFromValue(info, info.def));
    }
    for (int slot = 0; slot < SynthPatches::modSlots; ++slot)
        for (int field = 0; field < 3; ++field) {
            const auto id = static_cast<odyssey::Param>(
                static_cast<int>(odyssey::Param::modBase) + slot * 3 + field);
            patches.set(voice, id, SynthPatches::modDefault(id));
        }

    for (std::size_t i = 0; i < preset.settingCount; ++i) {
        const SynthPreset::Setting& s = preset.settings[i];
        const odyssey::ParamInfo* info = odyssey::paramInfo(s.id);
        if (info) patches.set(voice, s.id, odyssey::paramFromValue(*info, s.value));
    }

    for (std::size_t i = 0; i < preset.modCount; ++i) {
        const SynthPreset::Mod& m = preset.mods[i];
        const int base = static_cast<int>(odyssey::Param::modBase) + static_cast<int>(m.slot) * 3;
        patches.set(voice, static_cast<odyssey::Param>(base),
                    odyssey::paramFromValue(odyssey::modSrcInfo, static_cast<float>(m.src)));
        patches.set(voice, static_cast<odyssey::Param>(base + 2),
                    odyssey::paramFromValue(odyssey::modDepthInfo, m.depth));
    }
}
