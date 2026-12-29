#pragma once

#include "Kit.hpp"

/// The TRX drums made of tones: snare (with its noise), toms and congas, rimshot, claves, cowbell, second bass drum.
namespace machina {

/// @brief TRX SD: two sines, driven hard at the start, and a gated noise.
class TrxSnare {
public:
    enum Knob { Pitch, Decay, Bump, BumpDecay, Snap, Tone, Tune, Clip, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        const float hz = 172.27f + 1.3457f * knob[Pitch];
        step_[0] = hz;
        step_[1] = hz * (1.4453f + knob[Tune] / 512.0f);
        phase_[0] = phase_[1] = 0.0;
        second_ = knob[Tone] / 256.0f;
        fall_ = expo(591.0f * std::exp(0.02347f * knob[Decay]));
        level_ = 0.3272f;
        bump_ = 0.1165f * knob[Bump] * knob[Bump];
        bumpFall_ = expo(151.0f * std::exp(0.0146f * knob[BumpDecay]));
        drive_ = 64.0f;
        driveFall_ = std::exp(-32.0f / (57.0f * std::exp((knob[Clip] < 64.0f ? 0.0475f : 0.0482f) * (knob[Clip] - 64.0f))));
        rounded_ = 0.0f;
        snap_ = knob[Snap] / 64.0f;
        ring_ = std::max(knob[Snap] - 64.0f, 0.0f) / 63.0f;
        rise_.set(Biquad::Kind::High, 2700.0f, 0.92f);
        slope_.set(Biquad::Kind::Low, 5200.0f, 0.55f);
        body_.set(Biquad::Kind::Band, 1450.0f, 4.5f);
        rise_.clear(), slope_.clear(), body_.clear();
        snapLevel_ = 1.0f;
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        if ((n_ - 27) % 32 == 0)
            drive_ *= driveFall_;
        const float a = std::sin(kTau * float(phase_[0])), b = std::sin(kTau * float(phase_[1]));
        const float x = std::clamp((1.0f + drive_) * (a + (b - a) * second_), -1.0f, 1.0f);
        rounded_ += 0.45f * (x - rounded_);
        float y = rounded_ * level_;
        const float bend = n_ < 370 ? bump_ * std::max(float(n_) - 19.0f, 0.0f) / 351.0f : bump_;
        if (n_ >= 370)
            bump_ *= bumpFall_;
        for (int i = 0; i < 2; ++i) {
            phase_[i] += double(step_[i] + bend) / kRate;
            phase_[i] -= std::floor(phase_[i]);
        }
        if (snap_ > 0.0f && n_ < 3968) {
            const float w = dice_();
            const float gate = n_ < 3840 ? 1.0f : float(3968 - n_) / 128.0f;
            y += gate * snapLevel_ * (snap_ * kSnapGain * slope_(rise_(w)) + ring_ * kRingGain * body_(w));
            if (n_ > 700)
                snapLevel_ *= kSnapFall;
        }
        level_ *= fall_;
        ++n_;
        if (level_ < 1.0e-6f && n_ > 3968)
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    static constexpr float kSnapGain = 0.225f, kRingGain = 0.95f, kSnapFall = 0.998741f;
    int n_ = -1;
    double phase_[2] = {};
    float step_[2] = {};
    float second_ = 0, fall_ = 0, level_ = 0, bump_ = 0, bumpFall_ = 0, drive_ = 0, driveFall_ = 0, rounded_ = 0;
    float snap_ = 0, ring_ = 0, snapLevel_ = 0;
    Dice dice_{7};
    Biquad rise_, slope_, body_;
};

/// @brief TRX XT and XC: a short fixed attack, then a sine from zero under a ceiling whose flat tops can sag.
class TrxTom {
public:
    enum Knob { Pitch, Decay, Ramp, RampDecay, Damp, Dist, DistType, KnobCount };
    explicit TrxTom(bool conga) : conga_(conga) {}

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        const FivePoints tom = {72.02f, 102.94f, 144.69f, 205.23f, 287.33f}, conga = {86.78f, 121.80f, 172.92f, 244.26f, 341.18f};
        hz_ = across(conga_ ? conga : tom, knob[Pitch]);
        // Between the measured points the pitch is exponential, not straight.
        const float lowest = conga_ ? 86.5f : 72.3f, fine = knob[Pitch] / 32.0f;
        if (std::fabs(fine - std::round(fine)) > 0.01f && knob[Pitch] < 127.0f)
            hz_ = lowest * std::exp2(knob[Pitch] / 64.0f);
        fall_ = expo(369.5f * std::exp((conga_ ? 0.02936f : 0.04034f) * knob[Decay]));
        bend_ = 2.713f * knob[Ramp];
        bendFall_ = 1.0f - (9.46e-4f - 7.16e-6f * knob[RampDecay]);
        attack_ = 1.0f + knob[Damp] / 128.0f;
        level_ = 0.5255f * (1.0f - knob[Damp] / 256.0f);
        ceiling_ = 0.523f - 0.003063f * knob[Dist];
        sag_ = 1.16e-7f * knob[DistType] * knob[DistType];
        held_ = 0.0f;
        clipping_ = false;
        phase_ = 0.0;
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        const int start = conga_ ? 32 : 59;
        if (n_ < start) {
            const float x = attack_ * (conga_ ? along(kConga, float(n_)) : along(kTom, float(n_)));
            ++n_;
            return x;
        }
        ++n_;
        const float x = -level_ * std::sin(kTau * float(phase_));
        phase_ += double(hz_ + bend_) / kRate;
        phase_ -= std::floor(phase_);
        bend_ *= bendFall_;
        level_ *= fall_;
        if (level_ < 1.0e-6f)
            n_ = -1;
        const float size = std::fabs(x);
        if (size <= ceiling_) {
            clipping_ = false;
            return x;
        }
        held_ = clipping_ ? held_ - sag_ : ceiling_; // it sags through zero and out on the other side
        clipping_ = true;
        return x < 0.0f ? -held_ : held_;
    }

