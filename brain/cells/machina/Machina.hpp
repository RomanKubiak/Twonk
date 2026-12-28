#pragma once

#include "Efm.hpp"
#include "Trx.hpp"

namespace machina {

/// @return the drum of a Machinedrum machine number (TRX 16..28, EFM 32..39), or nothing for one without a model.
inline std::unique_ptr<Drum> makeDrum(int machine) {
    return machine >= 32 ? makeEfm(machine) : makeTrx(machine);
}

} // namespace machina
