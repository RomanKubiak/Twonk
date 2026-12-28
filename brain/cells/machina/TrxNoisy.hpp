#pragma once

#include "Curves.hpp"
#include "Kit.hpp"

/// The TRX drums made of noise and of the six metal oscillators, and the two built on fixed partials: clap, hats,
/// cymbal, maracas, rimshot, cowbell. Their response curves are in Curves.hpp.
namespace machina {

/// @brief TRX CP: four bursts of noise, the last one longer, and a tuned room behind them.
class TrxClap {
public:
    enum Knob { Clappy, Tone, Hard, Rich, Rate, Room, RoomSize, RoomTune, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        // the rise of the response comes before the overflow, its fall and the knobs after it
        Curve rise = curves::kClap, fall{};
        for (size_t b = kTop; b < rise.size(); ++b)
            fall[b] = rise[b] - rise[kTop], rise[b] = rise[kTop];
        add(fall, curves::kClapTone, knob[Tone]);
        add(fall, curves::kClapHard, knob[Hard]);
        add(fall, curves::kClapRich, knob[Rich]);
        rise_.set(rise);
        fall_.set(fall);
        const float gap = 40.0f + 6.75f * knob[Rate];
        start_[0] = 0;
        start_[1] = int(gap);
        start_[2] = int(2.13f * gap);
        start_[3] = int(2.95f * gap);
        const float rich = knob[Rich];
        const FivePoints first = {1.32f, 1.45f, 1.73f, 2.25f, 3.0f}, second = {1.02f, 1.15f, 1.33f, 1.45f, 1.56f}, third = {1.07f, 1.13f, 1.2f, 1.4f, 1.66f};
        size_[0] = across(first, knob[Clappy]) / (1.0f + 1.4f * std::max(rich - 64.0f, 0.0f) / 63.0f);
        size_[1] = across(second, knob[Clappy]);
        size_[2] = across(third, knob[Clappy]);
        size_[3] = 1.0f;
        const FivePoints burst = {4.595f, 5.35f, 6.087f, 6.7f, 7.4f}, last = {4.595f, 5.35f, 6.087f, 5.5f, 5.84f};
        const FivePoints tail = {5.0f, 5.5f, 6.1f, 6.84f, 7.614f}, part = {0.0f, 0.0f, 0.0f, 0.45f, 0.49f};
        burstFall_ = expo(std::exp(across(burst, rich)));
        lastFall_ = expo(std::exp(across(last, rich)));
        tailFall_ = expo(std::exp(across(tail, rich)));
        tail_ = across(part, rich);
        roomOn_ = knob[Room] > 0.0f;
        if (roomOn_) {
            Curve room{};
            add(room, curves::kClapRoomTune, knob[RoomTune]);
            wet_.set(room);
        }
        const FivePoints roomTime = {6.725f, 7.093f, 7.434f, 7.809f, 8.163f}, roomSize = {0.81f, 0.85f, 1.0f, 1.0f, 1.0f};
        roomLevel_ = knob[Room] / 100.0f * across(roomSize, knob[RoomSize]);
        roomFall_ = expo(std::exp(across(roomTime, knob[RoomSize])));
        level_ = slow_ = 0.0f;
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        for (int i = 0; i < 4; ++i)
            if (n_ == start_[i]) {
                level_ += size_[i];
                if (i == 3)
                    slow_ = tail_ * level_, level_ -= slow_;
            }
        float x = rise_(dice_() * (level_ + slow_));
        // too loud for the machine's arithmetic: it wraps around, which is the crunch of a rich clap
        x -= 2.0f * curves::kClapWrap * std::floor((x + curves::kClapWrap) / (2.0f * curves::kClapWrap));
        float y = fall_(x);
        level_ *= n_ < start_[3] ? burstFall_ : lastFall_;
        slow_ *= tailFall_;
        if (roomOn_) {
            y += wet_(dice_() * roomLevel_);
            roomLevel_ *= roomFall_;
        }
        if (++n_ > start_[3] + 256 && level_ + slow_ < 1.0e-6f && (!roomOn_ || roomLevel_ < 1.0e-5f))
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    int n_ = -1, start_[4] = {};
    static constexpr size_t kTop = 10; ///< 1789 Hz, the top of the response
    bool roomOn_ = false;
    float size_[4] = {}, level_ = 0, slow_ = 0, tail_ = 0, burstFall_ = 0, lastFall_ = 0, tailFall_ = 0, roomLevel_ = 0, roomFall_ = 0;
    CurveFilter rise_, fall_, wet_;
    Dice dice_{17};
};

/// @brief The six square oscillators behind the hats and the cymbal, each harmonic at the level a curve gives it.
class Metal {
public:
    void build(const Curve &curve, const std::array<float, 6> &mix = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}) {
        if (made_ && curve == curve_ && mix == mix_) { // the waves take long to add up: only when they have changed
            for (Wave &w : wave_)
                w.restart(phase_());
            return;
        }
        made_ = true;
        curve_ = curve;
        mix_ = mix;
        static constexpr float kHz[] = {386.87f, 432.3f, 512.8f, 551.25f, 760.4f, 848.0f};
        for (int i = 0; i < 6; ++i)
            wave_[i].build(kHz[i], phase_(), [&](int k) {
                float a = 1.27324f / float(k);
                if (k % 2 == 0) // only the lowest oscillator is lopsided
                    a = i ? 0.0f : k <= 32 ? curves::kMetalEven[size_t(k / 2 - 1)] : 0.03f;
                return a == 0.0f ? 0.0f : mix[size_t(i)] * a * gainAt(curve, kHz[i] * float(k));
            });
    }
    float operator()() {
        float sum = 0.0f;
        for (Wave &w : wave_)
            sum += w();
        return sum;
    }

private:
    bool made_ = false;
    Curve curve_{};
    std::array<float, 6> mix_{};
    Wave wave_[6];
    Dice dice_{19};
    float phase_() { return 0.5f + 0.4999f * dice_(); }
};

/// @brief TRX CH and OH: metal against noise, a long straight fade, then the tail GAP sets.
class TrxHat {
public:
    enum Knob { Gap, Decay, HighPass, LowPass, MetalKnob, KnobCount };
    explicit TrxHat(bool open) : open_(open) {}

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        Curve curve = curves::kHat;
        add(curve, curves::kHatHigh, knob[HighPass]);
        add(curve, curves::kHatLow, knob[LowPass]);
        metal_.build(curve);
        noise_.set(curve);
        const float m = knob[MetalKnob] / 127.0f;
        metalPart_ = 0.28f + 0.72f * m;
        noisePart_ = curves::kHatNoise * (1.0f - m);
        release_ = int(open_ ? 1200.0f + 277.0f * knob[Decay] : 64.0f * knob[Decay]);
        fall_ = expo(open_ ? 700.0f * std::exp(0.0236f * knob[Gap]) : 620.0f * std::exp(0.0138f * knob[Gap]));
        level_ = 1.0f;
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        if (n_ < release_)
            level_ = std::max(1.0f - float(n_) / 24100.0f * (1.15f - 0.15f * float(n_) / 24100.0f), 0.02f);
        else
            level_ *= fall_;
        const float y = (metalPart_ * metal_() + (noisePart_ > 0.0f ? noisePart_ * noise_(dice_()) : 0.0f)) * level_;
        if (++n_ > release_ && level_ < 1.0e-5f)
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    const bool open_;
    int n_ = -1, release_ = 0;
    float metalPart_ = 0, noisePart_ = 0, fall_ = 0, level_ = 0;
    Metal metal_;
    CurveFilter noise_;
    Dice dice_{23};
};

/// @brief TRX CY: the same metal twice, a body and a brighter top that dies sooner.
class TrxCymbal {
public:
    enum Knob { Rich, Decay, Top, TopTune, Size, Peak, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        Curve body = curves::kCymbalBody, top = curves::kCymbalTop;
        add(body, curves::kCymbalSize, knob[Size]);
        add(top, curves::kCymbalTopTune, knob[TopTune]);
        add(top, curves::kCymbalPeak, knob[Peak]);
        std::array<float, 6> mix;
        const float at = std::min(knob[Rich], 126.9f) / 16.0f;
        for (size_t i = 0; i < 6; ++i) {
            const auto &m = curves::kCymbalMix[i];
            mix[i] = m[size_t(at)] + (m[size_t(at) + 1] - m[size_t(at)]) * (at - std::floor(at));
        }
        body_.build(body, mix);
        top_.build(top, mix);
        const FivePoints time = {8.849f, 9.10f, 9.385f, 9.97f, 10.645f};
        const float samples = std::exp(across(time, knob[Decay]));
        bodyFall_ = expo(samples);
        topFall_ = expo(1.0f / (1.0f / samples + 1.0f / 11700.0f));
        // a blunt top takes some of the body with it
        const FivePoints blunt = {0.35f, 0.18f, 0.06f, 0.0f, 0.0f};
        bodyLevel_ = 1.0f - across(blunt, knob[Peak]) * std::min(knob[Top] / 90.0f, 1.0f);
        topLevel_ = across(curves::kCymbalTopLevel, knob[Top]);
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        const float y = body_() * bodyLevel_ + top_() * topLevel_;
        bodyLevel_ *= bodyFall_;
        topLevel_ *= topFall_;
        ++n_;
        if (bodyLevel_ < 1.0e-5f)
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    int n_ = -1;
    float bodyLevel_ = 0, topLevel_ = 0, bodyFall_ = 0, topFall_ = 0;
    Metal body_, top_;
};

/// @brief TRX MA: grains that swell, hold, die and come back, and a rattle under them.
class TrxMaracas {
public:
    enum Knob { Attack, Sustain, Reverse, Damp, Rattle, RattleType, Tone, Hard, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        Curve curve = curves::kMaracas;
        add(curve, curves::kMaracasTone, knob[Tone]);
        // a dark tone leaves HARD less to push
        Curve hard{};
        add(hard, curves::kMaracasHard, knob[Hard]);
        const float leaves = std::min(0.2f + 0.0125f * knob[Tone], 1.0f);
        for (size_t b = 0; b < curve.size(); ++b)
            curve[b] += leaves * hard[b];
        filter_.set(curve);
        rise_ = std::max(56.0f * knob[Attack], 1.0f);
        turn_ = 270.0f + 64.5f * knob[Sustain] + 56.0f * knob[Attack];
        swing_ = 15.5f * knob[Reverse];
        end_ = int(turn_ + 2.0f * swing_ + 500.0f + 32.0f * knob[Reverse]);
        const float d = knob[Damp];
        often_ = (d < 64.0f ? 1.4f - 0.0063f * d : 1.0f - 0.0108f * (d - 64.0f)) / 42.0f;
        rattle_ = curves::kMaracasRattle * knob[Rattle] / 127.0f;
        gather_ = 1.0f;
        thin_ = 0.8f * knob[RattleType] / 127.0f;
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        const float t = float(n_);
        float level = std::min(t / rise_, 1.0f);
        if (t > turn_ && swing_ > 0.0f)
            level = std::min(std::fabs(t - turn_ - swing_) / swing_, 1.0f);
        const float w = dice_();
        const float grain = std::fabs(w) < often_ ? (w > 0.0f ? 1.0f : -1.0f) : 0.0f;
        const float loose = dice_();
        low_ += 0.5f * (loose - low_);
        gather_ *= 0.999875f;
        dull_ += 0.55f * (loose - thin_ * low_ - dull_);
        const float y = level * (filter_(grain) + rattle_ * (1.0f - gather_) * dull_);
        if (++n_ > end_)
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    int n_ = -1, end_ = 0;
    float rise_ = 1, turn_ = 0, swing_ = 0, often_ = 0, rattle_ = 0, thin_ = 0, low_ = 0, dull_ = 0, gather_ = 0;
    CurveFilter filter_;
    Dice dice_{29};
};

/// @brief TRX RS: a click of fixed partials over a sine that runs on between hits.
class TrxRim {
public:
    enum Knob { Pitch, Decay, Dist, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        hz_ = 172.27f + 1.3457f * knob[Pitch];
        const FivePoints loud = {0.0493f, 0.0598f, 0.0654f, 0.0700f, 0.0731f};
        level_ = across(loud, knob[Pitch]);
        fall_ = expo(591.0f * std::exp(0.02935f * knob[Decay]));
        kink_ = knob[Dist] / 127.0f;
        for (size_t i = 0; i < curves::kRimClick.size(); ++i) {
            const curves::Partial &p = curves::kRimClick[i];
            const float turn = kTau * p.hz / kRate, r = p.samples > 0.0f ? expo(p.samples) : std::exp(-1.0f / p.samples);
            x_[i] = p.level * std::sin(kTau * p.phase);
            y_[i] = p.level * std::cos(kTau * p.phase);
            c_[i] = r * std::cos(turn);
            s_[i] = r * std::sin(turn);
        }
    }

