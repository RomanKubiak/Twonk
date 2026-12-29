// SPDX-License-Identifier: GPL-3.0-or-later
#include "Pedals.hpp"

/// @file Pedals.cpp
/// @brief The three distortions (see Pedals.hpp). Values and equations are upstream's.
namespace orx {

namespace {
// upstream's output gains, dB: each pedal about as loud as its bypass at the middle of its gain
constexpr float greenMakeup = -8.1f, blackMakeup = -22.8f;
constexpr float driveMakeup[4] = {0.0f, -15.0f, -20.0f, -12.4f};
constexpr float diodeMakeup[3] = {0.0f, -7.3f, -11.4f};   // the LEDs and the rails, to the silicon's level
constexpr float knobMs = 30.0f, levelMs = 20.0f;
}  // namespace

// --- green --------------------------------------------------------------------------------------

void GreenDrive::prepare(double rate)
{
    rate4 = rate * 4.0;
    os[0].design(true);
    os[1].design(false);
    dc.set(rate, 3.0);
    const float fs = static_cast<float>(rate);
    driveNow.prepare(knobMs, fs);
    toneNow.prepare(knobMs, fs);
    tightNow.prepare(knobMs, fs, true);
    levelNow.prepare(levelMs, fs);
    gTight = 2.0 * 22e-9 * rate4;
    gFeedbackCap = 2.0 * 51e-12 * rate4;
    gLpCap = 2.0 * 220e-9 * rate4;
    rWiperCap = 1.0 / (2.0 * 220e-9 * rate4);
    gWiper = 1.0 / (220.0 + rWiperCap);
    voicing = -1;
    fresh = true;
}

void GreenDrive::setDrive(float share)
{
    gFeedback = 1.0 / (51e3 + 500e3 * static_cast<double>(audioTaper(share))) + gFeedbackCap;
}

void GreenDrive::setTight(float hz)
{
    rTight = 1.0 / (2.0 * pi * static_cast<double>(std::clamp(hz, 5.0f, 700.0f)) * 22e-9);
}

void GreenDrive::setTone(float share)
{
    // both inputs of the tone's op-amp sit at one voltage; the pot between them, its wiper to
    // ground through 220 ohms and 220 nF: towards + it shunts the signal's treble, towards - the
    // feedback's
    const double t = static_cast<double>(std::clamp(share, 0.0f, 1.0f));
    const double plus = 1.0 / std::max(t * 20e3, 1.0), minus = 1.0 / std::max((1.0 - t) * 20e3, 1.0);
    const double g7 = 1.0 / 1e3, g8 = 1.0 / 1e3, s = plus + minus + gWiper;
    k = plus * gWiper / s;
    m = g8 * k / (g8 + k);
    rA = 1.0 / (g7 + gLpCap + m);
    rP = 1.0 / (g8 + k);
    u = gWiper / s;
    out = 1e3 * minus;
}

void GreenDrive::setVoicing(int v)
{
    voicing = v;
    rGainCap = 1.0 / ((v == fat ? 100e-9 : 47e-9) * 2.0 * rate4);
    gLeg = 1.0 / (4.7e3 + rGainCap);
    diodes = DiodePair(silicon, v == asymmetric ? 2 : 1, 1);
}

void GreenDrive::set(const Settings& s)
{
    if (s.voicing != voicing) setVoicing(s.voicing);
    if (!fresh) {
        driveNow.to(s.drive);
        toneNow.to(s.tone);
        tightNow.to(s.tight);
        levelNow.to(s.level);
        return;
    }
    fresh = false;
    driveNow.reset(s.drive);
    toneNow.reset(s.tone);
    tightNow.reset(s.tight);
    levelNow.reset(s.level);
    setDrive(0.01f * s.drive);
    setTone(0.01f * s.tone);
    setTight(s.tight);
    for (Stage2x& stage : os) stage.reset();
    tightCap = {};
    gainCap = feedbackCap = lpCap = wiperCap = Capacitor{};
    before = 0.0;
    dc.reset();
}

double GreenDrive::clip(double in)
{
    // what the gain leg draws flows through the drive pot, the 51 pF and the diodes
    const double leg = gLeg * (in - gainCap.seriesSource(rGainCap));
    const double j = feedbackCap.source(gFeedbackCap);
    const double last = feedbackCap.v;
    const double v = diodes.solve(gFeedback, leg + j, 2.0 * last - before);
    before = last;
    gainCap.v = in - leg * 4.7e3;
    gainCap.i = leg;
    feedbackCap.update(v, gFeedbackCap, j);
    return in + v;
}

double GreenDrive::toneStage(double in)
{
    const double j5 = lpCap.source(gLpCap), e6 = wiperCap.seriesSource(rWiperCap);
    const double va = (in / 1e3 + j5 + m * e6) * rA;
    const double vp = (va / 1e3 + k * e6) * rP;
    const double du = u * (vp - e6), wiper = vp - du, i6 = gWiper * (wiper - e6);
    lpCap.update(va, gLpCap, j5);
    wiperCap.v = wiper - i6 * 220.0;
    wiperCap.i = i6;
    return vp + out * du;
}

float GreenDrive::process(float x)
{
    if (!driveNow.settled()) setDrive(0.01f * driveNow.next());
    if (!toneNow.settled()) setTone(0.01f * toneNow.next());
    if (!tightNow.settled()) setTight(tightNow.next());
    const float gain = dbToGain(greenMakeup + levelNow.next());
    const std::array<float, 2> two = os[0].upsample(x);
    std::array<float, 2> half{};
    for (std::size_t h = 0; h < 2; ++h) {
        std::array<float, 2> four = os[1].upsample(two[h]);
        for (float& sample : four) {
            double v = static_cast<double>(sample);
            for (Capacitor& c : tightCap) {
                const double j = c.source(gTight), o = rTight * ((gTight * v - j) / (1.0 + gTight * rTight));
                c.update(v - o, gTight, j);
                v = o;
            }
            sample = static_cast<float>(toneStage(clip(v)));
        }
        half[h] = os[1].downsample(four);
    }
    return dc.process(os[0].downsample(half)) * gain;
}

// --- black --------------------------------------------------------------------------------------

void BlackDist::prepare(double rate)
{
    const double rate8 = rate * 8.0;
    os[0].design(true);
    os[1].design(false);
    os[2].design(false);
    dc.set(rate, 3.0);
    const float fs = static_cast<float>(rate);
    distortionNow.prepare(knobMs, fs);
    toneNow.prepare(knobMs, fs);
    levelNow.prepare(levelMs, fs);
    half = 0.5 / rate8;
    gFeedbackCap = 2.0 * 100e-12 * rate8;
    const auto leg = [&](double r, double c) {
        Leg l;
        l.r = r;
        l.rCap = 1.0 / (2.0 * c * rate8);
        l.g = 1.0 / (r + l.rCap);
        return l;
    };
    legs = {leg(47.0, 2.2e-6), leg(560.0, 4.7e-6)};
    filter = leg(1.5e3, 3.3e-9);
    fresh = true;
}

void BlackDist::setDistortion(float share)
{
    gFeedback = 1.0 / std::max(100e3 * static_cast<double>(audioTaper(share)), 1.0) + gFeedbackCap;
}

void BlackDist::setTone(float share)
{
    filter.r = 1.5e3 + 100e3 * static_cast<double>(audioTaper(1.0f - share));   // the pot turns the other way
    filter.g = 1.0 / (filter.r + filter.rCap);
}

void BlackDist::set(const Settings& s)
{
    const int kind = std::clamp(s.diodes, 0, 2);
    pair = DiodePair(kind == ledPair ? led : silicon, 1, 1);
    clips = kind != none;
    const float level = s.level + diodeMakeup[kind];
    if (!fresh) {
        distortionNow.to(s.distortion);
        toneNow.to(s.tone);
        levelNow.to(level);
        return;
    }
    fresh = false;
    distortionNow.reset(s.distortion);
    toneNow.reset(s.tone);
    levelNow.reset(level);
    setDistortion(0.01f * s.distortion);
    setTone(0.01f * s.tone);
    for (Stage2x& stage : os) stage.reset();
    feedbackCap = filter.cap = legs[0].cap = legs[1].cap = Capacitor{};
    y = slope = node = before = 0.0;
    dc.reset();
}

double BlackDist::opAmp(double x)
{
    constexpr double gbw = 2.0 * pi * 1e6, slew = 0.3e6, rail = 3.5;
    // the inverting input is alpha y + beta: the feedback's current and the legs' meet there
    const double j = feedbackCap.source(gFeedbackCap), e0 = legs[0].source(), e1 = legs[1].source();
    const double sum = gFeedback + legs[0].g + legs[1].g;
    const double alpha = gFeedback / sum, beta = (legs[0].g * e0 + legs[1].g * e1 - j) / sum;
    // a trapezoidal step of the op-amp's single pole, no faster than its slew rate, in its rails
    const double carried = y + half * slope;
    const double linear = (carried + half * gbw * (x - beta)) / (1.0 + half * gbw * alpha);
    slope = std::clamp(gbw * (x - alpha * linear - beta), -slew, slew);
    y = carried + half * slope;
    if (std::fabs(y) > rail) {
        y = std::clamp(y, -rail, rail);
        slope = 0.0;
    }
    const double minus = alpha * y + beta;
    feedbackCap.update(y - minus, gFeedbackCap, j);
    legs[0].update(minus, e0);
    legs[1].update(minus, e1);
    return y;
}

double BlackDist::clipper(double in)
{
    constexpr double gClip = 1.0 / 1e3;
    const double e = filter.source(), g = gClip + filter.g, i = gClip * in + filter.g * e;
    const double v = clips ? pair.solve(g, i, 2.0 * node - before) : i / g;
    before = node;
    node = v;
    filter.update(v, e);
    return filter.cap.v;
}

float BlackDist::process(float x)
{
    if (!distortionNow.settled()) setDistortion(0.01f * distortionNow.next());
    if (!toneNow.settled()) setTone(0.01f * toneNow.next());
    const float gain = dbToGain(blackMakeup + levelNow.next());
    const std::array<float, 2> two = os[0].upsample(x);
    std::array<float, 2> halves{};
    for (std::size_t h = 0; h < 2; ++h) {
        const std::array<float, 2> four = os[1].upsample(two[h]);
        std::array<float, 2> quarter{};
        for (std::size_t q = 0; q < 2; ++q) {
            std::array<float, 2> eight = os[2].upsample(four[q]);
            for (float& sample : eight) sample = static_cast<float>(clipper(opAmp(static_cast<double>(sample))));
            quarter[q] = os[2].downsample(eight);
        }
        halves[h] = os[1].downsample(quarter);
    }
    return dc.process(os[0].downsample(halves)) * gain;
}

// --- drive --------------------------------------------------------------------------------------

namespace {
constexpr float clipLevel = 0.5f;   // of the diodes, full scale 1
constexpr float fuzzBias = 0.3f;    // of the fuzz stage, in clipping levels: what makes it asymmetric

struct Tanh {
    static double eval(double x) { return std::tanh(x); }
    static double integral(double x)   // ln cosh x, without overflow
    {
        const double a = std::fabs(x);
        return a + std::log1p(std::exp(-2.0 * a)) - 0.69314718055994530942;
    }
};
struct Cubic {   // a hard knee reached with a continuous slope: diodes to ground
    static double eval(double x) { return std::fabs(x) < 1.0 ? x * (1.5 - 0.5 * x * x) : std::copysign(1.0, x); }
    static double integral(double x)
    {
        const double a = std::fabs(x), x2 = x * x;
        return a < 1.0 ? x2 * (0.75 - 0.125 * x2) : a - 0.375;
    }
};
struct Fuzz {   // a transistor saturating on one side, the other's slow cutoff on the other
    static constexpr double stretch = 1.5, cutoff = 0.7;
    static double eval(double x) { return x >= 0.0 ? Cubic::eval(x / stretch) : x / (1.0 - x / cutoff); }
    static double integral(double x)
    {
        return x >= 0.0 ? stretch * Cubic::integral(x / stretch) : cutoff * (-x - cutoff * std::log1p(-x / cutoff));
    }
};
}  // namespace

void Drive::Voice::prepare(double sampleRate)
{
    rate = sampleRate;
    for (std::size_t i = 0; i < 2; ++i) {
        path[i].design(i == 0);
        clean[i].design(i == 0);
    }
    pathHp.set(rate, 720.0);
    pathLp.set(rate, 10000.0);
    toneHp.set(rate, 1200.0);
    dc.set(rate, 5.0);
}

void Drive::Voice::start(int m, const Controls& c)
{
    mode = m;
    // the high-gain circuits take less bass in, which would flub
    coupling.set(rate, m == boost || m == overdrive ? 20.0 : 80.0);
    toneLp.set(rate, 400.0);
    for (OnePole* p : {&coupling, &pathHp, &pathLp, &toneLp, &toneHp}) p->reset();
    bass.reset();
    toneShelf.reset();
    dc.reset();
    for (std::size_t i = 0; i < 2; ++i) {
        path[i].reset();
        clean[i].reset();
    }
    cleanPrev = 0.0f;
    if (m == fuzz) shaper.prime<Fuzz>(fuzzBias);
    else if (m == distortion) shaper.prime<Cubic>(0.0f);
    else shaper.prime<Tanh>(0.0f);
    configure(c, 0);
}

void Drive::Voice::configure(const Controls& c, std::uint32_t samples)
{
    const double nyquist = 0.45 * rate, tone = static_cast<double>(c.tone);
    bass.low(rate, 150.0, static_cast<double>(c.bass));
    float g = 1.0f;
    switch (mode) {
    case boost:
        toneShelf.high(rate, 1500.0, (tone - 0.5) * 20.0);
        g = dbToGain(20.0f * c.drive);
        break;
    case overdrive: {
        // the drive pot and 51k over 4.7k to ground, 51 pF across: more gain, less treble
        const double r = 51e3 + static_cast<double>(audioTaper(c.drive)) * 500e3;
        pathLp.set(rate, std::min(1.0 / (2.0 * pi * r * 51e-12), nyquist));
        toneShelf.high(rate, 1000.0, -15.0 + 20.0 * tone);
        g = static_cast<float>(r / 4.7e3) / clipLevel;
        break;
    }
    case distortion: {
        // the op-amp's gain-bandwidth closes the top as the gain rises
        const float lift = dbToGain(6.0f + 60.0f * c.drive);
        pathLp.set(rate, std::min(3e6 / static_cast<double>(lift), nyquist));
        toneLp.set(rate, 475.0 * std::pow(16000.0 / 475.0, tone));
        g = lift / clipLevel;
        break;
    }
    default:
        blend.to(c.tone, samples);
        g = dbToGain(20.0f + 40.0f * c.drive) / clipLevel;
        break;
    }
    gain.to(g, samples);
    out.to(dbToGain(driveMakeup[mode] + c.level), samples);
}

template <class Curve>
float Drive::Voice::run(float in, float offset, float shift, const float* cleanIn)
{
    // a clean signal rides through filters of its own, and the shaper's half-sample mean, so that
    // the two stay aligned where they sum
    const std::array<float, 2> two = path[0].upsample(in);
    const std::array<float, 2> cleanTwo = cleanIn ? clean[0].upsample(*cleanIn) : std::array<float, 2>{};
    std::array<float, 2> half{};
    for (std::size_t h = 0; h < 2; ++h) {
        std::array<float, 2> four = path[1].upsample(two[h]);
        const std::array<float, 2> cleanFour = cleanIn ? clean[1].upsample(cleanTwo[h]) : std::array<float, 2>{};
        for (std::size_t j = 0; j < 2; ++j) {
            four[j] = shaper.process<Curve>(four[j] + offset) - shift;
            if (cleanIn) {
                four[j] += 0.5f * (cleanFour[j] + cleanPrev);
                cleanPrev = cleanFour[j];
            }
        }
        half[h] = path[1].downsample(four);
    }
    return path[0].downsample(half);
}

float Drive::Voice::process(float in)
{
    const float x = bass.process(coupling.highpass(in));
    const float g = gain.next();
    float y = 0.0f;
    switch (mode) {
    case boost: y = toneShelf.process(dc.process(run<Tanh>(g * x, 0.0f, 0.0f, nullptr))); break;
    case overdrive: {   // the clean signal, and the clipped, mid-focused gain path
        const float p = pathLp.lowpass(g * pathHp.highpass(x)), dry = x / clipLevel;
        y = toneShelf.process(dc.process(clipLevel * run<Tanh>(p, 0.0f, 0.0f, &dry)));
        break;
    }
    case distortion: y = toneLp.lowpass(dc.process(clipLevel * run<Cubic>(pathLp.lowpass(g * x), 0.0f, 0.0f, nullptr))); break;
    default: {
        const float rest = static_cast<float>(Fuzz::eval(static_cast<double>(fuzzBias)));
        const float shaped = dc.process(clipLevel * run<Fuzz>(g * x, fuzzBias, rest, nullptr));
        const float lo = toneLp.lowpass(shaped), hi = toneHp.highpass(shaped);
        y = lo + (hi - lo) * blend.next();
        break;
    }
    }
    return y * out.next();
}

void Drive::prepare(double rate)
{
    const float fs = static_cast<float>(rate);
    for (Smoother* s : {&driveNow, &toneNow, &bassNow}) s->prepare(knobMs, fs);
    levelNow.prepare(levelMs, fs);
    for (Voice& v : voices) v.prepare(rate);
    fadeStep = 1.0f / std::max(1.0f, std::floor(0.030f * fs));
    fresh = true;
}

Drive::Controls Drive::advance()
{
    return {0.01f * driveNow.skip(period), 0.01f * toneNow.skip(period), bassNow.skip(period), levelNow.skip(period)};
}

void Drive::set(const Settings& s)
{
    mode = std::clamp(s.mode, 0, 3);
    if (!fresh) {
        driveNow.to(s.drive);
        toneNow.to(s.tone);
        bassNow.to(s.bass);
        levelNow.to(s.level);
        return;
    }
    fresh = false;
    driveNow.reset(s.drive);
    toneNow.reset(s.tone);
    bassNow.reset(s.bass);
    levelNow.reset(s.level);
    controls = advance();
    voices[current].start(mode, controls);
    fading = false;
    wait = period;
}

float Drive::process(float x)
{
    if (wait == 0) {
        controls = advance();
        voices[current].configure(controls, period);
        if (fading) voices[1 - current].configure(controls, period);
        wait = period;
    }
    --wait;
    if (!fading && mode != voices[current].mode) {   // a new mode waits for the last crossfade to end
        current = 1 - current;
        voices[current].start(mode, controls);
        fade = 0.0f;
        fading = true;
    }
    if (!fading) return voices[current].process(x);
    fade = std::min(1.0f, fade + fadeStep);
    const float fresher = voices[current].process(x), older = voices[1 - current].process(x);
    if (fade >= 1.0f) fading = false;
    return older + (fresher - older) * fade;
}

}  // namespace orx
