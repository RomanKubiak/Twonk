#include "Tb303.hpp"

// Open303's headers take these for granted and warn about their own type punning; neither
// is ours to fix, so they are provided and quietened here rather than in the submodule.
#include <climits>
#include <cstring>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstrict-aliasing"
#include "rosic_Open303.h"
#pragma GCC diagnostic pop

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file Tb303.cpp
/// @brief Open303 with the mods, and the sequencer that plays it (Tb303.hpp).

/// @brief Open303 with the mods: its own per-sample loop, the original's with the extras worked
///        in, so the submodule stays as it is. Everything it needs is protected, not private.
struct Modded303 : rosic::Open303 {
    // its own sequencer, in place of Open303's: pattern length, shuffle, ties and transpose,
    // which the AcidSequencer has none of
    std::array<Tb303::Step, Tb303::steps> notes{};
    int length = Tb303::steps;
    double swing = 0.0;          ///< 0..0.33 of a step: the even steps longer, the odd ones shorter
    int shift = 0;               ///< transpose, semitones
    double stepSamples = 6000.0; ///< a 16th at the tempo
    bool seqRunning = false;
    int seqStep = -1;
    double countdown = 0.0;
    int heldNote = -1;
    Tb303::Status last;          ///< what the last step was
    double extGain = 0.0;        ///< FILTER IN
    double extIn = 0.0;          ///< this sample of the input
    static constexpr int baseNote = 48;   ///< the pattern's C, with no transpose: C3

    double rate() const { return sampleRate; }   ///< the sample rate, for the step length
    void startSequencer() { seqRunning = true; seqStep = -1; countdown = 0.0; slideToNextNote = false; }
    void stopSequencer()
    {
        seqRunning = false;
        if (heldNote >= 0)
            releaseNote(currentNote);
        heldNote = -1;
    }
    void fireStep();

    double drive = 0.0;         ///< overdrive, 0..1
    double tracking = 0.0;      ///< filter tracking, 0..1
    double fm = 0.0;            ///< filter FM, 0..1
    double sweepGain = 1.0;     ///< how far accents push the cutoff
    double sub = 0.0;           ///< sub oscillator level
    double oscGain = 1.0;       ///< 0: the TD-3-MO's WAVE OFF
    bool accentAll = false;     ///< the red ACCENT button held
    bool byHand = false;        ///< heldNote came from outside the pattern
    bool rests = false, nextRests = false;   ///< the next step, and the one after it, are outside Tb303::setWindow
    int muffle = 0;             ///< muffler: 0 off, 1, 2
    double subPhase = 0.0;

    /// @brief The accent sweep's time constant (the 303's capacitor), in ms.
    void setSweepTime(double ms)
    {
        if (rc2.getTimeConstant() == ms)
            return;
        rc2.setTimeConstant(ms);
        updateNormalizer2();
    }

    double sample();
    /// @brief A note from outside the pattern: struck or let go.
    void live(int note, bool on)
    {
        if (on) {
            triggerNote(rosic::clip(note, 0, 127), accentAll);
            heldNote = note, byHand = true, noteOffCountDown = INT_MAX;   // no rest of the pattern ends it
        } else if (note == heldNote || note == currentNote) {
            releaseNote(currentNote);
            heldNote = -1, byHand = false;
        }
    }
};

