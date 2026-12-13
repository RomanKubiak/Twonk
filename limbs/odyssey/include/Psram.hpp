/// @file
/// @brief External QSPI PSRAM (8 MB on the Core2350B, QMI CS1 / GP47).
#pragma once

#include <cstddef>

namespace odyssey {

/// @brief Configures the external PSRAM and bump-allocates from it.
///
/// After @ref init the whole chip is ordinary cached memory; @ref alloc hands
/// out byte ranges (there is no free - long buffers take what they need once at
/// startup). All members are static: there is one PSRAM.
class Psram {
public:
    /// @brief Detect and configure the PSRAM, mapping it into the XIP window.
    /// @param csPin the QMI chip-select GPIO (board::pinPsramCs).
    /// @return the PSRAM size in bytes, or 0 if none was found.
    static std::size_t init(unsigned csPin);

    /// @brief Total PSRAM size in bytes (0 if absent).
    static std::size_t size() { return total; }

    /// @brief Remaining unallocated PSRAM in bytes.
    static std::size_t freeBytes() { return total - used; }

    /// @brief Bump-allocate @p bytes of PSRAM, 8-byte aligned.
    /// @param bytes number of bytes.
    /// @return a pointer into PSRAM, or nullptr if exhausted or absent.
    /// @note Never freed.
    static void* alloc(std::size_t bytes);

private:
    static std::size_t total;
    static std::size_t used;
};

}  // namespace odyssey
