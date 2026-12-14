/// @file
/// @brief The Evolver's SysEx: identity, packed data, program dumps.
///
/// Data crosses MIDI in the "packed MS bit" format the manual describes: seven
/// bytes at a time lose their top bit, and the seven stripped bits travel in an
/// eighth byte sent ahead of them. The byte counts in the manual are the
/// arithmetic check - 192 program bytes become 220, and 256 waveshape bytes
/// become 293 - and test_sysex holds the engine to both.
#pragma once

#include <cstddef>
#include <cstdint>

namespace evolver {

inline constexpr std::uint8_t sysexStart = 0xF0;
inline constexpr std::uint8_t sysexEnd = 0xF7;
inline constexpr std::uint8_t dsiId = 0x01;        ///< Dave Smith Instruments
inline constexpr std::uint8_t evolverId = 0x20;    ///< Evolver family
inline constexpr std::uint8_t fileVersion = 0x01;

/// @brief SysEx message kinds, as the manual numbers them.
enum class SysExKind : std::uint8_t {
    programParameter = 0x01,   ///< one program parameter: number, value LS nibble, MS nibble
    programData = 0x02,
    editBufferData = 0x03,
    requestProgram = 0x05,
    requestEditBuffer = 0x06,
    sequenceParameter = 0x08,  ///< one sequencer step: 0 - 63, value LS nibble, MS nibble
    waveshapeData = 0x0A,
    requestWaveshape = 0x0B,
};

/// @brief How many MIDI bytes @p plain bytes take once packed.
/// @param plain number of unpacked bytes.
/// @return the packed length.
constexpr std::size_t packedLength(std::size_t plain) {
    return plain / 7 * 8 + (plain % 7 != 0 ? plain % 7 + 1 : 0);
}

/// @brief Pack bytes into the MS-bit format.
/// @param in the bytes to pack.
/// @param count how many.
/// @param[out] out at least `packedLength(count)` bytes.
/// @return bytes written.
std::size_t pack(const std::uint8_t* in, std::size_t count, std::uint8_t* out);

/// @brief Undo @ref pack.
/// @param in packed bytes.
/// @param count how many packed bytes there are.
/// @param[out] out at least `count / 8 * 7 + 7` bytes.
/// @return bytes written, or 0 if @p in is malformed.
std::size_t unpack(const std::uint8_t* in, std::size_t count, std::uint8_t* out);

/// @brief Read a program or edit-buffer dump.
/// @param msg the whole message, F0 through F7.
/// @param len its length.
/// @param[out] program receives @ref programByteCount bytes: 128 parameters
///        then 64 sequencer bytes.
/// @param[out] bank receives the bank, or is left alone for an edit buffer.
/// @param[out] slot receives the program number, or is left alone.
/// @return true if the message was a dump this engine understands.
bool parseProgramDump(const std::uint8_t* msg, std::size_t len, std::uint8_t* program,
                      std::uint8_t* bank, std::uint8_t* slot);

/// Bytes in a waveshape: 128 16-bit words, LS byte first, as a dump carries them.
inline constexpr std::size_t waveshapeByteCount = 256;
/// Length of a whole Waveshape Data message: F0, three ids, the kind, the number, 293, F7.
inline constexpr std::size_t waveshapeMessageLength = 7 + packedLength(waveshapeByteCount);
/// Length of a Request Waveshape Dump: F0, three ids, the kind, the number, F7.
inline constexpr std::size_t waveshapeRequestLength = 7;

/// @brief Read a Waveshape Data dump (manual p. 48).
/// @param msg the whole message, F0 through F7.
/// @param len its length.
/// @param[out] words receives the 128 samples, exactly as sent (the ROM shapes, 1 - 96, are
///        12-bit two's complement; the user shapes a full 16 bits).
/// @param[out] number receives the waveshape number, 0 - 127.
/// @return true if the message was a well-formed waveshape dump.
bool parseWaveshapeDump(const std::uint8_t* msg, std::size_t len, std::int16_t* words, std::uint8_t* number);

/// @brief Build a Request Waveshape Dump (manual p. 51); the hardware answers any of 0 - 127.
/// @param number the waveshape, 0 - 127.
/// @param[out] out at least @ref waveshapeRequestLength bytes.
/// @return bytes written.
std::size_t buildWaveshapeRequest(std::uint8_t number, std::uint8_t* out);

/// @brief Build an edit-buffer dump for the host or the hardware.
/// @param program @ref programByteCount bytes.
/// @param[out] out at least @ref editBufferMessageLength bytes.
/// @return bytes written.
std::size_t buildEditBufferDump(const std::uint8_t* program, std::uint8_t* out);

/// @brief Build a Program Data dump: program @p slot (0 - 127) of bank @p bank (0 - 3), the
///        answer to a Request Program Dump (and how a program is stored into a slot).
/// @param[out] out at least @ref programMessageLength bytes.
/// @return bytes written.
/// @param bank bank 0 - 3.
/// @param slot program 0 - 127 in it.
/// @param program @ref programByteCount raw bytes.
std::size_t buildProgramDump(std::uint8_t bank, std::uint8_t slot, const std::uint8_t* program, std::uint8_t* out);

/// Length of a program or sequence parameter message: F0, three ids, the kind, the
/// number, two nibbles, F7.
inline constexpr std::size_t parameterMessageLength = 9;

/// @brief Build a Program Parameter message (or, with @p kind, a Sequence Parameter one).
/// @param number parameter 0 - 127 (sequence step 0 - 63).
/// @param value its raw value, 0 - 255, sent as two nibbles.
/// @param[out] out at least @ref parameterMessageLength bytes.
/// @return bytes written.
/// @param kind which message: Program Parameter or Sequence Parameter.
inline std::size_t buildParameter(int number, int value, std::uint8_t* out,
                                  SysExKind kind = SysExKind::programParameter) {
    out[0] = sysexStart;
    out[1] = dsiId;
    out[2] = evolverId;
    out[3] = fileVersion;
    out[4] = static_cast<std::uint8_t>(kind);
    out[5] = static_cast<std::uint8_t>(number & 0x7F);
    out[6] = static_cast<std::uint8_t>(value & 0x0F);
    out[7] = static_cast<std::uint8_t>((value >> 4) & 0x0F);
    out[8] = sysexEnd;
    return parameterMessageLength;
}

/// @brief Read a Program (or Sequence) Parameter message.
/// @return the kind it was, with @p number and @p value filled; or 0 if it is neither.
inline int parseParameter(const std::uint8_t* msg, std::size_t len, int& number, int& value) {
    if (len < parameterMessageLength || msg[0] != sysexStart || msg[1] != dsiId || msg[2] != evolverId)
        return 0;
    const std::uint8_t kind = msg[4];
    if (kind != static_cast<std::uint8_t>(SysExKind::programParameter) &&
        kind != static_cast<std::uint8_t>(SysExKind::sequenceParameter))
        return 0;
    number = msg[5] & 0x7F;
    value = (msg[6] & 0x0F) | ((msg[7] & 0x0F) << 4);
    return kind;
}

/// @brief Read a Main Parameter message (F0 01 20 01 09 number, value LS nibble, MS nibble, F7):
///        the unit's global settings - 2 Master Volume, 3 Master Transpose, 7 MIDI Clock...
/// @return whether it was one, with @p number and @p value filled.
inline bool parseMainParameter(const std::uint8_t* msg, std::size_t len, int& number, int& value) {
    if (len != parameterMessageLength || msg[0] != sysexStart || msg[1] != dsiId || msg[2] != evolverId ||
        msg[4] != 0x09 || msg[8] != sysexEnd)
        return false;
    number = msg[5] & 0x7F;
    value = (msg[6] & 0x0F) | ((msg[7] & 0x0F) << 4);
    return true;
}

/// @brief Whether @p msg is a Request Program Dump (F0 01 20 01 05 bank program F7), and
///        for which program.
inline bool isProgramRequest(const std::uint8_t* msg, std::size_t len, std::uint8_t& bank, std::uint8_t& slot) {
    if (len != 8 || msg[0] != sysexStart || msg[1] != dsiId || msg[2] != evolverId || msg[7] != sysexEnd ||
        msg[4] != static_cast<std::uint8_t>(SysExKind::requestProgram))
        return false;
    bank = msg[5];
    slot = msg[6];
    return true;
}

/// @brief Whether @p msg is a request for the edit buffer.
inline bool isEditBufferRequest(const std::uint8_t* msg, std::size_t len) {
    return len >= 6 && msg[0] == sysexStart && msg[1] == dsiId && msg[2] == evolverId &&
           msg[4] == static_cast<std::uint8_t>(SysExKind::requestEditBuffer);
}

/// Longest message @ref buildEditBufferDump writes: F0, three id bytes, the
/// kind, the packed payload and F7.
inline constexpr std::size_t editBufferMessageLength = 5 + packedLength(192) + 1;
/// ... and `buildProgramDump`: the bank and program number besides.
inline constexpr std::size_t programMessageLength = editBufferMessageLength + 2;

}  // namespace evolver
