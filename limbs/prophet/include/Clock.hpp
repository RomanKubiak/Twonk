/// @file
/// @brief The overclock upstream's load figures are for: core voltage up, clk_sys to 444 MHz,
/// and the flash's QMI timing measured rather than assumed (the wavetables are read from flash
/// while the engine plays).
#pragma once

#include <cstdint>

namespace prophet::clock {

/// @brief What @ref init found and chose.
struct Report {
    std::uint32_t sysHz = 0;          ///< clk_sys afterwards
    std::uint32_t bootTiming = 0;     ///< QMI M0 timing the bootrom left
    std::uint32_t timing = 0;         ///< the one kept
    bool quad = false;                ///< the bootrom had the flash in quad (EBh) mode
    bool verified = false;            ///< the kept timing reproduced the checksum
};

/// @brief Raise the voltage and the clock. Call first in main, before stdio and USB.
Report init();

}  // namespace prophet::clock