    bool sounding() const { return n_ >= 0; }

private:
    static constexpr Corner kTom[] = {{0, 0.003f}, {2, 0.047f}, {4, 0.097f}, {6, 0.136f}, {8, 0.163f}, {11, 0.187f}, {14, 0.197f},
                                      {17, 0.194f}, {20, 0.183f}, {30, 0.145f}, {35, 0.126f}, {38, 0.111f}, {42, 0.086f}, {48, 0.052f}, {59, 0.0f}};
    static constexpr Corner kConga[] = {{0, 0.003f}, {2, 0.043f}, {3, 0.095f}, {4, 0.145f}, {5, 0.185f}, {6, 0.214f}, {8, 0.243f},
                                        {10, 0.248f}, {13, 0.233f}, {17, 0.194f}, {24, 0.108f}, {29, 0.039f}, {32, 0.0f}};
    const bool conga_;
    bool clipping_ = false;
    int n_ = -1;
    double phase_ = 0;
    float hz_ = 0, fall_ = 0, bend_ = 0, bendFall_ = 0, attack_ = 1, level_ = 0, ceiling_ = 1, sag_ = 0, held_ = 0;
};

/// @brief TRX B2: a sine that runs on between hits, with a tick, noise, coarser steps and drive before the envelope.
class TrxSecondBass {
public:
    enum Knob { Pitch, Decay, Ramp, Hold, Tick, Noise, Dirt, Dist, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        const float p = knob[Pitch];
        hz_ = 10.6f + 0.49f * p + 0.00207f * p * p;
        bend_ = 3.04f * knob[Ramp];
        fall_ = expo(36.7f * std::exp(0.0699f * knob[Decay]));
        const FivePoints hold = {4.868f, 6.991f, 9.060f, 11.014f, 13.08f}; // logarithms of samples
        hold_ = int(std::exp(across(hold, knob[Hold])));
        tick_ = 0.0163f * knob[Tick];
        noise_ = 0.084f * knob[Noise] / 127.0f;
        steps_ = 0.0f;
        static constexpr int kBits[] = {6, 5, 4, 4, 3, 2, 2, 1, 1, 0}; // from DIRT 32, by eights
        if (knob[Dirt] >= 28.0f)
            steps_ = float(1 << kBits[std::min(int((knob[Dirt] - 28.0f) / 8.0f), 9)]);
        gain_ = 1.0f + 0.0076f * knob[Dist] * knob[Dist];
        level_ = 1.0f;
    }

    float next() {
        float w = std::sin(kTau * float(phase_));
        phase_ += double(hz_ + bend_) / kRate;
        phase_ -= std::floor(phase_);
        bend_ *= 0.999487f;
        if (n_ < 0)
            return 0.0f;
        w = std::clamp(w * gain_, -1.0f, 1.0f);
        if (steps_ > 0.0f)
            w = std::round(w * steps_) / steps_;
        w = rounded_ += 0.45f * (w - rounded_);
        const float open = std::min(float(n_) / 52.0f, 1.0f);
        const float x = 0.2643f * w * open * level_ + tick_ * std::min(float(n_) / 3.0f, 1.0f) + noise_ * dice_();
        tick_ *= 0.9011f;
        noise_ *= 0.99768f;
        if (++n_ > hold_)
            level_ *= fall_;
        if (level_ < 1.0e-6f && n_ > 4000)
            n_ = -1;
        return std::clamp(x, -0.525f, 0.525f);
    }

