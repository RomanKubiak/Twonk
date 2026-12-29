// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Dsp.hpp"

/// @file Pedals.hpp
/// @brief OpenRig FX's three distortions, one channel each, ported to C++ from the Rust of
///        github.com/Siryu6/openrig-fx v0.4.0 (plugins/greendrive, drive and blackdist;
///        GPL-3.0-or-later, see README.md). Full scale is 1 V at the pedals' inputs.
///
/// Each takes its settings with set() once a block and smooths them itself. After reset() it
/// starts from rest, at the next settings at once.
namespace orx {

/// @brief OR Green Drive: the mid-hump op-amp overdrive, its circuit solved at 4x the rate.
///
/// Two coupling sections (TIGHT, the OpenRig touch: 12 dB/octave from 5 to 700 Hz), then a
/// non-inverting op-amp with two antiparallel diodes, 51 pF and the drive pot in its feedback and
/// 4.7k + 47 nF to ground (the 720 Hz hump); then the fixed 723 Hz low pass and the active tone.
class GreenDrive {
public:
    enum Voicing { classic, fat, asymmetric };
    struct Settings {
        float drive = 50.0f, tone = 50.0f;   ///< %
        float tight = 5.0f;                  ///< Hz
        float level = 0.0f;                  ///< dB
        int voicing = classic;
    };
    void prepare(double rate);
    void reset() { fresh = true; }
    void set(const Settings& s);
    float process(float x);

private:
    void setDrive(float share);
    void setTone(float share);
    void setTight(float hz);
    void setVoicing(int v);
    double clip(double in);
    double toneStage(double in);

    double rate4 = 192000.0;
    std::array<Stage2x, 2> os;
    DcBlocker dc;
    Smoother driveNow, toneNow, tightNow, levelNow;
    int voicing = -1;
    bool fresh = true;
    // TIGHT: a capacitor in series, a resistor to ground, twice
    double gTight = 1.0, rTight = 1.0;
    std::array<Capacitor, 2> tightCap;
    // the clipping stage
    double gFeedbackCap = 1.0, rGainCap = 1.0, gLeg = 0.0, gFeedback = 1.0, before = 0.0;
    DiodePair diodes;
    Capacitor gainCap, feedbackCap;
    // the tone stage, its closed form
    double gLpCap = 1.0, rWiperCap = 1.0, gWiper = 0.0, k = 0.0, m = 0.0, rA = 0.0, rP = 0.0, u = 0.0, out = 0.0;
    Capacitor lpCap, wiperCap;
};

/// @brief OR Black Dist: the op-amp hard-clipping distortion, its circuit solved at 8x the rate.
///
/// An op-amp of up to 67 dB with its gain-bandwidth (1 MHz), slew rate (0.3 V/us) and rails
/// (3.5 V), 1k into two diodes to ground, and the passive filter.
class BlackDist {
public:
    enum Diodes { siliconPair, ledPair, none };
    struct Settings {
        float distortion = 50.0f, tone = 50.0f;   ///< %
        float level = 0.0f;                       ///< dB
        int diodes = siliconPair;
    };
    void prepare(double rate);
    void reset() { fresh = true; }
    void set(const Settings& s);
    float process(float x);

private:
    struct Leg {   // a resistor and a capacitor in series, to ground
        double r = 1.0, rCap = 1.0, g = 0.0;
        Capacitor cap;
        double source() const { return cap.seriesSource(rCap); }
        void update(double v, double e)
        {
            const double i = g * (v - e);
            cap.v = v - i * r;
            cap.i = i;
        }
    };
    void setDistortion(float share);
    void setTone(float share);
    double opAmp(double x);
    double clipper(double in);

    std::array<Stage2x, 3> os;
    DcBlocker dc;
    Smoother distortionNow, toneNow, levelNow;
    bool fresh = true;
    double half = 1.0;   ///< half a time step
    double gFeedbackCap = 1.0, gFeedback = 1.0, y = 0.0, slope = 0.0;
    Capacitor feedbackCap;
    std::array<Leg, 2> legs;
    DiodePair pair;
    bool clips = true;
    Leg filter;
    double node = 0.0, before = 0.0;
};

/// @brief OR Drive: boost, overdrive, distortion and fuzz by how their circuits behave - filters
///        round an anti-aliased curve at 4x the rate. A new mode crossfades in over 30 ms.
class Drive {
public:
    enum Mode { boost, overdrive, distortion, fuzz };
    struct Settings {
        int mode = overdrive;
        float drive = 50.0f, tone = 50.0f;   ///< %
        float bass = 0.0f, level = 0.0f;     ///< dB
    };
    void prepare(double rate);
    void reset() { fresh = true; }
    void set(const Settings& s);
    float process(float x);

private:
    static constexpr std::uint32_t period = 16;   ///< the filters follow the controls this often
    struct Controls {
        float drive = 0.0f, tone = 0.0f, bass = 0.0f, level = 0.0f;
    };
    struct Ramp {
        float value = 0.0f, step = 0.0f;
        void to(float target, std::uint32_t samples)
        {
            step = samples ? (target - value) / static_cast<float>(samples) : 0.0f;
            if (!samples) value = target;
        }
        float next() { return value += step; }
    };
    class Voice {
    public:
        void prepare(double sampleRate);
        void start(int m, const Controls& c);
        void configure(const Controls& c, std::uint32_t samples);
        float process(float in);
        int mode = boost;

    private:
        template <class Curve>
        float run(float in, float offset, float shift, const float* cleanIn);
        double rate = 48000.0;
        OnePole coupling, pathHp, pathLp, toneLp, toneHp;
        Shelf bass, toneShelf;
        std::array<Stage2x, 2> path, clean;
        Adaa shaper;
        float cleanPrev = 0.0f;
        DcBlocker dc;
        Ramp gain, out, blend;
    };
    Controls advance();

    Smoother driveNow, toneNow, bassNow, levelNow;
    Controls controls;
    std::array<Voice, 2> voices;
    std::size_t current = 0;
    int mode = overdrive;
    float fade = 0.0f, fadeStep = 1.0f;
    bool fading = false, fresh = true;
    std::uint32_t wait = 0;
};

}  // namespace orx
