/// @file
/// @brief Host <-> Pico control protocol shared by the MIDI and bulk transports.
///
/// Two transports carry the same logical control:
///  1. USB-MIDI (TinyUSB MIDI class): notes, CC, pitch-bend, clock. The
///     baseline, always present.
///  2. An optional USB vendor/bulk interface for audio-rate modulation: packed
///     16-bit parameter frames at far higher throughput than 7-bit MIDI CC.
///
/// Parameters are addressed as (voice, @ref Param). The MIDI layer maps CC
/// numbers onto these ids; the bulk layer sends them directly.
#pragma once

#include <cstdint>

#include "Config.hpp"

namespace odyssey {

/// @brief Voice index meaning "a global parameter" in a @ref LinkSet frame.
inline constexpr std::uint8_t globalVoice = 0xFF;

/// @brief Parameter ids shared by both transports (stable; append at the end).
enum class Param : std::uint16_t {
    vco1Tune = 0, vco1Oct, vco1Wave, vco1Mix, vco1Pw,
    vco2Tune, vco2Oct, vco2Wave, vco2Mix, vco2Pw, vco2Sync, vco2Lfo,
    subOct, subLevel,
    mixVco1, mixVco2, noise, noisePink, ring,
    cutoff, reso, kbdTrack, hpf,
    vcaAdsr, adsrA, adsrD, adsrS, adsrR, arA, arR,
    lfoRate, lfoSync, lfoDiv, lfoWave,
    shSrc, shClk, shDiv,
    retrigMode, retrigDiv,
    driveModel, driveAmt, driveTone, driveLevel,
    outRoute, outLevel, outPan, sendChorus, sendDelay,
    /// mod-matrix slots: modBase + slot*3 + {0:src, 1:dst, 2:depth}
    modBase,
    count = modBase + modSlots * 3,

    // --- global (addressed with voice = globalVoice) ---
    chorusRate = 0x100, chorusDepth, chorusMix,
    delayTime, delayFb, delayMix, delayStereo, delayPingpong,
    master,
};

/// @brief Bulk-link frame: set one parameter to a 16-bit value (scaled to the
/// parameter's range by the Pico). Little-endian.
struct __attribute__((packed)) LinkSet {
    std::uint8_t voice;     ///< 0..voiceCount-1, or globalVoice
    std::uint8_t pad;
    std::uint16_t param;    ///< a @ref Param value
    std::uint16_t value;    ///< 0..65535
};

}  // namespace odyssey