    bool sounding() const { return n_ >= 0; }

private:
    int n_ = -1, hold_ = 0;
    double phase_ = 0.17;
    float hz_ = 50, bend_ = 0, fall_ = 0, tick_ = 0, noise_ = 0, rounded_ = 0, steps_ = 0, gain_ = 1, level_ = 0;
    Dice dice_{11};
};

/// @brief TRX CL: two sines ringing up, the first of them held back by DUAL.
class TrxClaves {
public:
    enum Knob { Pitch, Decay, Dual, Enhance, Tune, Click, KnobCount };

    void hit(const float (&knob)[KnobCount]) {
        n_ = 0;
        hz_[0] = 942.8f + 17.2205f * knob[Pitch];
        hz_[1] = 942.8f + 17.2205f * knob[Tune];
        late_ = 32 + int(4.03f * knob[Dual]);
        const float ratio = std::log2(hz_[1] / hz_[0]);
        static constexpr float kAt[] = {-1.75f, -1.11f, -0.67f, -0.45f, 0.0f, 0.34f, 0.61f, 1.12f, 1.50f};
        static constexpr float kLevel[] = {0.004f, 0.0055f, 0.055f, 0.171f, 0.43f, 0.26f, 0.24f, 0.10f, 0.118f};
        static constexpr float kSum[] = {0.0f, 0.004f, 0.016f, 0.017f, 0.02f, 0.052f, 0.0065f, 0.0f, 0.05f};
        const auto curve = [&](const float *y) {
            int i = 1;
            while (i < 8 && kAt[i] < ratio)
                ++i;
            const float t = std::clamp((ratio - kAt[i - 1]) / (kAt[i] - kAt[i - 1]), 0.0f, 1.0f);
            return y[i - 1] + (y[i] - y[i - 1]) * t;
        };
        const FivePoints main = {0.175f, 0.144f, 0.155f, 0.169f, 0.155f}, fall = {5.91f, 6.87f, 7.79f, 8.73f, 9.62f};
        const float enhance = (1.0f + 0.0045f * knob[Enhance]) * (1.0f + 0.35f * std::clamp((knob[Pitch] - 68.0f) / 24.0f, 0.0f, 1.0f) * knob[Enhance] / 127.0f);
        a_ = across(main, knob[Pitch]) * enhance;
        b_ = across(main, knob[Pitch]) * curve(kLevel) * (1.0f + 0.0031f * knob[Enhance]);
        sum_ = across(main, knob[Pitch]) * curve(kSum);
        fall_ = expo(std::exp(across(fall, knob[Decay])));
        level_ = 1.0f;
        click_ = 0.00025f * knob[Click];
        phase_[0] = 0.0;
        phase_[1] = 0.0;
        apart_ = 0.58f + 0.0015f * knob[Dual];
        ring_[0] = ring_[1] = 0.0f;
    }

    float next() {
        if (n_ < 0)
            return 0.0f;
        if (n_ == late_) // how the two meet: nearly against each other, less so the later
            phase_[0] = phase_[1] + apart_;
        const float p = float(phase_[0]), q = float(phase_[1]);
        ring_[1] += 0.05f * (1.0f - ring_[1]);
        if (n_ >= late_)
            ring_[0] += 0.05f * (1.0f - ring_[0]);
        const float both = ring_[0] * ring_[1];
        float y = a_ * ring_[0] * (std::sin(kTau * p) + 0.012f * std::sin(3.0f * kTau * p)) + b_ * ring_[1] * std::sin(kTau * q)
            + both * (sum_ * std::sin(kTau * (2.0f * p - q)) + 0.06f * b_ * std::sin(kTau * (2.0f * p + q)));
        y = y * level_ - click_ * (dice_() * 0.3f + 1.0f) * std::cos(0.35f * float(n_));
        click_ *= 0.94f;
        level_ *= fall_;
        for (int i = 0; i < 2; ++i) {
            phase_[i] += double(hz_[i]) / kRate;
            phase_[i] -= std::floor(phase_[i]);
        }
        ++n_;
        if (level_ < 1.0e-5f)
            n_ = -1;
        return y;
    }

    bool sounding() const { return n_ >= 0; }

private:
    int n_ = -1, late_ = 0;
    double phase_[2] = {};
    float hz_[2] = {}, ring_[2] = {}, a_ = 0, b_ = 0, sum_ = 0, fall_ = 0, level_ = 0, click_ = 0, apart_ = 0;
    Dice dice_{13};
};

} // namespace machina