double Modded303::sample()
{
    // the sequencer: a note's end when it falls due, the next step when it does. It runs
    // before the idle check, not after: a voice is idle until a note wakes it, and the notes
    // come from here - checked first, an idle voice never reached its first step and stayed
    // silent for good.
    if (seqRunning) {
        if (heldNote >= 0 && noteOffCountDown != INT_MAX && --noteOffCountDown <= 0) {
            releaseNote(currentNote);
            heldNote = -1;
        }
        countdown -= 1.0;
        if (countdown <= 0.0)
            fireStep();
    }
    if (idle)
        return 0.0;

    const double instFreq = pitchSlewLimiter.getSample(oscFreq);
    oscillator.setFrequency(instFreq * pitchWheelFactor);
    oscillator.calculateIncrement();

    const double mainEnvOut = mainEnv.getSample();
    double tmp1 = n1 * rc1.getSample(mainEnvOut);
    double tmp2 = accentGain > 0.0 ? mainEnvOut : 0.0;
    tmp2 = n2 * rc2.getSample(tmp2);
    tmp1 = envScaler * (tmp1 - envOffset);
    tmp2 = accentGain * tmp2 * sweepGain;   // ACCENT SWEEP
    double instCutoff = cutoff * std::exp2(tmp1 + tmp2);
    if (tracking > 0.0)                     // FILTER TRACKING: around C3
        instCutoff *= std::pow(instFreq / 130.81, tracking);
    filter.setCutoff(instCutoff);

    double ampEnvOut = ampEnv.getSample();
    if (ampEnv.isNoteOn())
        ampEnvOut += 0.45 * mainEnvOut + accentGain * 4.0 * mainEnvOut;
    ampEnvOut = ampDeClicker.getSample(ampEnvOut);

    const double subStep = sub > 0.0 ? 0.5 * instFreq * pitchWheelFactor / (oversampling * sampleRate) : 0.0;
    double tmp = 0.0;
    for (int i = 1; i <= oversampling; i++) {
        double osc = -oscGain * oscillator.getSample() + extGain * extIn;   // FILTER IN: the input beside the oscillator
        if (sub > 0.0) {                    // SUB OSC: a square an octave down
            subPhase += subStep;
            if (subPhase >= 1.0) subPhase -= 1.0;
            osc += sub * (subPhase < 0.5 ? 0.5 : -0.5);
        }
        if (fm > 0.0)                       // FILTER FM: the oscillator sweeps the cutoff
            filter.setCutoff(instCutoff * std::exp2(2.0 * fm * osc));
        tmp = highpass1.getSample(osc);
        tmp = filter.getSample(tmp);
        tmp = antiAliasFilter.getSample(tmp);
    }
    tmp = allpass.getSample(tmp);
    tmp = highpass2.getSample(tmp);
    tmp = notch.getSample(tmp);
    if (drive > 0.0) {                      // OVERDRIVE: into a soft clipper, level kept about the same
        const double g = 1.0 + 24.0 * drive;
        tmp = (1.0 - drive) * tmp + drive * std::tanh(g * tmp) / std::sqrt(g);
    }
    tmp *= ampEnvOut;
    if (muffle > 0) {                       // MUFFLER: the VCA clipping softly
        const double k = muffle == 1 ? 2.0 : 5.0;
        tmp = std::tanh(k * tmp) / k;
    }
    tmp *= ampScaler;
    idle = false;
    return tmp;
}

void Modded303::fireStep()
{
    seqStep = (seqStep + 1) % std::max(1, length);
    const Tb303::Step& st = notes[static_cast<std::size_t>(seqStep)];
    const Tb303::Step& next = notes[static_cast<std::size_t>((seqStep + 1) % std::max(1, length))];
    // SHUFFLE: the even steps longer and the odd ones shorter by the same, so a pair keeps time
    const double len = stepSamples * (seqStep % 2 == 0 ? 1.0 + swing : 1.0 - swing);
    countdown += len;
    const bool follows = next.gate && !nextRests, ties = next.tie && !nextRests;
    const double gateLen = len * 0.5;   // the 303's gate is half a step
    last.steps++;
    last.stepSeconds = len / sampleRate;
    const bool accented = st.accent || accentAll;
    last.accent = accented;
    last.slide = st.slide;
    last.tie = st.tie;
    if (byHand && heldNote >= 0 && (rests || !st.gate || st.tie)) {   // a note from outside goes on through rests
        slideToNextNote = false;
        last.gate = true;
        last.note = heldNote;
        return;
    }
    byHand = false;
    if (st.tie && heldNote >= 0 && !rests) {   // TIE: the note goes on through this step
        last.gate = true;
        last.note = heldNote;
        noteOffCountDown = (ties || (st.slide && follows)) ? INT_MAX : static_cast<int>(gateLen);
        slideToNextNote = st.slide && follows;
        return;
    }
    if (!st.gate || rests) {            // a rest, or held back
        if (heldNote >= 0)
            releaseNote(currentNote);
        heldNote = -1;
        slideToNextNote = false;
        last.gate = false;
        last.note = -1;
        return;
    }
    const int key = rosic::clip(baseNote + st.key + 12 * st.octave + shift, 0, 127);
    if (slideToNextNote && heldNote >= 0)
        slideToNote(key, accented);
    else
        triggerNote(key, accented);
    heldNote = key;
    last.gate = true;
    last.note = key;
    // held on into the next step when it slides there or ties to it, else let go half way
    const bool slides = st.slide && follows;
    slideToNextNote = slides;
    noteOffCountDown = (slides || ties) ? INT_MAX : static_cast<int>(gateLen);
}

