#pragma once

#include "Efm.hpp"
#include "Gnd.hpp"
#include "Trx.hpp"

namespace machina {

/// @return the drum of a Machinedrum machine number (GND 1..3, TRX 16..28, EFM 32..39), or nothing for one without a model.
inline std::unique_ptr<Drum> makeDrum(int machine) {
    return machine >= 32 ? makeEfm(machine) : machine >= 16 ? makeTrx(machine) : makeGnd(machine);
}

} // namespace machina
