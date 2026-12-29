#include "ModEngine.hpp"

#include <algorithm>
#include <cmath>

/// @file ModEngine.cpp
/// @brief The LFOs and envelopes, sample by sample.

namespace {
constexpr double twoPi = 6.283185307179586;
// slowest first: 8/1 and 4/1 are bars of 4/4 times eight and four
constexpr const char* divisionNames[ModEngine::divisionCount] = {"8/1",  "4/1",  "2/1", "1/1",  "3/4", "2/3",  "1/2",  "3/8",  "1/3",
                                                                 "1/4",  "3/16", "1/6", "1/8",  "3/32", "1/12", "1/16", "1/24", "1/32"};
constexpr double divisionBeatTable[ModEngine::divisionCount] = {32.0, 16.0, 8.0,  4.0,  3.0,         8.0 / 3.0,   2.0,  1.5,   4.0 / 3.0,
                                                                1.0,  0.75, 2.0 / 3.0, 0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
/// @brief The beats between an envelope's starts, for each trigger (0: not on the transport's grid).
constexpr double triggerBeats[ModEngine::triggerCount] = {0.0, 0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0};

float random(std::uint32_t& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<std::int32_t>(seed)) / 2147483648.0f;   // -1..1
}
}  // namespace

const char* ModEngine::shapeName(int shape)
{
    static constexpr const char* names[shapeCount] = {"SINE", "TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE", "PULSE", "S&H", "SMOOTH RND"};
    return names[std::clamp(shape, 0, shapeCount - 1)];
}

const char* ModEngine::curveName(int curve)
{
    static constexpr const char* names[curveCount] = {"BEND", "S-CURVE", "STEP", "HOLD"};
    return names[std::clamp(curve, 0, curveCount - 1)];
}

const char* ModEngine::triggerName(int trigger)
{
    static constexpr const char* names[triggerCount] = {"MANUAL", "PLAY", "EVERY 1/16", "EVERY 1/8", "EVERY BEAT",
                                                        "EVERY 2 BEATS", "EVERY BAR", "EVERY 2 BARS", "EVERY 4 BARS"};
    return names[std::clamp(trigger, 0, triggerCount - 1)];
}

const char* ModEngine::divisionName(int division) { return divisionNames[std::clamp(division, 0, divisionCount - 1)]; }
double ModEngine::divisionBeats(int division) { return divisionBeatTable[std::clamp(division, 0, divisionCount - 1)]; }

float ModEngine::travel(int curve, float amount, float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    switch (curve) {
    case sCurve: {   // eased both ways; BEND sharpens it
        const float k = 2.0f + 4.0f * std::max(0.0f, amount);
        const float a = std::pow(x, k), b = std::pow(1.0f - x, k);
        return a / std::max(1e-6f, a + b);
    }
    case step: return 1.0f;                     // there at once
    case hold: return x >= 1.0f ? 1.0f : 0.0f;  // where it was, until the end
    default: break;
    }
    // BEND: straight at 0; towards 1 it starts slow and ends fast, towards -1 the other way
    if (std::fabs(amount) < 1e-3f) return x;
    const float k = 1.0f + 6.0f * std::fabs(amount);
    return amount > 0.0f ? std::pow(x, k) : 1.0f - std::pow(1.0f - x, k);
}