namespace {

std::uint32_t pack(const Tb303::Step& s)
{
    return static_cast<std::uint32_t>(std::clamp(s.key, 0, 12)) | (static_cast<std::uint32_t>(s.octave + 1) & 3u) << 4 |
           (s.accent ? 1u << 6 : 0u) | (s.slide ? 1u << 7 : 0u) | (s.gate ? 1u << 8 : 0u) | (s.tie ? 1u << 9 : 0u);
}

Tb303::Step unpack(std::uint32_t w)
{
    Tb303::Step s;
    s.key = static_cast<int>(w & 15u);
    s.octave = static_cast<int>((w >> 4) & 3u) - 1;
    s.accent = (w >> 6) & 1u;
    s.slide = (w >> 7) & 1u;
    s.gate = (w >> 8) & 1u;
    s.tie = (w >> 9) & 1u;
    return s;
}

}  // namespace

float Tb303::toUnits(int param, float t, int m)
{
    if (param == decay && m != pure)   // NORMAL DECAY: the same position over 30 ms .. 3 s
        return 30.0f * std::pow(100.0f, std::clamp(t, 0.0f, 1.0f));
    return toUnits(param, t);
}

bool Tb303::has(int m, int param)
{
    switch (param) {
        case waveform: case tuning: case cutoff: case resonance: case envMod: case decay: case accent: case volume:
        case shuffle: case transpose: case length: case model:
            return true;   // the 303's own, and the sequencer's
        case subOsc: case outLevel: case oscOff:
            return m == moddedOut;
        case decayRange:
            return false;  // the mods' decay range comes with the model now
        default:
            return m != pure;
    }
}

float Tb303::toUnits(int param, float t)
{
    if (param == model) return std::clamp(std::round(t), 0.0f, 2.0f);   // a value, not a position
    t = std::clamp(t, 0.0f, 1.0f);
    switch (param) {
        case waveform: return t;
        case tuning: return 400.0f + 80.0f * t;
        case cutoff: return 314.0f * std::pow(2394.0f / 314.0f, t);   // the 303's pot range
        case resonance: case envMod: case accent: return 100.0f * t;
        case decay: return 200.0f * std::pow(10.0f, t);                // 200 ms .. 2 s
        case volume: return -60.0f + 60.0f * t;
        case slideTime: return 10.0f + 290.0f * t;
        case softAttack: return 0.3f * std::pow(100.0f, t);
        case accentDecay: return 30.0f * std::pow(100.0f, t);
        case sweepSpeed: case accentSweep: case muffler: return std::round(t * 2.0f);
        case hiRes: case subOsc: case decayRange: return std::round(t);
        case outLevel: return std::round(t * 2.0f);
        case shuffle: return 0.33f * t;
        case ampDecay: return 16.0f * std::pow(3000.0f / 16.0f, t);
        case accentHold: case oscOff: return std::round(t);
        case transpose: return std::round(t * 24.0f) - 12.0f;
        case length: return 1.0f + std::round(t * 15.0f);
        default: return t;
    }
}

int Tb303::positions(int param)
{
    switch (param) {
        case sweepSpeed: case accentSweep: case muffler: case outLevel: return 3;
        case hiRes: case subOsc: case decayRange: case accentHold: case oscOff: return 2;
        case model: return 3;
        default: return 0;
    }
}

