#pragma once

#include "Drum.hpp"
#include "TrxBass.hpp"
#include "TrxNoisy.hpp"
#include "TrxTonal.hpp"

namespace machina {

/// @return the drum of a TRX machine number (16 BD ... 28 B2), or nothing for one without a model.
inline std::unique_ptr<Drum> makeTrx(int machine) {
    switch (machine) {
    case 16: return std::make_unique<DrumOf<TrxBass>>();
    case 17: return std::make_unique<DrumOf<TrxSnare>>();
    case 18: return std::make_unique<DrumOf<TrxTom>>(false);
    case 19: return std::make_unique<DrumOf<TrxClap>>();
    case 20: return std::make_unique<DrumOf<TrxRim>>();
    case 21: return std::make_unique<DrumOf<TrxCowbell>>();
    case 22: return std::make_unique<DrumOf<TrxHat>>(false);
    case 23: return std::make_unique<DrumOf<TrxHat>>(true);
    case 24: return std::make_unique<DrumOf<TrxCymbal>>();
    case 25: return std::make_unique<DrumOf<TrxMaracas>>();
    case 26: return std::make_unique<DrumOf<TrxClaves>>();
    case 27: return std::make_unique<DrumOf<TrxTom>>(true);
    case 28: return std::make_unique<DrumOf<TrxSecondBass>>();
    default: return nullptr;
    }
}

} // namespace machina
