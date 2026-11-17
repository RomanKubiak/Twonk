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

namespace {

std::uint32_t pack(const Tb303::Step& s)
{
    return static_cast<std::uint32_t>(std::clamp(s.key, 0, 12)) | (static_cast<std::uint32_t>(s.octave + 1) & 3u) << 4 |
           (s.accent ? 1u << 6 : 0u) | (s.slide ? 1u << 7 : 0u) | (s.gate ? 1u << 8 : 0u);
}

Tb303::Step unpack(std::uint32_t w)
{
    Tb303::Step s;
    s.key = static_cast<int>(w & 15u);
    s.octave = static_cast<int>((w >> 4) & 3u) - 1;
    s.accent = (w >> 6) & 1u;
    s.slide = (w >> 7) & 1u;
    s.gate = (w >> 8) & 1u;
    return s;
}

}  // namespace

float Tb303::toUnits(int param, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    switch (param) {
        case waveform: return t;
        case tuning: return 400.0f + 80.0f * t;
        case cutoff: return 314.0f * std::pow(2394.0f / 314.0f, t);   // the 303's pot range
        case resonance: case envMod: case accent: return 100.0f * t;
        case decay: return 200.0f * std::pow(10.0f, t);                // 200 ms .. 2 s
        case volume: return -60.0f + 60.0f * t;
        case slideTime: return 10.0f + 290.0f * t;
        default: return t;
    }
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
        default: return 0.0f;              // saw
    }
}

const char* Tb303::label(int param)
{
    static const char* const names[paramCount] = {"WAVEFORM", "TUNING", "CUT OFF FREQ", "RESONANCE",
                                                  "ENV MOD", "DECAY", "ACCENT", "VOLUME", "SLIDE"};
    return param >= 0 && param < paramCount ? names[param] : "";
}

void Tb303::valueText(int param, float t, char* out, std::size_t size)
{
    const float v = toUnits(param, t);
    switch (param) {
        case waveform: std::snprintf(out, size, t < 0.02f ? "SAW" : (t > 0.98f ? "SQUARE" : "%.0f%% SQ"), static_cast<double>(t * 100.0f)); return;
        case tuning: std::snprintf(out, size, "%.1f Hz", static_cast<double>(v)); return;
        case cutoff: std::snprintf(out, size, "%.0f Hz", static_cast<double>(v)); return;
        case decay: case slideTime: std::snprintf(out, size, "%.0f ms", static_cast<double>(v)); return;
        case volume: std::snprintf(out, size, "%.1f dB", static_cast<double>(v)); return;
        default: std::snprintf(out, size, "%.0f%%", static_cast<double>(v)); return;
    }
}

Tb303::Tb303()
    : synth(std::make_unique<rosic::Open303>())
{
    // the 303's own middle settings, so a fresh voice already sounds like one
    for (int p = 0; p < paramCount; ++p) params[static_cast<std::size_t>(p)].store(toUnits(p, defaultPosition(p)));
    for (auto& s : pattern) s.store(pack(Step{}));
    synth->sequencer.setMode(rosic::AcidSequencer::HOST_SYNC);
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
    synth->setWaveform(p(waveform));
    synth->setTuning(p(tuning));
    synth->setCutoff(p(cutoff));
    synth->setResonance(p(resonance));
    synth->setEnvMod(p(envMod));
    synth->setDecay(p(decay));
    synth->setAccent(p(accent));
    synth->setVolume(p(volume));
    synth->setSlideTime(p(slideTime));
    // Through the pattern itself: the sequencer declares per-step setters of its own but
    // Open303 never defines them.
    rosic::AcidPattern* notes = synth->sequencer.getPattern(0);
    if (!notes) return;
    for (int s = 0; s < steps; ++s) {
        const Step step = unpack(pattern[static_cast<std::size_t>(s)].load(std::memory_order_relaxed));
        notes->setKey(s, step.key);
        notes->setOctave(s, step.octave);
        notes->setAccent(s, step.accent);
        notes->setSlide(s, step.slide);
        notes->setGate(s, step.gate);
    }
}

void Tb303::render(float* out, unsigned int frames)
{
    const std::uint32_t gen = generation.load(std::memory_order_acquire);
    if (gen != appliedGeneration) {
        apply();
        appliedGeneration = gen;
    }
    const double bpm = tempo.load(std::memory_order_relaxed);
    if (bpm != appliedTempo) {
        synth->sequencer.setTempo(bpm);
        appliedTempo = bpm;
    }
    const bool run = wantRunning.load(std::memory_order_relaxed);
    if (run != running) {
        if (run) {
            synth->sequencer.start();   // from step 1, with the transport
        } else {
            synth->sequencer.stop();
            synth->allNotesOff();       // a held or sliding note must not ring on after STOP
        }
        running = run;
    }
    // Open303's own idle check is commented out in its source, so a stopped voice would go
    // on running its oscillator and filter - about 15% of a Pi 3 core each. Once it is
    // stopped and has rung out, it is skipped until the transport starts it again.
    if (!running && quietFrames > 48000u) {
        std::fill(out, out + frames, 0.0f);
        return;
    }
    float loudest = 0.0f;
    for (unsigned int i = 0; i < frames; ++i) {
        out[i] = static_cast<float>(synth->getSample());
        loudest = std::max(loudest, std::fabs(out[i]));
    }
    quietFrames = running || loudest > 1e-5f ? 0u : quietFrames + frames;
}
