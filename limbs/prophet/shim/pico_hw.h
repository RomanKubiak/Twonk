/// @file
/// @brief Stand-in for PicoVintageSynthCollection's core/include/pico_hw.h, for the one thing
/// upstream's vs_store.cpp takes from it: putting the flash's fast read mode back after a
/// sector write (src/Clock.cpp).
#pragma once

/// @brief After flash_range_erase/program: quad read mode and the measured QMI timing again.
/// Runs from RAM, as its callers do.
void picoface_flash_after_write(void);
