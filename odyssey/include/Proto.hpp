/// @file
/// @brief Host <-> Pico control protocol shared by the MIDI and bulk transports.
///
/// Two transports carry the same logical control:
///  1. USB-MIDI (TinyUSB MIDI class): notes, CC, pitch-bend, clock. The
///     baseline, always present.
///  2. An optional USB vendor/bulk interface for audio-rate modulation: packed
///     16-bit parameter frames at far higher throughput than 7-bit MIDI CC.
///
/// Parameters are addressed as (voice, @ref Param). The MIDI layer maps a
/// handful of CC numbers onto these ids for knob control, reaches the whole set
/// through @ref sysexSet, and the bulk layer sends them directly.
///
/// This header is the contract: the host includes it too, so the parameter ids
/// and the wire format cannot drift between the two sides.
#pragma once

#include <cstddef>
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
    modEnd = modBase + modSlots * 3,    ///< one past the mod matrix
    duoMode = modEnd,                   ///< appended after it, so ids stay stable
    vcfType,                            ///< which of the three filters the Odyssey had
    shLag,                              ///< sample & hold output lag
    // the S&H mixer, as the Odyssey's: VCO1 (saw or square) and the noise generator, plus the
    // SOURCE switch's modulation source; and the MIDI-clock divisions on the 17-step table
    // (divisionNames), which replace lfoDiv / shDiv / retrigDiv (still read, for old sessions)
    shVco1,                             ///< VCO1 into the sample & hold
    shVco1Sqr,                          ///< ... its square rather than its saw
    shNoise,                            ///< the noise generator into the sample & hold
    shMod,                              ///< the SOURCE switch's modulation source into it
    lfoDivision,                        ///< a synced LFO's cycle, as a note value
    shDivision,                         ///< how often the S&H samples on the MIDI clock
    retrigDivision,                     ///< how often the MIDI clock retriggers
    count,                              ///< one past the last per-voice parameter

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

/// @brief The parameter id of a mod-matrix slot's source.
/// @param slot 0..modSlots-1.
inline constexpr Param modSrcParam(int slot) {
    return static_cast<Param>(static_cast<int>(Param::modBase) + slot * 3 + 0);
}
/// @brief The parameter id of a mod-matrix slot's destination.
inline constexpr Param modDstParam(int slot) {
    return static_cast<Param>(static_cast<int>(Param::modBase) + slot * 3 + 1);
}
/// @brief The parameter id of a mod-matrix slot's depth (bipolar, -1..1).
inline constexpr Param modDepthParam(int slot) {
    return static_cast<Param>(static_cast<int>(Param::modBase) + slot * 3 + 2);
}

/// @brief Whether @p id addresses a mod-matrix slot rather than a named parameter.
inline constexpr bool isModParam(Param id) {
    const auto raw = static_cast<std::uint16_t>(id);
    return raw >= static_cast<std::uint16_t>(Param::modBase) &&
           raw < static_cast<std::uint16_t>(Param::modEnd);
}

/// @brief Which of @p count options a 0..65535 parameter value selects.
///
/// Options are spread over the range in equal bands, the same way a continuous
/// parameter is scaled. Taking the value modulo the count instead would alias:
/// a value scaled from a CC, from SysEx or from a slider would land on an
/// arbitrary option, and only a sender passing a bare small integer would work
/// - which SysEx cannot do anyway, as it carries 14 of the 16 bits.
inline constexpr int choiceOf(std::uint16_t value, int count) {
    if (count <= 1) return 0;
    const auto band = static_cast<int>((static_cast<std::uint32_t>(value) *
                                        static_cast<std::uint32_t>(count)) >> 16);
    return band >= count ? count - 1 : band;
}

// --- SysEx transport ---------------------------------------------------------
//
// Only ten CC numbers are mapped to parameters, which is enough for knobs but
// not for an editor. SysEx reaches the whole set over an ordinary MIDI port, so
// the host needs no special driver - unlike the bulk interface, which is there
// for audio-rate modulation later.
//
//   F0 7D 01 <voice> <param hi> <param lo> <value hi> <value lo> F7
//
// 0x7D is the manufacturer id reserved for non-commercial use. The param and
// value fields are 7 bits each, as SysEx data bytes must be; the value's 14 bits
// are shifted up to the 16-bit range on arrival, the same way a 7-bit CC is.

inline constexpr std::uint8_t sysexStart = 0xF0;
inline constexpr std::uint8_t sysexEnd = 0xF7;
inline constexpr std::uint8_t sysexManufacturer = 0x7D;
inline constexpr std::uint8_t sysexSetParam = 0x01;   ///< the only command so far
inline constexpr std::size_t sysexSetLength = 9;      ///< bytes, F0 through F7

/// @brief Build a parameter-set message.
/// @param[out] out buffer of at least @ref sysexSetLength bytes.
/// @param voice 0..voiceCount-1, or @ref globalVoice.
/// @param param a @ref Param value.
/// @param value 0..65535; the low two bits are not transmitted.
/// @return how many bytes were written.
inline std::size_t sysexSet(std::uint8_t* out, std::uint8_t voice, std::uint16_t param,
                            std::uint16_t value) {
    const std::uint16_t v14 = static_cast<std::uint16_t>(value >> 2);
    out[0] = sysexStart;
    out[1] = sysexManufacturer;
    out[2] = sysexSetParam;
    out[3] = static_cast<std::uint8_t>(voice & 0x7F);       // globalVoice -> 0x7F
    out[4] = static_cast<std::uint8_t>((param >> 7) & 0x7F);
    out[5] = static_cast<std::uint8_t>(param & 0x7F);
    out[6] = static_cast<std::uint8_t>((v14 >> 7) & 0x7F);
    out[7] = static_cast<std::uint8_t>(v14 & 0x7F);
    out[8] = sysexEnd;
    return sysexSetLength;
}

/// @brief Decode a parameter-set message.
/// @param in message bytes, starting at @ref sysexStart.
/// @param len how many bytes @p in holds.
/// @param[out] set receives the voice, parameter and 16-bit value.
/// @return true if @p in is a well-formed parameter-set message.
inline bool sysexParse(const std::uint8_t* in, std::size_t len, LinkSet& set) {
    if (len < sysexSetLength) return false;
    if (in[0] != sysexStart || in[1] != sysexManufacturer || in[2] != sysexSetParam) return false;
    if (in[8] != sysexEnd) return false;
    for (std::size_t i = 3; i < 8; i++)
        if (in[i] & 0x80) return false;         // data bytes must be 7-bit
    set.voice = in[3] == 0x7F ? globalVoice : in[3];
    set.pad = 0;
    set.param = static_cast<std::uint16_t>((in[4] << 7) | in[5]);
    const std::uint16_t v14 = static_cast<std::uint16_t>((in[6] << 7) | in[7]);
    // 14 bits spread over 16 so that all-ones reaches full scale
    set.value = static_cast<std::uint16_t>((v14 << 2) | (v14 >> 12));
    return true;
}

}  // namespace odyssey
