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
    programData = 0x02,
    editBufferData = 0x03,
    requestProgram = 0x05,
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
/// @param[out] out at least @ref packedLength(count) bytes.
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

/// @brief Build an edit-buffer dump for the host or the hardware.
/// @param program @ref programByteCount bytes.
/// @param[out] out at least @ref editBufferMessageLength bytes.
/// @return bytes written.
std::size_t buildEditBufferDump(const std::uint8_t* program, std::uint8_t* out);

/// Longest message @ref buildEditBufferDump writes: F0, three id bytes, the
/// kind, the packed payload and F7.
inline constexpr std::size_t editBufferMessageLength = 5 + packedLength(192) + 1;

}  // namespace evolver
