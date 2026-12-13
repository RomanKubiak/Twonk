/// @file
/// @brief The programs stored on the board: four banks of 128, kept in the Teensy's own flash.
#pragma once

#include <cstdint>

namespace evolver {

/// @brief The board's program memory, as a hardware Evolver has one.
///
/// A slot holds what was last stored into it (a Program Data dump, SysEx kind 0x02, with its
/// bank and number), or - until then - the factory program of the same place. Both instances
/// share it: one memory, as the poly link plays one sound across them. Kept on a LittleFS in
/// the program flash, one file a bank (128 records of a presence byte and the 192 program
/// bytes), so it survives a power cycle and a reflash of the same size.
///
/// @note Writing the flash stalls the core's code fetches for some milliseconds: the audio
///       may click as a program is stored. Reading costs nothing of the sort.
class UserPrograms {
public:
    static constexpr int banks = 4;
    static constexpr int slots = 128;

    /// @brief Mount the filesystem (formatting it the first time) and see what is stored.
    /// @return whether the memory is usable; without it every slot is the factory's.
    bool begin();
    bool ready() const { return mounted; }

    /// @brief Program @p slot of @p bank as stored: 192 bytes into @p out.
    /// @return false when nothing is stored there (the factory program stands).
    bool read(int bank, int slot, std::uint8_t* out);
    /// @brief Store @p program into @p slot of @p bank. @return whether it was written.
    bool write(int bank, int slot, const std::uint8_t* program);
    /// @brief How many slots hold a stored program.
    int count() const;

private:
    bool mounted = false;
    bool present[banks][slots] = {};
};

}  // namespace evolver
