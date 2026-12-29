#include "StepSeq.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file StepSeq.cpp
/// @brief The step sequencer inside a synth: its controls, its clock, its steps.

namespace {
inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

/// The CLOCK's note values in TEMPO, slowest first, and their beats.
constexpr const char* divisionNames[8] = {"1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
constexpr double divisionBeats[8] = {4.0, 2.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
int divisionOf(float k) { return std::clamp(static_cast<int>(std::lround(clamp01(k) * 7.0f)), 0, 7); }
}  // namespace

float StepSeq::hz(float k) { return 0.25f * std::pow(160.0f, clamp01(k)); }
double StepSeq::beats(float k) { return divisionBeats[divisionOf(k)]; }
const char* StepSeq::divisionName(float k) { return divisionNames[divisionOf(k)]; }

void StepSeq::describe(int o, std::string& key, std::string& name, int& positions, float& def, int destCount,
                       const float (&destDef)[pages], const float (&amountDef)[pages])
{
    static constexpr const char* letters = "abc";
    positions = 0;
    def = 0.0f;
    if (o >= knobs && o < gates) {
        const int pg = (o - knobs) / steps, st = (o - knobs) % steps;
        key = std::string("sq") + letters[pg] + std::to_string(st + 1);
        name = std::string("STEP ") + static_cast<char>('A' + pg) + std::to_string(st + 1);
        def = 0.5f;
    } else if (o >= gates && o < flows) {
        key = "sqg" + std::to_string(o - gates + 1);
        name = "STEP " + std::to_string(o - gates + 1) + " GATE";
        positions = 3;
        def = 2.0f;   // ON
    } else if (o >= flows && o < run) {
        key = "sqf" + std::to_string(o - flows + 1);
        name = "STEP " + std::to_string(o - flows + 1) + " FLOW";
        positions = 3;
        def = 1.0f;   // CONT
    } else if (o >= dest && o < amount) {
        key = std::string("sqdest") + letters[o - dest];
        name = std::string("SEQ PAGE ") + static_cast<char>('A' + o - dest) + " TO";
        positions = destCount;
        def = destDef[o - dest];
    } else if (o >= amount && o < page) {
        key = std::string("sqamt") + letters[o - amount];
        name = std::string("SEQ PAGE ") + static_cast<char>('A' + o - amount) + " AMOUNT";
        def = amountDef[o - amount];
    } else {
        struct Fixed { int o; const char* key; const char* name; int positions; float def; };
        static constexpr Fixed fixed[] = {
            {run, "sqrun", "SEQ RUN", 2, 0.0f},
            {sync, "sqsync", "SEQ SYNC", 2, 1.0f},
            {clock, "sqclock", "SEQ CLOCK", 0, 5.0f / 7.0f},   // 1/16 in TEMPO
            {width, "sqpw", "SEQ PULSE WIDTH", 0, 0.5f},
            {dir, "sqdir", "SEQ DIRECTION", 4, 0.0f},
            {length, "sqlen", "SEQ LENGTH", steps, static_cast<float>(steps - 1)},
            {transpose, "sqtrn", "SEQ TRANSPOSE", 3, 1.0f},
            {range, "sqrange", "SEQ RANGE", 3, 1.0f},
            {quant, "sqquant", "SEQ QUANTIZE", 3, 1.0f},
            {page, "sqpage", "SEQ PAGE", pages, 0.0f},
        };
        for (const Fixed& f : fixed)
            if (f.o == o) { key = f.key; name = f.name; positions = f.positions; def = f.def; }
    }
}

const char* StepSeq::positionName(int o, int position)
{
    switch (o) {
    case run: return position ? "RUN" : "STOP";
    case sync: return position ? "TEMPO" : "FREE";
    case dir: { static const char* n[4] = {"UP", "DOWN", "PENDULUM", "RANDOM"}; return n[std::clamp(position, 0, 3)]; }
    case transpose: { static const char* n[3] = {"+1 OCT", "0", "-1 OCT"}; return n[std::clamp(position, 0, 2)]; }
    case range: { static const char* n[3] = {"1 OCT", "2 OCT", "5 OCT"}; return n[std::clamp(position, 0, 2)]; }
    case quant: { static const char* n[3] = {"OFF", "SEMI", "SCALE"}; return n[std::clamp(position, 0, 2)]; }
    case page: { static const char* n[3] = {"A", "B", "C"}; return n[std::clamp(position, 0, 2)]; }
    case length: {
        static const char* n[steps] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"};
        return n[std::clamp(position, 0, steps - 1)];
    }
    default:
        if (o >= gates && o < flows) { static const char* n[3] = {"SKIP", "OFF", "ON"}; return n[std::clamp(position, 0, 2)]; }
        if (o >= flows && o < run) { static const char* n[3] = {"STOP", "CONT", "JUMP"}; return n[std::clamp(position, 0, 2)]; }
        if (o >= dest && o < amount) return nullptr;
        return position ? "ON" : "OFF";
    }
}

float StepSeq::random()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed >> 8) / 16777216.0f;
}

