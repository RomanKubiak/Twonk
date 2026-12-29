#pragma once

#include <algorithm>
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

} // namespace machina
