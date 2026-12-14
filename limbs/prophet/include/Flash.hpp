/// @file
/// @brief The controller's settings in the top flash sector.
///
/// Flash layout from the top (16 MB on the Pico Plus 2): the settings sector here, one more
/// sector free (both are where upstream's veeprom sits, which this firmware does not use), then
/// - below the nine sectors upstream keeps for other instruments - the VS memory of upstream's
/// vs_store.cpp: programs, user waves and the cartridge (shim/veeprom.h keeps it at upstream's
/// offset).
#pragma once

#include "Controller.hpp"

namespace prophet::flash {

bool loadSettings(Settings& s);
void saveSettings(const Settings& s);

}  // namespace prophet::flash