const char* Tb303::key(int param)
{
    static const char* const keys[paramCount] = {"waveform", "tuning", "cutoff", "reso", "envmod", "decay", "accent",
                                                 "volume", "slide", "softattack", "accdecay", "overdrive", "tracking",
                                                 "filterfm", "sweep", "accsweep", "hires", "muffler", "sub",
                                                 "decrange", "outlevel", "filterin", "shuffle", "transpose", "length",
                                                 "ampdecay", "acchold", "oscoff", "model"};
    return param >= 0 && param < paramCount ? keys[param] : "";
}

float Tb303::defaultPosition(int param)
{
    switch (param) {
        case tuning: return 0.5f;          // A4 = 440 Hz
        case cutoff: return 0.46f;         // about 800 Hz
        case resonance: return 0.6f;
        case envMod: return 0.4f;
        case decay: return 0.30103f;       // 400 ms
        case accent: return 0.5f;
        case volume: return 0.7667f;       // -14 dB: the resonance and accents peak well above it
        case slideTime: return 0.1724f;    // 60 ms, as the 303
        case softAttack: return 0.5f;      // 3 ms, the stock attack
        case accentDecay: return 0.412f;   // 200 ms, the stock accent decay
        case sweepSpeed: return 0.5f;      // normal
        case accentSweep: return 0.5f;     // 1: the stock sweep
        case outLevel: return 0.5f;        // mid
        case transpose: return 0.5f;       // none
        case length: return 1.0f;          // 16 steps
        case ampDecay: return 0.8296f;     // 1230 ms, Open303's (the stock 303's fixed VCA decay)
        case model: return static_cast<float>(pure);
        default: return 0.0f;              // saw; the mods off
    }
}

const char* Tb303::label(int param)
{
    static const char* const names[paramCount] = {"WAVEFORM", "TUNING", "CUTOFF", "RESONANCE", "ENV MOD", "DECAY",
                                                  "ACCENT", "VOLUME", "SLIDE", "SOFT ATK", "ACC DECAY", "OVERDRIVE",
                                                  "TRACKING", "FILTER FM", "SWEEP", "ACC SWEEP", "HI RES", "MUFFLER",
                                                  "SUB OSC", "DEC RANGE", "LEVEL", "FILTER IN", "SHUFFLE",
                                                  "TRANSPOSE", "LENGTH", "DECAY", "ACCENT", "OSC OFF", "MODEL"};
    return param >= 0 && param < paramCount ? names[param] : "";
}

void Tb303::valueText(int param, float t, char* out, std::size_t size, int m)
{
    const float v = toUnits(param, t, m);
    switch (param) {
        case waveform: std::snprintf(out, size, t < 0.02f ? "SAW" : (t > 0.98f ? "SQUARE" : "%.0f%% SQ"), static_cast<double>(t * 100.0f)); return;
        case tuning: std::snprintf(out, size, "%.1f Hz", static_cast<double>(v)); return;
        case cutoff: std::snprintf(out, size, "%.0f Hz", static_cast<double>(v)); return;
        case model: std::snprintf(out, size, "%s", v < 0.5f ? "DEVILFISH" : (v < 1.5f ? "MODDEDOUT" : "PURE")); return;
        case accentHold: case oscOff: std::snprintf(out, size, "%s", v > 0.5f ? "ON" : "OFF"); return;
        case decay: case slideTime: case accentDecay: case ampDecay: std::snprintf(out, size, "%.0f ms", static_cast<double>(v)); return;
        case softAttack: std::snprintf(out, size, "%.1f ms", static_cast<double>(v)); return;
        case sweepSpeed: std::snprintf(out, size, "%s", v < 0.5f ? "FAST" : (v < 1.5f ? "NORM" : "SLOW")); return;
        case accentSweep: case muffler: std::snprintf(out, size, "%.0f", static_cast<double>(v)); return;
        case hiRes: case subOsc: std::snprintf(out, size, "%s", v > 0.5f ? "ON" : "OFF"); return;
        case decayRange: std::snprintf(out, size, "%s", v > 0.5f ? "WIDE" : "STOCK"); return;
        case outLevel: std::snprintf(out, size, "%s", v < 0.5f ? "LOW" : (v < 1.5f ? "MID" : "HIGH")); return;
        case filterIn: case shuffle: std::snprintf(out, size, "%.0f%%", static_cast<double>(t * 100.0f)); return;
        case transpose: std::snprintf(out, size, "%+.0f", static_cast<double>(v)); return;
        case length: std::snprintf(out, size, "%.0f", static_cast<double>(v)); return;
        case overdrive: case filterTracking: case filterFm: std::snprintf(out, size, "%.0f%%", static_cast<double>(t * 100.0f)); return;
        case volume: std::snprintf(out, size, "%.1f dB", static_cast<double>(v)); return;
        default: std::snprintf(out, size, "%.0f%%", static_cast<double>(v)); return;
    }
}