int StepSeq::next(int n)
{
    const auto playable = [&](int st) { return sw(gates + st) != 0; };   // not SKIP
    bool any = false;
    for (int st = 0; st < n; ++st) any = any || playable(st);
    if (!any) return -1;
    const int mode = sw(dir);
    if (mode == 3) {   // RANDOM: any playable step but, where there is another, the one it is on
        for (int tries = 0; tries < 64; ++tries) {
            const int st = std::clamp(static_cast<int>(random() * static_cast<float>(n)), 0, n - 1);
            if (playable(st) && (st != pos || tries > 32)) return st;
        }
    }
    int p = std::min(pos, n);
    for (int k = 0; k < 2 * n + 2; ++k) {
        if (mode == 1) p = p <= 0 ? n - 1 : p - 1;
        else if (mode == 2 && n > 1) {   // PENDULUM: the ends once each
            if (p < 0) { p = 0; dirNow = 1; }
            else {
                p += dirNow;
                if (p >= n) { p = n - 2; dirNow = -1; }
                else if (p < 0) { p = 1; dirNow = 1; }
            }
        } else p = p + 1 >= n ? 0 : p + 1;
        if (playable(p)) return p;
    }
    return -1;
}

void StepSeq::land(int st)
{
    pos = st;
    landed = true;
    if (st < 0) { stepGate = false; return; }
    stepGate = sw(gates + st) == 2;           // ON
    if (sw(flows + st) == 0) halted = true;   // STOP: it plays this one, then waits
    updatePitch();
}

void StepSeq::updatePitch()
{
    // the pages on a pitch: semitones, quantized, TRANSPOSE and the keys added
    if (monitored) shift = 0;   // recorded: at the pitch it is written
    const auto of = [this](int destination) {
        float semisNow = 0.0f;
        if (runOn && pos >= 0) {
            static constexpr float octaves[3] = {1.0f, 2.0f, 5.0f};
            for (int pg = 0; pg < pages; ++pg)
                if (sw(dest + pg) == destination)
                    semisNow += (get(amount + pg) * 2.0f - 1.0f) * get(knob(pg, pos)) * octaves[std::clamp(sw(range), 0, 2)] * 12.0f;
            const int q = sw(quant);
            if (q == 1) semisNow = std::round(semisNow);
            else if (q == 2) {   // SCALE: the nearest note of the major scale
                static constexpr float scale[8] = {0, 2, 4, 5, 7, 9, 11, 12};
                const float oct = std::floor(semisNow / 12.0f), in = semisNow - oct * 12.0f;
                float best = 0.0f;
                for (float n : scale) if (std::fabs(n - in) < std::fabs(best - in)) best = n;
                semisNow = oct * 12.0f + best;
            }
        }
        static constexpr float shiftOct[3] = {12.0f, 0.0f, -12.0f};
        return static_cast<float>(shift) + shiftOct[std::clamp(sw(transpose), 0, 2)] + semisNow;
    };
    pitch = of(1);
    if (secondDest > 0) pitch2 = of(secondDest);
}

