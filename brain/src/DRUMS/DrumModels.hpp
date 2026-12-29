#pragma once

#include "BLAST/BlastDrum.hpp"
#include "DrumSynth.hpp"
#include "RACKATTACK/RackDrum.hpp"

#include <cmath>

/// @file DrumModels.hpp
/// @brief From a drum voice's parameters to what each model plays: one copy, for the core
///        (DrumSynth) and the drum cells (src/DRUMS/RACKATTACK, src/DRUMS/BLAST) alike.
///
/// @p param is anything that gives a parameter's stored value by its @ref DrumSynth::Param index:
/// the core reads its voice's atomics, a cell its controls. The curves are the core's own
/// (@ref DrumSynth::physical), so a sound comes out of a cell exactly as it does out of the core.

/// @brief The ATTACK model's settings, from the parameters.
template <class Param> RackDrum::Settings rackSettingsFrom(const Param& param)
{
    const auto option = [&param](int which) { return static_cast<int>(std::lround(param(which))); };
    const auto physical = [&param](int which) { return DrumSynth::physical(which, param(which)); };
    (void)option;
    (void)physical;
    using S = DrumSynth;
    RackDrum::Settings s;
    for (int o = 0; o < 2; ++o) {
        const int base = o == 0 ? S::raO1Shape : S::raO2Shape;
        RackDrum::Osc& osc = s.osc[o];
        const int fine = o == 0 ? S::raO1Fine : S::raO2Fine;
        osc.shape = option(base);
        osc.pitch = option(base + 1);
        osc.fine = option(fine);
        osc.start = option(fine + 1);
        osc.pitchMod = option(fine + 2);
        osc.pitchCtl = option(fine + 3);
        osc.pitchSource = option(fine + 4);
        osc.pitchControl = option(fine + 5);
    }
    s.fm = option(S::raFm);
    s.fmMod = option(S::raFmMod);
    s.fmCtl = option(S::raFmCtl);
    s.fmSource = option(S::raFmSrc);
    s.fmControl = option(S::raFmCtlSrc);
    s.mix1 = option(S::raMix1);
    s.mix2 = option(S::raMix2);
    s.ring = option(S::raRing);
    s.osc2Mod = option(S::raO2Mod);
    s.osc2Ctl = option(S::raO2Ctl);
    s.osc2Source = option(S::raO2Src);
    s.osc2Control = option(S::raO2CtlSrc);
    s.crackMix = option(S::raCrackMix);
    s.crackSpeed = option(S::raCrackSpeed);
    s.crackLength = option(S::raCrackLength);
    s.filterType = option(S::raFilterType);
    s.cutoff = option(S::raCutoff);
    s.reso = option(S::raReso);
    s.drive = option(S::raDrive);
    s.keytrack = option(S::raKeytrack);
    for (int m = 0; m < 2; ++m) {
        const int base = m == 0 ? S::raCut1Mod : S::raCut2Mod;
        s.cutMod[m] = option(base);
        s.cutCtl[m] = option(base + 1);
        s.cutSource[m] = option(base + 2);
        s.cutControl[m] = option(base + 3);
    }
    s.volume = option(S::raVolume);
    s.volMod = option(S::raVolMod);
    s.volSource = option(S::raVolSrc);
    s.pan = option(S::raPan);
    s.panMod = option(S::raPanMod);
    s.panCtl = option(S::raPanCtl);
    s.panSource = option(S::raPanSrc);
    s.panControl = option(S::raPanCtlSrc);
    for (int e = 0; e < 2; ++e) {
        const int base = e == 0 ? S::raE1Attack : S::raE2Attack;
        s.env[e].attack = option(base);
        s.env[e].decay = option(base + 1);
        s.env[e].sustain = option(base + 2);
        s.env[e].release = option(base + 3);
        s.env[e].shape = option(base + 4);
    }
    s.lfo[0].speed = option(S::raL1Speed);
    s.lfo[0].shape = option(S::raL1Shape);
    s.lfo[0].sync = option(S::raL1Sync);
    s.lfo1OneShot = option(S::raL1OneShot) != 0;
    s.lfo[1].speed = option(S::raL2Speed);
    s.lfo[1].shape = option(S::raL2Shape);
    s.lfo[1].sync = option(S::raL2Sync);
    s.lfo2Mod = option(S::raL2Mod);
    s.lfo2Control = option(S::raL2CtlSrc);
    s.transpose = option(S::raTranspose);
    return s;
}

/// @brief The BLAST model's settings, from the parameters.
template <class Param> BlastDrum::Settings blastSettingsFrom(const Param& param)
{
    const auto option = [&param](int which) { return static_cast<int>(std::lround(param(which))); };
    const auto physical = [&param](int which) { return DrumSynth::physical(which, param(which)); };
    (void)option;
    (void)physical;
    using S = DrumSynth;
    BlastDrum::Settings s;
    s.instrument = option(S::bbInstrument);
    s.level = option(S::bbLevel);
    s.wave = option(S::bbWave);
    s.mult = option(S::bbMult);
    s.tuneHz = physical(S::bbTune);
    s.fall = param(S::bbFall);
    s.attack = option(S::bbAttack);
    s.decay = option(S::bbDecay);
    s.modLevel = option(S::bbModLevel);
    s.modWave = option(S::bbModWave);
    s.modMult = option(S::bbModMult);
    s.modTuneHz = physical(S::bbModTune);
    s.modFall = param(S::bbModFall);
    s.modAttack = option(S::bbModAttack);
    s.modDecay = option(S::bbModDecay);
    s.feedback = option(S::bbFeedback);
    s.bend = physical(S::bbBend);
    s.tremRate = physical(S::bbTremRate);
    s.tremDepth = param(S::bbTremDepth);
    s.tremShape = option(S::bbTremShape);
    s.vibRate = physical(S::bbVibRate);
    s.vibDepth = param(S::bbVibDepth);
    s.vibShape = option(S::bbVibShape);
    s.drill = option(S::bbDrill);
    s.freezeSeconds = physical(S::bbFreeze);
    s.wiggle = param(S::bbWiggle);
    return s;
}