Tb303::Tb303()
    : synth(std::make_unique<Modded303>())
{
    // the 303's own middle settings, so a fresh voice already sounds like one
    for (int p = 0; p < paramCount; ++p) params[static_cast<std::size_t>(p)].store(toUnits(p, defaultPosition(p)));
    for (auto& s : pattern) s.store(pack(Step{}));
    synth->sequencer.setMode(rosic::AcidSequencer::OFF);   // the voice runs its own (see Modded303)
}

Tb303::~Tb303() = default;

void Tb303::setSampleRate(double rate)
{
    synth->setSampleRate(rate);
    appliedGeneration = 0;   // re-apply everything at the new rate
}

void Tb303::setParam(int param, float value)
{
    if (param < 0 || param >= paramCount) return;
    params[static_cast<std::size_t>(param)].store(value, std::memory_order_relaxed);
    generation.fetch_add(1, std::memory_order_release);
}

void Tb303::setStep(int step, const Step& value)
{
    if (step < 0 || step >= steps) return;
    pattern[static_cast<std::size_t>(step)].store(pack(value), std::memory_order_relaxed);
    generation.fetch_add(1, std::memory_order_release);
}

void Tb303::setTransport(bool run, double bpm)
{
    wantRunning.store(run, std::memory_order_relaxed);
    tempo.store(bpm, std::memory_order_relaxed);
}

void Tb303::apply()
{
    const auto p = [this](int which) { return static_cast<double>(params[static_cast<std::size_t>(which)].load(std::memory_order_relaxed)); };
    // PURE plays as Roland made it: every mod at the stock setting, whatever it is set to, so
    // switching back to a modded model brings its settings back. The Devil Fish's decay knobs:
    // DECAY is the VCA's, NORMAL DECAY (the 303's own decay, wider) and ACCENT DECAY the filter's.
    const int m = std::clamp(static_cast<int>(p(model)), 0, 2);
    const bool mods = m != pure;
    const bool mo = m == moddedOut;
    synth->setWaveform(p(waveform));
    synth->oscGain = mo && p(oscOff) > 0.5 ? 0.0 : 1.0;
    synth->setTuning(p(tuning));
    synth->setCutoff(p(cutoff));
    // HI RES lets the resonance past 100%, where Open303's filter oscillates by itself
    synth->setResonance(p(resonance) * (mods && p(hiRes) > 0.5 ? 1.15 : 1.0));
    synth->setEnvMod(p(envMod));
    const double stockDecay = p(decay);   // 200 ms .. 2 s; the mods' NORMAL DECAY the same knob over 30 ms .. 3 s
    synth->setDecay(mods ? 30.0 * std::pow(100.0, std::log10(stockDecay / 200.0)) : stockDecay);
    synth->setAmpDecay(mods ? p(ampDecay) : 1230.0);
    synth->setAccent(p(accent));
    synth->setVolume(p(volume) + (mo ? 6.0 * (p(outLevel) - 1.0) : 0.0));   // LEVEL: -6, 0, +6 dB
    synth->setSlideTime(mods ? p(slideTime) : 60.0);
    synth->setNormalAttack(mods ? p(softAttack) : 3.0);
    synth->setAccentDecay(mods ? p(accentDecay) : 200.0);
    synth->drive = mods ? p(overdrive) : 0.0;
    synth->tracking = mods ? p(filterTracking) : 0.0;
    synth->fm = mods ? p(filterFm) : 0.0;
    static constexpr double sweepTimes[3] = {5.0, 15.0, 50.0};   // fast, normal (Open303's), slow
    synth->setSweepTime(sweepTimes[mods ? std::clamp(static_cast<int>(p(sweepSpeed)), 0, 2) : 1]);
    static constexpr double sweepGains[3] = {0.4, 1.0, 1.7};
    synth->sweepGain = sweepGains[mods ? std::clamp(static_cast<int>(p(accentSweep)), 0, 2) : 1];
    synth->muffle = mods ? std::clamp(static_cast<int>(p(muffler)), 0, 2) : 0;
    synth->sub = mo && p(subOsc) > 0.5 ? 1.0 : 0.0;
    synth->extGain = mods ? 2.0 * p(filterIn) : 0.0;   // the mods' filter input jacks
    synth->accentAll = mods && p(accentHold) > 0.5;
    synth->swing = p(shuffle);
    synth->shift = static_cast<int>(p(transpose));
    synth->length = std::clamp(static_cast<int>(p(length)), 1, steps);
    for (int s = 0; s < steps; ++s)
        synth->notes[static_cast<std::size_t>(s)] = unpack(pattern[static_cast<std::size_t>(s)].load(std::memory_order_relaxed));
}