void StepSeq::begin(const std::atomic<float>* controls, float sampleRate)
{
    c = controls;
    rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
    runOn = sw(run) == 1;
    tempo = sw(sync) == 1;
    len = std::clamp(sw(length) + 1, 1, steps);
    first = second = false;
    for (int pg = 0; pg < pages; ++pg) {
        first = first || sw(dest + pg) == 1;
        second = second || (secondDest > 0 && sw(dest + pg) == secondDest);
    }
    clockOn = runOn && (!tempo || tRunning);   // TEMPO: only while the transport plays
    if (runOn && !wasRun) { pos = -1; halted = false; phase = 1.0; divKnown = false; dirNow = 1; }   // from the first step
    if (tempo && tRunning && !wasTransport) { pos = -1; halted = false; divKnown = false; dirNow = 1; }
    wasRun = runOn;
    wasTransport = tRunning;
    if (const unsigned r = resetReq.load(std::memory_order_relaxed); r != resetSeen) {
        resetSeen = r;
        pos = -1;
        halted = false;
        dirNow = 1;
        phase = 1.0;        // FREE: the first step at once
        divKnown = false;   // TEMPO: at the next frame
        if (!clockOn) land(-1);
    }
    if (const unsigned j = jumpReq.load(std::memory_order_acquire); j != jumpSeen) {
        jumpSeen = j;
        halted = false;
        land(std::clamp(jumpTo.load(std::memory_order_relaxed), 0, steps - 1));
        phase = 0.0;
        trig = true;
    }
    for (int st = 0; st < steps; ++st) {   // a JUMP switch thrown (MIDI, a route): the same
        const int f = sw(flows + st);
        if (f == 2 && flowWas[static_cast<std::size_t>(st)] != 2) { halted = false; land(st); phase = 0.0; trig = true; }
        flowWas[static_cast<std::size_t>(st)] = f;
    }
    if (const unsigned n = stepReq.load(std::memory_order_relaxed); n != stepSeen) {
        stepSeen = n;
        halted = false;
        land(next(len));
        phase = 0.0;
        trig = true;
    }
    drive = (first || second) && clockOn;
    updatePitch();
    hzNow = hz(get(clock));
    divBeats = beats(get(clock));
    pw = std::clamp(get(width), 0.02f, 1.0f);
    tie = pw >= 0.98f;   // full width: one step's gate runs into the next
}

void StepSeq::addTo(float* mod, const std::vector<int>& destKnobs) const
{
    if (!runOn || pos < 0) return;
    for (int pg = 0; pg < pages; ++pg) {
        const std::size_t d = static_cast<std::size_t>(sw(dest + pg));
        if (d < 2 || d - 2 >= destKnobs.size()) continue;
        if (destKnobs[d - 2] < 0) continue;   // the second voice's pitch
        mod[destKnobs[d - 2]] += (get(amount + pg) * 2.0f - 1.0f) * get(knob(pg, pos));
    }
}

bool StepSeq::sample(unsigned i)
{
    if (clockOn) {
        bool step = false;
        if (tempo) {
            const double b = (tBeat + static_cast<double>(i) * tPerFrame) / divBeats;
            const double whole = std::floor(b);
            const long long div = static_cast<long long>(whole);
            if (!divKnown || div != lastDiv) { step = true; lastDiv = div; divKnown = true; }
            through = b - whole;
        } else {
            phase += static_cast<double>(hzNow / rate);
            if (phase >= 1.0) { phase -= std::floor(phase); step = true; }
            through = phase;
        }
        if (step && !halted) {
            const bool was = stepGate;
            land(next(len));
            if (stepGate && (!tie || !was)) trig = true;
        } else if (step && halted) {
            stepGate = false;   // halted by a STOP: its step played, now quiet
        }
    } else {
        through = phase;
    }
    const bool t = trig;
    trig = false;
    return t && stepGate;
}

void StepSeq::end()
{
    led.store(runOn || landed ? pos : -1, std::memory_order_relaxed);
    haltLed.store(halted, std::memory_order_relaxed);
}