ModEngine::ModEngine()
{
    for (auto& b : buffers) b.assign(maxFrames, 0.0f);
    for (int i = 0; i < lfoCount; ++i) lfoState[static_cast<std::size_t>(i)].seed = 0x51ED27u + static_cast<std::uint32_t>(i) * 977u;
    for (auto& s : stageShown) s.store(-1);
    // the envelopes start as ADSRs with a release: up, down to 60 %, held, gone
    for (Env& e : env) {
        const float levels[maxStages] = {1.0f, 0.6f, 0.6f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        const float times[maxStages] = {0.01f, 0.2f, 0.3f, 0.5f, 0.2f, 0.2f, 0.2f, 0.2f};
        for (int k = 0; k < maxStages; ++k) {
            e.stage[static_cast<std::size_t>(k)].level.store(levels[k]);
            e.stage[static_cast<std::size_t>(k)].seconds.store(times[k]);
        }
    }
}

void ModEngine::prepare(unsigned int sampleRate)
{
    if (sampleRate > 0) rate = static_cast<float>(sampleRate);
}

float ModEngine::lfoValue(int index, LfoState& s, double phase, bool wrapped) const
{
    const Lfo& l = lfo[static_cast<std::size_t>(index)];
    const float p = static_cast<float>(phase);
    float v = 0.0f;
    switch (l.shape.load(std::memory_order_relaxed)) {
    case sine: v = static_cast<float>(std::sin(twoPi * phase)); break;
    case triangle: v = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; break;
    case sawUp: v = 2.0f * p - 1.0f; break;
    case sawDown: v = 1.0f - 2.0f * p; break;
    case square: v = p < 0.5f ? 1.0f : -1.0f; break;
    case pulse: v = p < std::clamp(l.width.load(std::memory_order_relaxed), 0.01f, 0.99f) ? 1.0f : -1.0f; break;
    case sampleHold:
        if (wrapped) s.held = random(s.seed);
        v = s.held;
        break;
    case smoothRandom:   // from one random value to the next over a cycle, eased
        if (wrapped) s.from = s.to, s.to = random(s.seed);
        v = s.from + (s.to - s.from) * (0.5f - 0.5f * static_cast<float>(std::cos(3.14159265 * phase)));
        break;
    default: break;
    }
    return l.unipolar.load(std::memory_order_relaxed) ? 0.5f + 0.5f * v : v;
}

void ModEngine::process(unsigned int frames, double beat, double beatsPerFrame, bool running)
{
    frames = std::min<unsigned int>(frames, maxFrames);
    const bool started = running && !wasRunning;
    wasRunning = running;
    if (running) ownBeat = beat;   // with the transport; stopped, the beat goes on at the tempo
    const double secondsPerBeat = beatsPerFrame > 0.0 ? 1.0 / (beatsPerFrame * rate) : 0.5;

    // --- the LFOs
    for (int i = 0; i < lfoCount; ++i) {
        const Lfo& l = lfo[static_cast<std::size_t>(i)];
        LfoState& s = lfoState[static_cast<std::size_t>(i)];
        float* out = buffers[static_cast<std::size_t>(i)].data();
        const bool sync = l.sync.load(std::memory_order_relaxed);
        const double offset = l.phase.load(std::memory_order_relaxed);
        if (sync) {   // locked to the beat: its phase is the beat over its note value
            const double cycle = divisionBeats(l.division.load(std::memory_order_relaxed));
            for (unsigned int f = 0; f < frames; ++f) {
                double ph = (ownBeat + beatsPerFrame * f) / cycle + offset;
                ph -= std::floor(ph);
                const bool wrapped = ph < s.phase;
                s.phase = ph;
                out[f] = lfoValue(i, s, ph, wrapped);
            }
        } else {
            if (started && l.retrigger.load(std::memory_order_relaxed)) s.phase = offset - std::floor(offset);
            const double step = std::clamp(static_cast<double>(l.hz.load(std::memory_order_relaxed)), 0.0, 0.45 * rate) / rate;
            for (unsigned int f = 0; f < frames; ++f) {
                s.phase += step;
                const bool wrapped = s.phase >= 1.0;
                if (wrapped) s.phase -= std::floor(s.phase);
                out[f] = lfoValue(i, s, s.phase, wrapped);
            }
        }
        shown[static_cast<std::size_t>(i)].store(frames ? out[frames - 1] : 0.0f, std::memory_order_relaxed);
        phaseShown[static_cast<std::size_t>(i)].store(static_cast<float>(s.phase), std::memory_order_relaxed);
    }

    // --- the envelopes
    for (int i = 0; i < envCount; ++i) {
        Env& e = env[static_cast<std::size_t>(i)];
        EnvState& s = envState[static_cast<std::size_t>(i)];
        float* out = buffers[static_cast<std::size_t>(lfoCount + i)].data();
        const int stages = std::clamp(e.stages.load(std::memory_order_relaxed), 1, maxStages);
        const int trig = std::clamp(e.trigger.load(std::memory_order_relaxed), 0, triggerCount - 1);
        const bool sync = e.sync.load(std::memory_order_relaxed);
        const bool loop = e.loop.load(std::memory_order_relaxed);
        const int loopFrom = std::clamp(e.loopFrom.load(std::memory_order_relaxed), 0, stages - 1);
        const auto begin = [&] { s.stage = 0, s.elapsed = 0.0, s.start = s.value; };
        const unsigned pressed = e.pressed.load(std::memory_order_relaxed);
        if (pressed != s.seenPressed) s.seenPressed = pressed, begin();
        if (started && trig == transportStart) begin();
        const double every = triggerBeats[trig];
        for (unsigned int f = 0; f < frames; ++f) {
            // on the transport's grid: a start each time the beat passes a multiple of it
            if (running && every > 0.0) {
                const double b0 = beat + beatsPerFrame * f, b1 = b0 + beatsPerFrame;
                if (std::floor(b1 / every) != std::floor(b0 / every) || (started && f == 0 && std::fmod(b0, every) < beatsPerFrame)) begin();
            }
            if (s.stage >= 0) {
                const Stage& st = e.stage[static_cast<std::size_t>(s.stage)];
                const double length = sync ? divisionBeats(st.division.load(std::memory_order_relaxed)) * secondsPerBeat
                                           : std::max(0.0005, static_cast<double>(st.seconds.load(std::memory_order_relaxed)));
                const float target = st.level.load(std::memory_order_relaxed);
                const float x = static_cast<float>(s.elapsed / length);
                s.value = s.start + (target - s.start) *
                                        travel(st.curve.load(std::memory_order_relaxed), st.bendAmount.load(std::memory_order_relaxed), x);
                s.elapsed += 1.0 / rate;
                if (s.elapsed >= length) {   // on to the next stage, or round again, or done
                    s.value = target;
                    s.elapsed = 0.0;
                    s.start = target;
                    if (s.stage + 1 < stages) ++s.stage;
                    else s.stage = loop ? loopFrom : -1;
                }
            }
            out[f] = s.value;
        }
        shown[static_cast<std::size_t>(lfoCount + i)].store(s.value, std::memory_order_relaxed);
        stageShown[static_cast<std::size_t>(i)].store(s.stage, std::memory_order_relaxed);
        if (s.stage >= 0) {
            const Stage& st = e.stage[static_cast<std::size_t>(s.stage)];
            const double length = sync ? divisionBeats(st.division.load()) * secondsPerBeat : std::max(0.0005, static_cast<double>(st.seconds.load()));
            progressShown[static_cast<std::size_t>(i)].store(static_cast<float>(s.elapsed / length), std::memory_order_relaxed);
        }
    }
    if (!running) ownBeat += beatsPerFrame * frames;
}
