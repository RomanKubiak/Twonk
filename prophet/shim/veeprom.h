/// @file
/// @brief Stand-in for PicoVintageSynthCollection's core/include/veeprom.h: only its sector
/// count, which upstream's vs_store.cpp places the VS memory below. Kept at upstream's value so
/// the layout - and a flash written by PicoFaceVS on the same board - is the same.
#pragma once

#define VEEPROM_NUM_SECTORS 2u
#define VEEPROM_SECTOR_SIZE 4096u
