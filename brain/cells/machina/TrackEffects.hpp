#pragma once

#include "Kit.hpp"

/// The effects every Machinedrum track has after its machine: amplitude modulation, EQ, filter, sample rate
/// reduction, distortion, volume.
namespace machina {

namespace track {

/// @brief AMD and AMF: from the dry sound to a full ring modulation.
class Swing {
public:
    void set(float depth, float rate) {
        depth_ = depth / 128.0f;
        step_ = rate / 2048.0f;
    }
    void start() { turn_ = 0.75f + 0.5f * step_; }
    float operator()(float x) {
        const float y = x * (1.0f - depth_ + depth_ * std::sin(kTau * turn_));
        turn_ += step_;
        turn_ -= std::floor(turn_);
        return y;
    }

private:
    float depth_ = 0, step_ = 0, turn_ = 0;
};

/// @brief Two poles and two zeros.
class Section {
public:
    void set(double b0, double b1, double b2, double a1, double a2) { b0_ = b0, b1_ = b1, b2_ = b2, a1_ = a1, a2_ = a2; }
    void clear() { z1_ = z2_ = 0.0f; }
    float operator()(float x) {
        const double y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return float(y);
    }

private:
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};

/// @brief The coefficients of a pair of roots at `w` radians a sample, `damp` 1 being two equal real ones.
struct Pair {
    double a1, a2;
    Pair(double w, double damp, double highest = 3.1) {
        const double r = std::exp(-w * damp);
        const double turn = std::min(w * std::sqrt(std::max(1.0 - damp * damp, 0.0)), highest);
        a1 = -2.0 * r * std::cos(turn), a2 = r * r;
    }
};

/// @brief EQF and EQG: one band, 15 dB either way, narrower where it lifts than where it cuts.
class Band {
public:
    void set(float frequency, float gain) {
        on_ = gain != 64.0f;
        if (!on_)
            return;
        static constexpr Corner kDamp[] = {{0, 0.7263f},  {16, 0.6678f}, {32, 0.6032f}, {48, 0.5333f},  {64, 0.455f},
                                           {65, 0.243f}, {80, 0.2238f}, {96, 0.204f},  {112, 0.1889f}, {127, 0.1788f}};
        const double w = std::min(double(kTau) * 632.0 * std::exp(0.05408 * (frequency - 64.0)) / kRate, 2.62);
        const double damp = along(kDamp, gain);
        const Pair pole(w, damp), zero(w, damp * std::exp(0.02714 * (gain - 64.0)));
        double g = (1.0 + pole.a1 + pole.a2) / (1.0 + zero.a1 + zero.a2);
        if (gain > 64.0f && frequency > 112.0f)
            g *= 1.0 - 0.0113 * (frequency - 112.0);
        section_.set(g, g * zero.a1, g * zero.a2, pole.a1, pole.a2);
    }
    void clear() { section_.clear(); }
    float operator()(float x) { return on_ ? section_(x) : x; }

private:
    bool on_ = false;
    Section section_;
};

/// @brief FLTF, FLTW and FLTQ: four poles cut below the base, four above base and width, both resonate alike. Never
///        out of the way: wide open it still cuts below 5 Hz and rounds the top.
class Window {
public:
    void set(float base, float width, float q) {
        const double damp = std::exp(-0.01377 * q);
        const Pair low(turn(base), damp), high(turn(base + width), damp, 0.5 * kPi);
        const double g = (1.0 - low.a1 + low.a2) * 0.25, h = std::min(1.0 + high.a1 + high.a2, 1.0);
        for (int i = 0; i < 2; ++i) {
            below_[i].set(g, -2.0 * g, g, low.a1, low.a2);
            above_[i].set(h, 0.0, 0.0, high.a1, high.a2);
        }
        silent_ = width <= 0.0f && base <= 0.0f;
    }
    void clear() {
        for (int i = 0; i < 2; ++i)
            below_[i].clear(), above_[i].clear();
    }
    float operator()(float x) {
        // Resonance has room inside; what comes out is cut at twice full scale.
        return silent_ ? 0.0f : std::clamp(above_[1](above_[0](below_[1](below_[0](x)))), -2.0f, 2.0f);
    }

private:
    static constexpr double kPi = 3.14159265358979;
    static double turn(float knob) { return std::min(kTau * 318.0 * std::exp(0.0648 * (knob - 64.0)) / kRate, 2.853); }
    bool silent_ = false;
    Section below_[2], above_[2];
};

/// @brief SRR: every sample held for 1 to 24.75 samples.
class Hold {
public:
    void set(float knob) { length_ = 1.0f + std::floor(knob + knob * knob / 256.0f) / 8.0f; }
    /// Runs on from hit to hit; only for a sound that must repeat.
    void start(float left = 0.0f) { left_ = left; }
    float operator()(float x) {
        if (left_ < 1.0f) {
            held_ = x;
            left_ += length_;
        }
        left_ -= 1.0f;
        return held_;
    }

private:
    float length_ = 1, left_ = 0, held_ = 0;
};

/// @brief DIST: a hard clip whose ceiling comes down with the knob; from 85 on the sound is lifted to a fixed level.
class Ceiling {
public:
    void set(float knob) {
        ceiling_ = knob > 0.0f ? 0.2609f * std::exp(-0.03264f * (knob - 64.0f)) : 1e9f;
        lift_ = std::max(0.1315f / ceiling_, 1.0f);
    }
    float operator()(float x) const { return std::clamp(x, -ceiling_, ceiling_) * lift_; }

private:
    float ceiling_ = 1e9f, lift_ = 1;
};

/// @brief What follows a track's effects: two poles that take out what is left at 0 Hz.
class TailPath {
public:
    void clear() { std::fill(in_, in_ + 2, 0.0), std::fill(out_, out_ + 2, 0.0); }
    float operator()(float x) {
        double v = 0.9875 * x;
        for (int i = 0; i < 2; ++i) {
            const double w = v - in_[i] + kP[i] * out_[i];
            in_[i] = v, out_[i] = w, v = w;
        }
        return float(v);
    }

private:
    static constexpr double kP[2] = {0.999295, 0.998710};
    double in_[2] = {}, out_[2] = {};
};

} // namespace track

/// @brief A track: the effects in the machine's order, between a drum and the mixer. With the knobs as they come it is
///        the plain OutPath.
class Track {
public:
    /// The effects page, then the first two of the routing page, numbered as in the machine's kits.
    enum Knob { AmDepth, AmRate, EqFrequency, EqGain, Base, Width, Q, RateReduction, Distortion, Volume, KnobCount };
    static constexpr float kPlain[KnobCount] = {0, 0, 64, 64, 0, 127, 0, 0, 0, 127};
    static constexpr int kFirst = 8; ///< parameter number of AmDepth

    Track() { set(kPlain); }
    /// May be called while the drum sounds, as the LFOs and the sequencer's locks do.
    void set(const float (&knob)[KnobCount]) {
        swing_.set(knob[AmDepth], knob[AmRate]);
        band_.set(knob[EqFrequency], knob[EqGain]);
        window_.set(knob[Base], knob[Width], knob[Q]);
        hold_.set(knob[RateReduction]);
        ceiling_.set(knob[Distortion]);
        level_ = knob[Volume] * knob[Volume] / 16129.0f;
    }
    /// With the drum's own hit(); what still rings in the filters goes on.
    void hit() { swing_.start(); }
    void clear() {
        band_.clear(), window_.clear(), tail_.clear();
        hold_.start();
        last_ = 0.0f;
    }
    float operator()(float x) {
        const float bare = (x - 0.558f * last_) * (1.0f / 0.442f); // the drums carry a rounding the filter has here
        last_ = x;
        return tail_(ceiling_(hold_(window_(band_(swing_(bare)))))) * level_;
    }

private:
    track::Swing swing_;
    track::Band band_;
    track::Window window_;
    track::Hold hold_;
    track::Ceiling ceiling_;
    track::TailPath tail_;
    float level_ = 1, last_ = 0;
};

} // namespace machina
