#pragma once

#include "Drum.hpp"
#include "Kit.hpp"

/// The GND machines: a sine, a noise, an impulse.
namespace machina {

namespace gnd {

/// @return the time of a decay in samples, from a few to a quarter of a minute.
inline float time(float knob) {
    static constexpr Corner kLog[] = {{0, 1.25f},     {16, 2.735f},  {32, 4.227f},   {48, 5.73f},   {64, 7.2306f},
                                      {80, 8.7333f}, {96, 10.238f}, {112, 11.826f}, {127, 13.547f}};
    return std::exp(along(kLog, knob));
}

} // namespace gnd

/// @brief GND SN: a sine from phase 0, an octave every 16 steps of PTCH; RAMP lifts its start by the knob's square, far
///        enough to fold back at the top.
class GndSine {
public:
    enum Knob { Pitch, Decay, Ramp, RampDecay, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        step_ = 43.066f * std::exp2(knob[Pitch] / 16.0f) / kRate;
        away_ = knob[Ramp] * knob[Ramp] / 16384.0f;
        back_ = expo(32.2f * gnd::time(knob[RampDecay]));
        phase_ = 0.0;
        rounded_ = 0.0f;
        level_ = 0.1325f;
        fall_ = expo(gnd::time(knob[Decay]));
    }
    float next() {
        if (!sounding())
            return 0.0f;
        rounded_ += 0.442f * (std::sin(kTau * float(phase_)) * level_ - rounded_);
        phase_ += double(step_ + away_);
        phase_ -= std::floor(phase_);
        away_ *= back_;
        level_ *= fall_;
        return rounded_;
    }
    bool sounding() const { return level_ > 1.0e-6f; }

private:
    double phase_ = 0.0;
    float step_ = 0, away_ = 0, back_ = 0, rounded_ = 0, level_ = 0, fall_ = 0;
};

/// @brief GND NS: white noise and one decay.
class GndNoise {
public:
    enum Knob { Decay, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        level_ = 0.535f;
        rounded_ = 0.0f;
        fall_ = expo(gnd::time(knob[Decay]));
    }
    float next() {
        if (!sounding())
            return 0.0f;
        rounded_ += 0.442f * (dice_() * level_ - rounded_);
        level_ *= fall_;
        return rounded_;
    }
    bool sounding() const { return level_ > 1.0e-6f; }

private:
    float level_ = 0, fall_ = 0, rounded_ = 0;
    Dice dice_{2};
};

/// @brief GND IM: a level held for UP, then another for DOWN; both go the same way.
class GndImpulse {
public:
    enum Knob { Up, UpValue, Down, DownValue, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        for (int i = 0; i < 2; ++i) {
            const float time = knob[2 * i], value = knob[2 * i + 1];
            left_[i] = int(time <= 64.0f ? time : 64.0f + (time - 64.0f) * (time - 64.0f)); // samples
            height_[i] = 0.52f * value * value / 16129.0f;
        }
        rounded_ = 0.0f;
        tail_ = 32;
    }
    float next() {
        if (!sounding())
            return 0.0f;
        float x = 0.0f;
        if (left_[0] > 0)
            --left_[0], x = height_[0];
        else if (left_[1] > 0)
            --left_[1], x = height_[1];
        else
            --tail_;
        return rounded_ += 0.442f * (x - rounded_);
    }
    bool sounding() const { return tail_ > 0; }

private:
    int left_[2] = {}, tail_ = 0;
    float height_[2] = {}, rounded_ = 0;
};

/// @return the drum of a GND machine number (1 SN, 2 NS, 3 IM), or nothing for one without a model.
inline std::unique_ptr<Drum> makeGnd(int machine) {
    switch (machine) {
    case 1: return std::make_unique<DrumOf<GndSine>>();
    case 2: return std::make_unique<DrumOf<GndNoise>>();
    case 3: return std::make_unique<DrumOf<GndImpulse>>();
    default: return nullptr;
    }
}

} // namespace machina
