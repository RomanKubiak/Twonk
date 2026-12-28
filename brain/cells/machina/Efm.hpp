#pragma once

#include "Drum.hpp"
#include "Kit.hpp"

/// The EFM drums: sines whose pitch is pushed by another sine running at a multiple of theirs.
namespace machina {

namespace efm {

constexpr float kLevel = 0.3274f; ///< of a single carrier

inline float decay(float knob) { return expo(2851.0f * std::exp(0.0514f * (knob - 64.0f))); }
inline float modDecay(float knob) { return knob > 126.0f ? 1.0f : expo(5166.0f * std::exp(0.061f * (knob - 64.0f))); }
inline float bendDecay(float knob) { return expo(3614.0f * std::exp(0.0547f * (knob - 64.0f))); }
inline float ratioOf(float mfrq) { return std::max(mfrq, 1.0f) / 16.0f; }
inline float octaves(float hz, float knob, float perOctave) { return hz * std::exp2(knob / perOctave); }

/// @brief A sine that hears itself: its own output, smoothed or not, pushes its phase. From about one radian on it
///        turns into noise, the same one at every hit.
class Sine {
public:
    void start(float phase, float feedback, float smooth) {
        phase_ = phase;
        feedback_ = feedback;
        smooth_ = smooth;
        raw_ = out_ = 0.0f;
    }
    /// @param step turns per sample
    float operator()(float step) {
        raw_ = std::sin(kTau * phase_ + feedback_ * raw_);
        out_ += smooth_ * (raw_ - out_);
        phase_ += step;
        phase_ -= std::floor(phase_);
        return out_;
    }

private:
    float phase_ = 0, feedback_ = 0, smooth_ = 1, raw_ = 0, out_ = 0;
};

/// @brief A carrier with its modulator: MOD, MFRQ and MDEC as all these drums have them.
class Pair {
public:
    struct Setup {
        float hz, phase = 0.0f, feedback = 0.0f; ///< the carrier
        float mod = 0.0f, ratio = 1.0f;          ///< knob MOD, and the modulator's pitch against the carrier's
        float modPhase = 0.0f, modFeedback = 0.0f, modSmooth = 1.0f;
    };
    void start(const Setup &s) {
        step_ = s.hz / kRate;
        carrier_.start(s.phase, s.feedback, 1.0f);
        modulator_.start(s.modPhase, s.modFeedback, s.modSmooth);
        depth_ = s.mod / 16.0f;
        ratio_ = s.ratio;
        last_ = 0.0f;
    }
    /// @param bend factor on the pitch, @param swell the modulation's envelope
    float operator()(float bend, float swell) {
        const float y = carrier_(step_ * bend * (1.0f + depth_ * swell * last_));
        last_ = modulator_(step_ * bend * ratio_);
        return y;
    }

private:
    Sine carrier_, modulator_;
    float step_ = 0, depth_ = 0, ratio_ = 1, last_ = 0;
};

/// @brief RAMP and RDEC: the pitch starts at RAMP/16 of where it ends, so from standstill with the knob at zero.
class Bend {
public:
    void start(float ramp, float time) {
        away_ = ramp / 16.0f - 1.0f;
        fall_ = bendDecay(time);
    }
    float operator()() {
        const float now = 1.0f + away_;
        away_ *= fall_;
        return now;
    }

private:
    float away_ = 0, fall_ = 0;
};

class Smooth {
public:
    void start(float amount) { amount_ = amount, out_ = 0.0f; }
    float operator()(float x) { return out_ += amount_ * (x - out_); }

private:
    float amount_ = 1, out_ = 0;
};

/// @brief The one-pole low cut of the HPF knobs; `keep` is 1 - HPF/256.
class LowCut {
public:
    void start(float keep) { keep_ = keep, in_ = out_ = 0.0f; }
    float operator()(float x) {
        out_ = keep_ * out_ + 0.5f * (1.0f + keep_) * (x - in_);
        in_ = x;
        return out_;
    }

private:
    float keep_ = 1, in_ = 0, out_ = 0;
};

inline float keepOf(float hpf) { return 1.0f - hpf / 256.0f; }

/// @brief A level that falls, and says when it is over.
class Fall {
public:
    void start(float level, float factor) { level_ = level, factor_ = factor; }
    void stop() { level_ = 0.0f; }
    float operator()() {
        const float now = level_;
        level_ *= factor_;
        return now;
    }
    bool over() const { return level_ < 1.0e-6f; }

private:
    float level_ = 0, factor_ = 0;
};

constexpr float kWildFeedback = 6.0f, kWildSmooth = 0.438f, kWildPhase = 0.0153f; ///< the modulator that is noise

} // namespace efm

/// @brief EFM BD.
class EfmBass {
public:
    enum Knob { Pitch, Decay, Ramp, RampDecay, Mod, ModPitch, ModDecay, ModFeedback, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        pair_.start({.hz = efm::octaves(25.62f, knob[Pitch], 32.0f), .phase = 0.126f, .mod = knob[Mod],
                     .ratio = efm::ratioOf(knob[ModPitch]), .modPhase = 0.125f,
                     .modFeedback = knob[ModFeedback] * kTau / 128.0f});
        bend_.start(knob[Ramp], knob[RampDecay]);
        level_.start(efm::kLevel, efm::decay(knob[Decay]));
        swell_.start(1.0f, efm::modDecay(knob[ModDecay]));
        round_.start(0.306f);
    }
    float next() { return sounding() ? round_(pair_(bend_(), swell_())) * level_() : 0.0f; }
    bool sounding() const { return !level_.over(); }

private:
    efm::Pair pair_;
    efm::Bend bend_;
    efm::Fall level_, swell_;
    efm::Smooth round_;
};

/// @brief EFM SD.
class EfmSnare {
public:
    enum Knob { Pitch, Decay, Noise, NoiseDecay, Mod, ModPitch, ModDecay, Cut, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        pair_.start({.hz = efm::octaves(121.97f, knob[Pitch], 51.2f), .mod = knob[Mod], .ratio = efm::ratioOf(knob[ModPitch]),
                     .modPhase = efm::kWildPhase, .modFeedback = efm::kWildFeedback, .modSmooth = efm::kWildSmooth});
        level_.start(efm::kLevel, efm::decay(knob[Decay]));
        swell_.start(1.0f, efm::modDecay(knob[ModDecay]));
        noise_.start(kNoise * knob[Noise] / 127.0f, expo(1190.0f * std::exp(0.0375f * (knob[NoiseDecay] - 64.0f))));
        rise_.start(0.72f);
        dull_.start(0.75f);
        cut_.start(efm::keepOf(knob[Cut]));
    }
    float next() {
        if (!sounding())
            return 0.0f;
        return cut_(pair_(1.0f, swell_()) * level_() + dull_(rise_(dice_())) * noise_());
    }
    bool sounding() const { return !level_.over() || !noise_.over(); }

private:
    static constexpr float kNoise = 0.118f;
    efm::Pair pair_;
    efm::Fall level_, swell_, noise_;
    efm::LowCut cut_;
    efm::LowCut rise_;
    efm::Smooth dull_;
    Dice dice_{33};
};

/// @brief EFM XT. CLIC moves the point its sine starts from.
class EfmTom {
public:
    enum Knob { Pitch, Decay, Ramp, RampDecay, Mod, ModPitch, ModDecay, Click, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        pair_.start({.hz = efm::octaves(43.057f, knob[Pitch], 64.0f), .phase = knob[Click] / 512.0f, .mod = knob[Mod],
                     .ratio = efm::ratioOf(knob[ModPitch]), .modPhase = efm::kWildPhase, .modFeedback = efm::kWildFeedback});
        bend_.start(knob[Ramp], knob[RampDecay]);
        level_.start(0.26f, efm::decay(knob[Decay]));
        swell_.start(1.0f, efm::modDecay(knob[ModDecay]));
        round_.start(0.442f);
        cut_.start(0.9833f);
    }
    float next() { return sounding() ? cut_(round_(pair_(bend_(), swell_()) * level_())) : 0.0f; }
    bool sounding() const { return !level_.over(); }

private:
    efm::Pair pair_;
    efm::Bend bend_;
    efm::Fall level_, swell_;
    efm::Smooth round_;
    efm::LowCut cut_;
};

/// @brief EFM CP: the level falls and jumps back up CLPS/8 times before the last, long fall; the tone runs through.
class EfmClap {
public:
    enum Knob { Pitch, Decay, Claps, ClapDecay, Mod, ModPitch, ModDecay, Cut, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        const float hz = efm::octaves(121.97f, knob[Pitch], 23.28f);
        const float ratio = 0.25f * efm::ratioOf(knob[ModPitch]); // two octaves below the others
        pair_.start({.hz = hz, .mod = knob[Mod], .ratio = ratio,
                     .modFeedback = efm::kWildFeedback});
        left_ = int(knob[Claps]) / 8;
        const float every = 290.0f * std::exp(0.0292f * (knob[ClapDecay] - 64.0f));
        every_ = wait_ = int(every);
        clapFall_ = expo(0.4f * every);
        fall_ = efm::decay(knob[Decay]);
        level_.start(efm::kLevel, left_ ? clapFall_ : fall_);
        swell_.start(1.0f, efm::modDecay(knob[ModDecay]));
        cut_.start(efm::keepOf(knob[Cut]));
        round_.start(0.46f);
    }
    float next() {
        if (!sounding())
            return 0.0f;
        if (left_ > 0 && wait_-- == 0) {
            wait_ = every_ - 1;
            --left_;
            level_.start(efm::kLevel, left_ ? clapFall_ : fall_);
        }
        return cut_(round_(pair_(1.0f, swell_()) * level_()));
    }
    bool sounding() const { return left_ > 0 || !level_.over(); }

private:
    efm::Pair pair_;
    efm::Fall level_, swell_;
    efm::LowCut cut_;
    efm::Smooth round_;
    int left_ = 0, every_ = 0, wait_ = 0;
    float clapFall_ = 0, fall_ = 0;
};

/// @brief EFM RS: a sine and, for its snares, a second; white noise shakes the pitch of both.
class EfmRim {
public:
    enum Knob { Pitch, Decay, Mod, Cut, Snare, SnarePitch, SnareDecay, SnareMod, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        tone_.start(0.25f, 0.0f, 1.0f);
        snare_.start(0.25f, 0.0f, 1.0f);
        step_ = efm::octaves(243.94f, knob[Pitch], 32.0f) / kRate;
        snareStep_ = efm::octaves(121.97f, knob[SnarePitch], 51.2f) / kRate;
        shake_ = kShake * knob[Mod] / 16.0f;
        snareShake_ = 1.7f * knob[SnareMod] / 16.0f;
        slow_.start(0.3f);
        level_.start(0.334f, efm::decay(knob[Decay]));
        snareLevel_.start(efm::kLevel * knob[Snare] / 128.0f, efm::decay(knob[SnareDecay]));
        round_.start(0.442f);
        cut_.start(efm::keepOf(knob[Cut]));
    }
    float next() {
        if (!sounding())
            return 0.0f;
        const float a = tone_(step_ * (1.0f + shake_ * dice_())) * level_();
        const float b = snare_(snareStep_ * (1.0f + snareShake_ * slow_(dice_()))) * snareLevel_();
        return cut_(round_(a) + b);
    }
    bool sounding() const { return !level_.over() || !snareLevel_.over(); }

private:
    static constexpr float kShake = 0.27f;
    efm::Sine tone_, snare_;
    efm::Fall level_, snareLevel_;
    efm::Smooth round_, slow_;
    efm::LowCut cut_;
    float step_ = 0, snareStep_ = 0, shake_ = 0, snareShake_ = 0;
    Dice dice_{36};
};

/// @brief EFM CB: two pairs a fifth and a bit apart; SNAP takes most of the level away within a few milliseconds.
class EfmCowbell {
public:
    enum Knob { Pitch, Decay, Snap, Feedback, Mod, ModPitch, ModDecay, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        const float hz = efm::octaves(172.45f, knob[Pitch], 51.2f);
        for (int i = 0; i < 2; ++i)
            pair_[i].start({.hz = i ? hz * 1.4805f : hz, .feedback = knob[Feedback] / 51.2f, .mod = 0.5f * knob[Mod],
                            .ratio = efm::ratioOf(knob[ModPitch])});
        level_.start(0.185f, efm::decay(knob[Decay]));
        swell_.start(1.0f, efm::modDecay(knob[ModDecay]));
        snap_ = 0.0065f * knob[Snap];
        snapping_.start(1.0f, expo(250.0f));
        round_.start(0.45f);
    }
    float next() {
        if (!sounding())
            return 0.0f;
        const float swell = swell_();
        const float y = pair_[0](1.0f, swell) + pair_[1](1.0f, swell);
        return round_(y * level_() * (1.0f - snap_ + snap_ * snapping_()));
    }
    bool sounding() const { return !level_.over(); }

private:
    efm::Pair pair_[2];
    efm::Fall level_, swell_, snapping_;
    efm::Smooth round_;
    float snap_ = 0;
};

/// @brief EFM HH: one pair with its lows cut far down, its level swinging at TFRQ.
class EfmHat {
public:
    enum Knob { Pitch, Decay, Tremolo, TremoloPitch, Mod, ModPitch, ModDecay, Feedback, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        pair_.start({.hz = efm::octaves(243.99f, knob[Pitch], 51.2f), .feedback = knob[Feedback] * kTau / 128.0f,
                     .mod = knob[Mod], .ratio = efm::ratioOf(knob[ModPitch])});
        level_.start(efm::kLevel, efm::decay(knob[Decay]));
        swell_.start(1.0f, efm::modDecay(knob[ModDecay]));
        swing_ = 0.5f * knob[Tremolo] / 128.0f;
        turn_ = 0.0f;
        open_ = 0.76f;
        turnStep_ = 7.63f * std::exp2((knob[TremoloPitch] - 64.0f) / 21.33f) / kRate;
        cut_.start(0.40f);
        round_.start(0.6f);
    }
    float next() {
        if (!sounding())
            return 0.0f;
        const float open = 1.0f - swing_ + swing_ * std::cos(kTau * turn_);
        turn_ += turnStep_;
        turn_ -= std::floor(turn_);
        return cut_(round_(pair_(1.0f, swell_()) * level_()) * open * (open_ = std::min(open_ + 0.00037f, 1.0f)));
    }
    bool sounding() const { return !level_.over(); }

private:
    efm::Pair pair_;
    efm::Fall level_, swell_;
    efm::LowCut cut_;
    efm::Smooth round_;
    float open_ = 1, swing_ = 0, turn_ = 0, turnStep_ = 0;
};

/// @brief EFM CY: four sines, each with its phase swung by a second one that never quite rests.
class EfmCymbal {
public:
    enum Knob { Pitch, Decay, Feedback, Cut, Mod, ModPitch, ModDecay, KnobCount };
    void hit(const float (&knob)[KnobCount]) {
        const float hz = efm::octaves(243.9f, knob[Pitch], 51.2f);
        ratio_ = (knob[ModPitch] + 8.0f) / 16.0f;
        for (int i = 0; i < 4; ++i) {
            step_[i] = hz * kRatio[i] / kRate;
            carrier_[i] = swing_[i] = raw_[i] = 0.0f;
        }
        feedback_ = knob[Feedback] / 53.0f;
        level_.start(0.075f, efm::decay(knob[Decay]));
        swell_.start(0.0755f * knob[Mod], expo(11500.0f * std::exp(0.0325f * knob[ModDecay])));
        round_.start(0.55f);
        rest_.start(0.6f, expo(24000.0f + 75.0f * knob[ModDecay]));
        cut_.start(efm::keepOf(knob[Cut]));
        cutMore_.start(1.0f - knob[Cut] / 470.0f);
    }
    float next() {
        if (!sounding())
            return 0.0f;
        const float index = swell_() + rest_();
        float y = 0.0f;
        for (int i = 0; i < 4; ++i) {
            raw_[i] = std::sin(kTau * carrier_[i] + index * std::sin(kTau * swing_[i]) + feedback_ * raw_[i]);
            y += raw_[i];
            carrier_[i] += step_[i];
            carrier_[i] -= std::floor(carrier_[i]);
            swing_[i] += step_[i] * ratio_;
            swing_[i] -= std::floor(swing_[i]);
        }
        return cutMore_(cut_(round_(y * level_())));
    }
    bool sounding() const { return !level_.over(); }

private:
    static constexpr float kRatio[4] = {1.0f, 1.4106f, 1.8004f, 2.6998f};
    float step_[4] = {}, carrier_[4] = {}, swing_[4] = {}, raw_[4] = {};
    float ratio_ = 0, feedback_ = 0;
    efm::Fall level_, swell_, rest_;
    efm::Smooth round_;
    efm::LowCut cut_, cutMore_;
};

/// @return the drum of an EFM machine number (32 BD ... 39 CY), or nothing for one without a model.
inline std::unique_ptr<Drum> makeEfm(int machine) {
    switch (machine) {
    case 32: return std::make_unique<DrumOf<EfmBass>>();
    case 33: return std::make_unique<DrumOf<EfmSnare>>();
    case 34: return std::make_unique<DrumOf<EfmTom>>();
    case 35: return std::make_unique<DrumOf<EfmClap>>();
    case 36: return std::make_unique<DrumOf<EfmRim>>();
    case 37: return std::make_unique<DrumOf<EfmCowbell>>();
    case 38: return std::make_unique<DrumOf<EfmHat>>();
    case 39: return std::make_unique<DrumOf<EfmCymbal>>();
    default: return nullptr;
    }
}

} // namespace machina