    float next() {
        const float p = float(phase_);
        phase_ += double(hz_) / kRate;
        phase_ -= std::floor(phase_);
        if (n_ < 0)
            return 0.0f;
        const float half = p < 0.5f ? p * 2.0f : p * 2.0f - 1.0f, side = p < 0.5f ? 1.0f : -1.0f;
        const float kink = half < 0.17f ? 0.25f : -0.33f * std::max(1.0f - (half - 0.17f) / 0.6f, 0.0f);
        float y = level_ * (std::sin(kTau * p) + kink_ * side * kink);
        level_ *= fall_;
        if (n_ < 1400) {
            const float fade = std::min(float(1400 - n_) / 300.0f, 1.0f);
            float click = 0.0f;
            for (size_t i = 0; i < curves::kRimClick.size(); ++i) {
                click += x_[i];
                const float x = x_[i] * c_[i] + y_[i] * s_[i];
                y_[i] = y_[i] * c_[i] - x_[i] * s_[i];
                x_[i] = x;
            }
            y += click * fade;
        }
        ++n_;
        if (level_ < 1.0e-6f && n_ > 1400)
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    int n_ = -1;
    double phase_ = 0.3;
    float hz_ = 258, level_ = 0, fall_ = 0, kink_ = 0;
    std::array<float, curves::kRimClick.size()> x_{}, y_{}, c_{}, s_{};
};

/// @brief TRX CB: two square oscillators through one resonance.
class TrxCowbell {
public:
    enum Knob { Pitch, Decay, Enhance, Damp, Tone, Bump, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        const float hz[2] = {478.42f + 0.8847f * knob[Pitch], 661.5f + 1.0405f * knob[Pitch]};
        const float tone = knob[Tone] / 127.0f, own[2] = {1.29f - 0.76f * tone, 0.47f + 1.03f * tone};
        for (int v = 0; v < 2; ++v)
            wave_[v].build(hz[v], 0.0f, [&](int k) {
                float a;
                if (k % 2 == 0)
                    return 0.0f;
                if (k <= 5) {
                    const int row = v * 3 + k / 2;
                    a = curves::kBellBase[size_t(row)] * across(curves::kBellEnhance[size_t(row)], knob[Enhance]) * across(curves::kBellDamp[size_t(row)], knob[Damp]);
                    a *= gainAt(curves::kBellPitch, hz[v] * float(k)) / gainAt(curves::kBellPitch, (v ? 728.1f : 535.0f) * float(k));
                } else {
                    a = k / 2 < 12 ? curves::kBellHigh[size_t(k / 2)] * across(curves::kBellHighDamp, knob[Damp]) : 0.0f;
                }
                return a * own[v] * ((k / 2) & 1 ? -1.0f : 1.0f);
            });
        const FivePoints loud = {1.35f, 1.3f, 1.27f, 1.12f, 1.05f}, push = {0.0f, 0.02f, 0.2f, 1.25f, 3.1f}, until = {80.0f, 90.0f, 110.0f, 150.0f, 330.0f};
        fall_ = expo(60.6f * std::exp(0.044f * knob[Decay]));
        level_ = across(loud, knob[Decay]);
        push_ = across(push, knob[Bump]);
        until_ = across(until, knob[Bump]);
        turned_ = bend_ = 0.0f;
        const FivePoints ring = {1365.0f, 1300.0f, 1080.0f, 1000.0f, 800.0f};
        const float bumped = knob[Bump] * knob[Bump] / 16129.0f;
        ringHz_ = across(ring, knob[Enhance]);
        ringLevel_ = 0.1f * (1.0f + 0.3f * dice_()) * (1.0f + bumped);
        ringPhase_ = 0.5f + 0.4999f * dice_();
        ringFall_ = expo(40.0f + 40.0f * bumped);
        ringSize_ = 1.0f;
        ringStep_ = 1.0f / (40.0f + 40.0f * bumped);
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        // BUMP turns the two waves against each other and lets them come back
        if (push_ > 0.0f && n_ < 1200 && (n_ & 15) == 0) {
            const float t = float(n_ + 16);
            const float turned = push_ * (1.0f - std::exp(-t / 255.0f)) * std::exp(-std::pow(t / until_, 2.4f));
            bend_ = (turned - turned_) * kRate / 16.0f;
            turned_ = turned;
        } else if (n_ == 1200) {
            bend_ = 0.0f;
        }
        float y = level_ * (wave_[0](bend_) + wave_[1](-0.97f * bend_));
        if (ringSize_ > 1.0e-6f) {
            // the resonance starts from rest: it swallows the first periods and rings itself
            const float t = float(n_) * ringStep_;
            y *= 1.0f - (1.0f + t) * ringSize_;
            y += ringLevel_ * 2.71828f * t * ringSize_ * std::sin(kTau * (ringPhase_ + ringHz_ / kRate * float(n_)));
            ringSize_ *= ringFall_;
        }
        level_ *= fall_;
        ++n_;
        if (level_ < 1.0e-5f)
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    int n_ = -1;
    float level_ = 0, fall_ = 0, push_ = 0, until_ = 1, turned_ = 0, bend_ = 0;
    float ringHz_ = 0, ringLevel_ = 0, ringPhase_ = 0, ringFall_ = 0, ringSize_ = 0, ringStep_ = 0;
    Dice dice_{31};
    Wave wave_[2];
};

} // namespace machina