Tb303::Status Tb303::status() const
{
    Status st;
    st.steps = playedSteps.load(std::memory_order_acquire);
    const std::uint32_t w = playedNote.load(std::memory_order_relaxed);
    st.note = static_cast<int>(w & 0xFFu) - 1;
    st.gate = (w >> 8) & 1u;
    st.accent = (w >> 9) & 1u;
    st.slide = (w >> 10) & 1u;
    st.tie = (w >> 11) & 1u;
    st.stepSeconds = static_cast<double>((w >> 12) & 0xFFFFFu) / 100000.0;
    return st;
}

void Tb303::liveNote(int note, bool on, std::uint64_t frame)
{
    const std::uint32_t head = liveHead.load(std::memory_order_relaxed);
    if (head - liveTail.load(std::memory_order_acquire) >= liveQueue.size())
        return;   // full: a burst the voice has not caught up with
    liveQueue[head % liveQueue.size()].store(static_cast<std::uint32_t>(note & 0x7F) | (on ? 1u << 8 : 0u), std::memory_order_relaxed);
    liveFrame[head % liveFrame.size()].store(frame, std::memory_order_relaxed);
    liveHead.store(head + 1, std::memory_order_release);
}

void Tb303::render(float* out, unsigned int frames, const float* input, std::uint64_t blockStart)
{
    // switched off: its notes dropped, its note let go and its sequencer stopped, so it comes
    // back clean; on again, the transport starts its sequencer as it does after a STOP
    if (!enabled.load(std::memory_order_relaxed)) {
        liveTail.store(liveHead.load(std::memory_order_acquire), std::memory_order_release);
        if (wasEnabled) {
            synth->stopSequencer();
            synth->allNotesOff();
            running = false;
            wasEnabled = false;
        }
        std::fill(out, out + frames, 0.0f);
        return;
    }
    if (!wasEnabled)
        wasEnabled = true, quietFrames = 0;
    // the notes from outside first, so a voice asleep since the transport stopped wakes for them;
    // one with a frame in this block plays on its sample (below), a later one waits its block
    struct Due { unsigned int at; std::uint32_t e; };
    std::array<Due, 32> due{};
    int dueCount = 0;
    for (std::uint32_t tail = liveTail.load(std::memory_order_relaxed); tail != liveHead.load(std::memory_order_acquire); ++tail) {
        const std::uint32_t e = liveQueue[tail % liveQueue.size()].load(std::memory_order_relaxed);
        const std::uint64_t at = liveFrame[tail % liveFrame.size()].load(std::memory_order_relaxed);
        if (at >= blockStart + frames && at != 0)
            break;   // not this block's: it and those behind it wait
        if (at <= blockStart)
            synth->live(static_cast<int>(e & 0x7F), (e >> 8) & 1u);
        else
            due[static_cast<std::size_t>(dueCount++)] = {static_cast<unsigned int>(at - blockStart), e};
        quietFrames = 0;
        liveTail.store(tail + 1, std::memory_order_release);
    }
    const std::uint32_t gen = generation.load(std::memory_order_acquire);
    if (gen != appliedGeneration) {
        apply();
        appliedGeneration = gen;
    }
    const TransportLine::Snapshot ln = line ? line->read() : TransportLine::Snapshot{};
    const double bpm = line ? ln.bpm : tempo.load(std::memory_order_relaxed);
    if (bpm != appliedTempo || synth->stepSamples <= 0.0) {
        synth->stepSamples = synth->rate() * 60.0 / std::max(20.0, bpm) / 4.0;   // a 16th
        appliedTempo = bpm;
    }
    const bool run = line ? ln.running : wantRunning.load(std::memory_order_relaxed);
    if (run != running) {
        if (run) {
            synth->startSequencer();    // from step 1, with the transport
        } else {
            synth->stopSequencer();
            synth->allNotesOff();       // a held or sliding note must not ring on after STOP
        }
        running = run;
    }
    // Open303's own idle check is commented out in its source, so a stopped voice would go
    // on running its oscillator and filter - about 15% of a Pi 3 core each. Once it is
    // stopped and has rung out, it is skipped until the transport starts it again.
    if (!running && quietFrames > 48000u && synth->extGain <= 0.0) {
        std::fill(out, out + frames, 0.0f);
        return;
    }
    // With the transport's line, the next step is due where the line puts it: step n of the
    // pattern on tick 6n (a 16th), the odd ones SHUFFLE later. Set the countdown to its frame
    // every block, so the steps never drift from the drums however long it runs.
    if (line && running && synth->stepSamples > 0.0) {
        const double swing = synth->swing;
        const auto boundary = [&](std::int64_t n) {   // the frame step n starts on
            const double tick = 6.0 * (static_cast<double>(n) + (n % 2 != 0 ? swing : 0.0));
            return ln.frameAt(tick);
        };
        const double s0 = ln.tickAt(static_cast<std::int64_t>(blockStart)) / 6.0;
        std::int64_t n = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(s0)) - 1);
        while (std::ceil(boundary(n)) < static_cast<double>(blockStart)) ++n;
        const double ahead = std::ceil(boundary(n)) - static_cast<double>(blockStart);
        synth->countdown = ahead + 1.0;   // fires on the sample where it reaches 0: sample `ahead`
        const int length = std::max(1, synth->length);
        synth->seqStep = static_cast<int>(((n - 1) % length + length) % length);   // the step before it
        const double opens = heardFrom.load(std::memory_order_relaxed) - 0.01, shuts = heardTo.load(std::memory_order_relaxed) - 0.01;
        const auto outside = [&](std::int64_t k) { const double tick = 6.0 * static_cast<double>(k); return tick < opens || tick >= shuts; };
        synth->rests = outside(n), synth->nextRests = outside(n + 1);
    }
    float loudest = 0.0f;
    int nextDue = 0;
    for (unsigned int i = 0; i < frames; ++i) {
        while (nextDue < dueCount && due[static_cast<std::size_t>(nextDue)].at <= i) {   // a live note on this sample
            const std::uint32_t e = due[static_cast<std::size_t>(nextDue++)].e;
            synth->live(static_cast<int>(e & 0x7F), (e >> 8) & 1u);
        }
        synth->extIn = input ? static_cast<double>(input[i]) : 0.0;
        out[i] = static_cast<float>(synth->sample());
        loudest = std::max(loudest, std::fabs(out[i]));
    }
    quietFrames = running || loudest > 1e-5f ? 0u : quietFrames + frames;
    // what it played, for the screens, the MOD sources and the MIDI out
    const Status& last = synth->last;
    const std::uint32_t seconds = static_cast<std::uint32_t>(std::clamp(last.stepSeconds, 0.0, 10.0) * 100000.0) & 0xFFFFFu;
    playedNote.store((static_cast<std::uint32_t>(last.note + 1) & 0xFFu) | (last.gate ? 1u << 8 : 0u) | (last.accent ? 1u << 9 : 0u) |
                         (last.slide ? 1u << 10 : 0u) | (last.tie ? 1u << 11 : 0u) | seconds << 12,
                     std::memory_order_relaxed);
    playedSteps.store(last.steps, std::memory_order_release);
}
