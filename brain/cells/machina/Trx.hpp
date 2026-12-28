#pragma once

#include "TrxBass.hpp"
#include "TrxNoisy.hpp"
#include "TrxTonal.hpp"

#include <memory>

namespace machina {

/// @brief Any drum behind one face, chosen by the Machinedrum's own machine number.
class Drum {
public:
    virtual ~Drum() = default;
    virtual void hit(const float (&knob)[8]) = 0; ///< knobs 0..127, as on the machine's synthesis page
    virtual float next() = 0;
    virtual bool sounding() const = 0;
};

template <class Model>
class DrumOf final : public Drum {
public:
    template <class... Args>
    explicit DrumOf(Args... args) : model_(args...) {}
    void hit(const float (&knob)[8]) override {
        float own[Model::KnobCount];
        std::copy(knob, knob + Model::KnobCount, own);
        model_.hit(own);
    }
    float next() override { return model_.next(); }
    bool sounding() const override { return model_.sounding(); }

private:
    Model model_;
};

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
