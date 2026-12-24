#include "ProOneBoard.hpp"

#include <algorithm>
#include <cmath>

/// @file ProOneBoard.cpp
/// @brief The Pro-One's board, circuit by circuit. Part numbers are the schematics' (SD112,
///        SD121); paragraph numbers are the Technical Manual's (TM100A).

namespace p1 {

namespace {

constexpr float pi = 3.14159265358979f;
constexpr float vt = 0.02585f;             ///< kT/q at 300 K.
constexpr float rail = 13.5f;              ///< Where an op amp on +/-15 V stops.

// --- the oscillators (CEM 3340, para. 2-2) ---
constexpr float sawVolts = 10.0f;          ///< Pin 8: 0 .. 2/3 of the supply.
constexpr float triVolts = 5.0f;           ///< Pin 10: 0 .. 1/3 of the supply.
constexpr float pulseVolts = 13.0f;        ///< Pin 4 into its pull-down (OSC B and the LFO: R199, R1103 to ground).
constexpr float aPulseHigh = 4.0f, aPulseLow = -8.0f;   ///< OSC A's, pulled to -15 V through R177: as SD112 marks it.
constexpr float tuneVolts = 3.0f + 10.0f / 12.0f;       ///< The summing node at A-440: key A2 (2.833 V) with OCTAVE 1 (para. 5-2, step 32).
constexpr float lfoTop = 30.0f;            ///< The LFO at 10, Hz.
constexpr float lfoSquare = 0.486f;        ///< R1108/R1107 at the LFO's PW pin: 2.43 V of 5.

// --- the filter (CEM 3320, para. 2-5 and its data sheet) ---
constexpr float poleHz = 10490.0f;         ///< AIO / (2 pi REQ Cp): 0.9, 100K with the cell's 1M across it, 150 pF; at pin 12 = 0 V.
constexpr float octaveVolts = vt * 0.693147f;   ///< Pin 12: 18 mV an octave, a positive voltage lowering it.
constexpr float cellLimit = 5.73f;         ///< IREF (63 uA) in REQ: all the current a cell's input diode can lose.
constexpr float cellSwing = 6.0f;          ///< A buffer's swing about its 6.9 V: 12 V p-p.
constexpr float stageOhms = 91000.0f;      ///< REQ: what an input resistor is measured against.
constexpr float bufferGain = 3.4f;         ///< U110: 1 + R1144/R1146.
constexpr float qDivider = 1.636f / (51.0f + 1.636f);   ///< R1162 into R1163 and the resonance input's own 3.6K.
constexpr float qSlope = bufferGain * qDivider / (2.0f * vt);   ///< The resonance pair's tanh, per volt at the filter's output.
constexpr float cellHiss = 2.0e-4f;        ///< Volts of noise at the first cell, peak to peak: about -86 dB under a full oscillator.
constexpr float singsAt = 0.55f;           ///< RESONANCE where oscillation starts (para. 1-7, step 5).

// --- the final VCA (CA3280, para. 2-6) ---
constexpr float vcaLinearVolts = 0.5f * (15.0f - 0.6f) / 68000.0f * 40500.0f;   ///< Half of Id (R1141) through R1142 + R1140 and the diodes: 4.29 V.

// --- the envelopes (CEM 3310, para. 2-7) ---
constexpr float envTau = 24000.0f * 0.039e-6f;   ///< Rx Cx: R1197/R1201, C156/C161.
constexpr float envPeak = 5.0f, envAim = 6.5f;
constexpr float attackVolts = 5.0f * 100.0f / 1900.0f;   ///< A pot's end through 1.8M from -5 V (R1196, R1200, R1206, R1208).
constexpr float decayVolts = 5.0f * 100.0f / 2100.0f;    ///< ... through 2.0M (R1198, R1207).

// --- glide (para. 2-13) ---
constexpr float glideFarads = 0.01e-6f;    ///< C141.
constexpr float glideSource = (15.0f - 0.62f) / 30000.0f;   ///< Q106's current (R1164), mirrored by Q105 with its base at ground.

inline float clip(float v, float limit) { return std::clamp(v, -limit, limit); }

/// @brief 2^x, to better than a millionth.
inline float pow2(float x)
{
    const float whole = std::floor(x + 0.5f);
    const float y = (x - whole) * 0.69314718f;
    const float e = 1.0f + y * (1.0f + y * (0.5f + y * (1.0f / 6.0f + y * (1.0f / 24.0f + y * (1.0f / 120.0f + y * (1.0f / 720.0f))))));
    return std::ldexp(e, static_cast<int>(whole));
}

/// @brief tan(x) for 0 <= x < 1.1.
inline float tanSmall(float x)
{
    const float x2 = x * x;
    return x * (105.0f - 10.0f * x2) / (105.0f - 45.0f * x2 + x2 * x2);
}

/// @brief A step of @p height at @p since samples before this one: what to add to this sample
///        and to the one before for the edge to stay inside the band.
inline void edge(float height, float since, float& before, float& now)
{
    before += height * 0.5f * since * since;
    now -= height * 0.5f * (1.0f - since) * (1.0f - since);
}

/// @brief The same for a corner: the slope changing by @p slope a sample.
inline void corner(float slope, float since, float& before, float& now)
{
    const float r = 1.0f - since;
    before += slope * since * since * since * (1.0f / 6.0f);
    now += slope * r * r * r * (1.0f / 6.0f);
}

/// @brief The VCA's linearized input: straight until one diode has nearly all of Id, then flat.
inline float diodes(float x)
{
    const float m = std::fabs(x);
    if (m <= 0.8f) return x;
    if (m >= 1.2f) return std::copysign(1.0f, x);
    const float t = (m - 0.8f) * 2.5f;
    return std::copysign(0.8f + 0.4f * (t - 0.5f * t * t), x);
}

inline float softplus(float z) { return z > 20.0f ? z : std::log1p(std::exp(z)); }

/// @brief A 3310's time constant at knob @p k whose far end is @p end volts.
float envSeconds(float k, float end) { return envTau * std::exp(end * k / vt); }
float envCoefficient(float knob, float volts, float rate) { return 1.0f - std::exp(-1.0f / (rate * envSeconds(knob, volts))); }

}  // namespace

float pot(float k, float volts, float ohms)
{
    k = std::clamp(k, 0.0f, 1.0f);
    return volts * k * 100000.0f / (ohms + k * (1.0f - k) * 100000.0f);
}

// ---------------------------------------------------------------------------------------------
// U113, the microcomputer
// ---------------------------------------------------------------------------------------------

void Micro::reset()
{
    held = 0;
    depth = 0;
    code = 13 + 24;
    gateOut = finalGate = clockWas = pendingTrigger = clockSync = false;
    arpWas = arpDown = arpRunning = droneWas = false;
    arpAt = -1;
}

void Micro::key(int midiNote, bool down)
{
    int c = midiNote - midiOfCode0;
    while (c < 0) c += 12;
    while (c >= codes) c -= 12;
    for (int i = 0; i < depth; ++i)
        if (order[static_cast<std::size_t>(i)] == c) {
            for (int j = i; j + 1 < depth; ++j) order[static_cast<std::size_t>(j)] = order[static_cast<std::size_t>(j + 1)];
            --depth;
            break;
        }
    if (down) {
        if (depth == static_cast<int>(order.size())) {   // more fingers than it keeps: the oldest goes
            held &= ~(std::uint64_t{1} << order[0]);
            for (int j = 0; j + 1 < depth; ++j) order[static_cast<std::size_t>(j)] = order[static_cast<std::size_t>(j + 1)];
            --depth;
        }
        order[static_cast<std::size_t>(depth++)] = static_cast<std::uint8_t>(c);
        held |= std::uint64_t{1} << c;
        pendingTrigger = true;
    } else {
        held &= ~(std::uint64_t{1} << c);
    }
}

void Micro::allOff()
{
    held = 0;
    depth = 0;
    pendingTrigger = false;
}

int Micro::lowest() const { return held ? __builtin_ctzll(held) : code; }

int Micro::nextArp(bool upDown)
{
    const auto above = [&](int from) {
        for (int c = from + 1; c < codes; ++c)
            if (held >> c & 1u) return c;
        return -1;
    };
    const auto below = [&](int from) {
        for (int c = from - 1; c >= 0; --c)
            if (held >> c & 1u) return c;
        return -1;
    };
    if (!upDown) {
        const int n = above(arpAt);
        return arpAt = n >= 0 ? n : lowest();
    }
    int n = arpDown ? below(arpAt) : above(arpAt);
    if (n < 0) {   // the end: turn round, without sounding it twice
        arpDown = !arpDown;
        n = arpDown ? below(arpAt) : above(arpAt);
    }
    if (n < 0) n = lowest();   // one key
    return arpAt = n;
}

bool Micro::takeClockSync()
{
    const bool was = clockSync;
    clockSync = false;
    return was;
}

bool Micro::tick(const Panel& p, bool clockHigh)
{
    const bool rise = clockHigh && !clockWas;
    clockWas = clockHigh;
    const bool any = held != 0;
    const bool arp = p.arp != Panel::arpOff;
    bool trigger = false;
    bool keyGate = gateOut;

    if (arp) {
        if (!arpWas) {
            arpAt = -1;
            arpDown = false;
        }
        if (!any) {
            keyGate = false;
            arpAt = -1;
            arpRunning = false;
        } else {
            if (!arpRunning) {   // S127B: the first key starts the clock afresh
                arpRunning = true;
                clockSync = true;
                clockWas = false;
            } else if (rise) {
                code = nextArp(p.arp == Panel::arpUpDown);
                trigger = true;
            }
            keyGate = clockHigh && arpAt >= 0;
        }
        pendingTrigger = false;
    } else {
        arpRunning = false;
        if (pendingTrigger) {
            // NORMAL: the lowest key, one trigger for a run of held keys. RETRIG: the newest, each triggering.
            const bool first = !gateOut;
            code = p.retrig && depth > 0 ? order[static_cast<std::size_t>(depth - 1)] : lowest();
            trigger = p.retrig || first;
            pendingTrigger = false;
        } else if (any) {   // a key let go under others: the pitch falls back, nothing triggers
            if (!p.retrig) code = lowest();
            else if (!(held >> code & 1u) && depth > 0) code = order[static_cast<std::size_t>(depth - 1)];
        }
        keyGate = any;
        if (!any) depth = 0;
    }
    arpWas = arp;

    // S129 REPEAT/EXT: the clock gates and triggers in place of the keys. S130 DRONE: both held high.
    bool gate = keyGate;
    if (p.repeat && !arp) {
        gate = clockHigh;
        trigger = rise;
    }
    if (p.drone) {
        trigger = !droneWas && !gate;   // C157 passes only the switch's own edge
        gate = true;
    }
    droneWas = p.drone;
    gateOut = keyGate;
    finalGate = gate;
    return trigger;
}

// ---------------------------------------------------------------------------------------------
// the board
// ---------------------------------------------------------------------------------------------

namespace {
/// @brief The resonance cell's gain for the share @p x of the current at 10: easing off as it rises.
inline float cellGain(float x) { return x / (1.0f + 0.6f * x); }
inline float resShare(float k) { return pot(k, 15.0f, 200000.0f) / 7.5f; }
constexpr float perVolt = 2000.0f / 100000.0f;   ///< The filter's CV summer (U115-8, R1174 2K back).
}  // namespace

float Board::loopGain(float k) { return 4.0f * cellGain(resShare(k)) / cellGain(resShare(singsAt)); }
float Board::cutoffAt(float k) { return poleHz * pow2(-(15.0f * 2000.0f / 200000.0f - perVolt * pot(k, 15.0f, 100000.0f)) / octaveVolts); }
float Board::envOctavesPerVolt(float k) { return perVolt * pot(k, 1.0f, 47000.0f) / octaveVolts; }
float Board::keyOctavesPerVolt(float k) { return perVolt * pot(k, 1.0f, 75000.0f) / octaveVolts; }
float Board::attackSeconds(float k) { return envSeconds(k, attackVolts); }
float Board::decaySeconds(float k) { return envSeconds(k, decayVolts); }
float Board::lfoHz(float k) { return lfoTop * pow2(pot(k, 15.0f, 200000.0f) - 7.5f); }
float Board::aOctaves(float k) { return pot(k, 15.0f, 1.2e6f); }
float Board::bOctaves(float k, bool lo)
{
    k = std::clamp(k, 0.0f, 1.0f);
    if (!lo) return 15.0f * 100.0f / (300.0f + 100.0f * (1.0f - k)) - 3.75f;
    const float up = 100.0f * (1.0f - k), down = 100.0f * k + 47.0f;
    const float open = 15.0f - 30.0f * up / (up + down);
    return open * 100.0f / (300.0f + up * down / (up + down)) - 3.75f;
}
namespace {
float glideBase(float k)
{
    k = std::clamp(k, 0.0f, 1.0f);
    const float across = k <= 0.0f ? 0.0f : 1.0f / (1.0f / 13000.0f + 1.0f / (k * 100000.0f));
    return 15.0f * across / (390000.0f + 160000.0f + across);
}
}  // namespace
float Board::glideVoltsPerSecond(float k) { return glideSource * std::exp(-glideBase(k) / vt) / glideFarads; }

Board::Board() { prepare(48000.0f); }

void Board::prepare(float sampleRate)
{
    fs = sampleRate > 8000.0f ? sampleRate : 48000.0f;
    fsOver = fs * static_cast<float>(oversample);
    cpu.reset();
    a = Vco{};
    b = Vco{};
    b.phase = 0.37;   // two chips never start together
    lfoPhase = 0.0;
    filtEnv = Env{};
    ampEnv = Env{};
    glideV = glideB = static_cast<float>(cpu.dac()) / 12.0f;
    held = redLp = 0.0f;
    for (float& x : pinks) x = 0.0f;
    quiet = 0;
    autoPulse = 0.0f;
    gateNow = gateWas = false;
    aHold = bHold = bOut = 0.0f;
    s1 = s2 = s3 = s4 = y4 = hp = 0.0f;
    noiseLp = preHp1 = preHp2 = extWas = 0.0f;
    ampWas = 0.0f;
    rng = 0x12345678u;
    line.fill(0.0f);
    lineAt = 0;

    // the way back down: a windowed sinc (Kaiser, 80 dB) across half the rate
    taps = 24 * oversample;
    const double beta = 7.857;
    const auto bessel = [](double x) {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 30; ++k) {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    };
    double total = 0.0;
    for (int i = 0; i < taps; ++i) {
        const double t = i - 0.5 * (taps - 1);
        const double x = t / oversample;
        const double sinc = std::fabs(x) < 1e-9 ? 1.0 : std::sin(pi * x) / (pi * x);
        const double r = 2.0 * i / (taps - 1) - 1.0;
        const double w = bessel(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / bessel(beta);
        fir[static_cast<std::size_t>(i)] = static_cast<float>(sinc * w);
        total += sinc * w;
    }
    for (int i = 0; i < taps; ++i) fir[static_cast<std::size_t>(i)] = static_cast<float>(fir[static_cast<std::size_t>(i)] / total);
    derive();
}

void Board::derive()
{
    // --- the oscillators' summing nodes, in octaves (100K: R121, R133, R127, R125 and OSC B's) ---
    const float tune = pot(p.masterTune, 15.0f, 4.7e6f) - pot(0.5f, 15.0f, 4.7e6f);   // R1210 through R126 / R146
    // R1: the wheel turns a part of its track between +/-5.7 V (R118, R117), then D101/D102 take
    // their drop: a deadband about the middle, and a fifth or so at the ends
    const float wheelVolts = std::clamp(p.pitchWheel, -1.0f, 1.0f) * 1.083f;
    const float bend = std::copysign(0.04f * softplus((std::fabs(wheelVolts) - 0.5f) / 0.04f), wheelVolts);
    d.aBase = static_cast<float>(std::clamp(p.aOctave, 0, 3)) + aOctaves(p.aFreq) - (p.centred ? aOctaves(0.5f) : 0.0f) + tune + bend - tuneVolts;   // R119 through R131
    // R139: in NORMAL its low end is open, so it is 0..100K in series with R153 (300K) from +15 V;
    // in LO FREQ the low end goes through R141 (47K) to -15 V. The OFFSET trim takes out what it reads at 0.
    d.bBase = static_cast<float>(std::clamp(p.bOctave, 0, 3)) + bOctaves(p.bFreq, p.bLoFreq) - (p.centred ? bOctaves(0.5f, false) : 0.0f) + tune + bend - tuneVolts;
    d.bKybd = p.bKybd ? 1.0f : 0.0f;   // S117

    // --- pulse widths: the PW summers (U104), 0..5 V at pin 5 for 0..100 % ---
    d.aPw = pot(p.aPw, 5.0f, 100000.0f);   // R165 through R169
    d.bPw = pot(p.bPw, 5.0f, 100000.0f);   // R187 through R186

    // --- OSC A's summer: R172 (120K) and R171 (200K) into the follower U105-7; a switch that is off grounds its resistor ---
    d.aSaw = p.aSaw ? 0.625f : 0.0f;
    d.aPulseLow = p.aPulse ? 0.375f * aPulseLow : 0.0f;
    d.aPulseSwing = p.aPulse ? 0.375f * (aPulseHigh - aPulseLow) : 0.0f;
    // --- OSC B's and the LFO's: R180/R151 (100K), R183/R152 (200K) and R182/R115 (33K) at the + input; the
    //     triangle through R196/R1105 (100K) into the - input with R197/R1104 (560K) from -15 V, R179/R114 back ---
    const auto summer = [](bool saw, bool tri, bool pulse, float& sawGain, float& pulseGain, float& triGain, float& offset) {
        const float gain = tri ? 1.0f + 100.0f / (1.0f / (1.0f / 100.0f + 1.0f / 100.0f + 1.0f / 560.0f)) : 2.0f;   // R181/R116 alone, or with the triangle's
        const float sum = 1.0f / 100.0f + 1.0f / 200.0f + 1.0f / 33.0f;
        sawGain = saw ? gain * (1.0f / 100.0f) / sum : 0.0f;
        pulseGain = pulse ? gain * (1.0f / 200.0f) / sum : 0.0f;
        triGain = tri ? -1.0f : 0.0f;
        offset = tri ? 15.0f * 100.0f / 560.0f : 0.0f;
    };
    summer(p.bSaw, p.bTri, p.bPulse, d.bSaw, d.bPulse, d.bTri, d.bOffset);
    summer(p.lfoSaw, p.lfoTri, p.lfoPulse, d.lSaw, d.lPulse, d.lTri, d.lOffset);

    // --- the mixer into the filter's first cell: R1132 through R1147 (150K), R1133 through R1148 (120K), R1152 (220K) ---
    d.mixA = pot(p.mixA, 1.0f, 150000.0f) * stageOhms / 100000.0f;
    d.mixB = pot(p.mixB, 1.0f, 120000.0f) * stageOhms / 100000.0f;
    d.mixNoise = stageOhms / 220000.0f;

    // --- the modulation busses (para. 2-8): each source's pot through 100K to one buffer, its other 100K grounded ---
    const float knob[3] = {p.modEnv, p.modOscB, p.modLfo};
    const int route[3] = {p.routeEnv, p.routeOscB, p.routeLfo};
    float direct[3], wheel[3], sumDirect = 0.0f, sumWheel = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float kk = std::clamp(knob[i], 0.0f, 1.0f);
        const float g = 1.0f / (1.0f + kk * (1.0f - kk));
        direct[i] = route[i] == Panel::direct ? g * kk : 0.0f;
        wheel[i] = route[i] == Panel::wheel ? g * kk : 0.0f;
        sumDirect += route[i] == Panel::direct ? g : 1.0f;
        sumWheel += route[i] == Panel::wheel ? g : 1.0f;
    }
    const float directGain = 2.0f / sumDirect;                    // U101-14: 1 + R112/R113
    const float wheelGain = (1.0f + 220.0f / 43.0f) / sumWheel;   // U101-1: 1 + R109/R104
    d.dirEnv = directGain * direct[0], d.dirB = directGain * direct[1], d.dirLfo = directGain * direct[2];
    d.whEnv = wheelGain * wheel[0], d.whB = wheelGain * wheel[1], d.whLfo = wheelGain * wheel[2];

    // --- the filter's CV summer (U115-8, R1174 2K back): volts at pin 12 ---
    d.cutBase = 15.0f * 2000.0f / 200000.0f - perVolt * pot(p.cutoff, 15.0f, 100000.0f);   // R1175 from -15 V; R1188 through R1171
    d.cutKybd = perVolt * pot(p.filterKybd, 1.0f, 75000.0f);                              // R1191 through R1173
    d.cutEnv = perVolt * pot(p.filterEnv, 1.0f, 47000.0f);                                // R1190 through R1172
    // --- resonance: R1189 through R1157 (200K) into pin 9, the cell's gain easing off as the current rises ---
    d.resAt = resShare(p.resonance);
    d.resonance = loopGain(p.resonance);

    // --- the envelopes ---
    d.fa = envCoefficient(p.fAttack, attackVolts, fs), d.fd = envCoefficient(p.fDecay, decayVolts, fs), d.fr = envCoefficient(p.fRelease, attackVolts, fs);
    d.aa = envCoefficient(p.aAttack, attackVolts, fs), d.ad = envCoefficient(p.aDecay, decayVolts, fs), d.ar = envCoefficient(p.aRelease, attackVolts, fs);
    d.fs = envPeak * std::clamp(p.fSustain, 0.0f, 1.0f);   // R1194 under R1199 (200K) from +15 V
    d.as = envPeak * std::clamp(p.aSustain, 0.0f, 1.0f);

    // --- glide: R1139 across R1165 (13K) under R1167 + R1166 from +15 V sets Q105's base, 0..0.3 V ---
    d.glideVb = glideBase(p.glide);

    // --- the LFO: R160 through R191 (200K), 7.5 octaves under its top ---
    d.lfoInc = lfoHz(p.lfoFreq) / fs;
    d.volume = std::clamp(p.volume, 0.0f, 1.0f);   // R1211 turns the envelope down on its way to Q104
}

void Board::stepEnv(Env& e, bool gate, bool trigger, float ka, float kd, float kr, float sustain)
{
    if (!gate) {
        e.attacking = false;
        e.v -= e.v * kr;
        return;
    }
    if (trigger) e.attacking = true;
    if (e.attacking) {
        e.v += (envAim - e.v) * ka;
        if (e.v >= envPeak) {
            e.v = envPeak;
            e.attacking = false;
        }
    } else {
        e.v += (sustain - e.v) * kd;   // with a gate and no trigger it goes to the sustain level this way too
    }
}

/// @brief One of the 3320's cells and its buffer: @p in and the capacitor @p s as the stage's
///        output would read with every stage taken as non-inverting. The cell's input diode
///        limits what the stage can be pushed by on one side (which side alternates down the chain).
inline float Board::stage(float in, float& s, float g, bool odd)
{
    float push = (in - s) / (1.0f + g);
    push = odd ? std::max(push, -cellLimit) : std::min(push, cellLimit);
    const float y = std::clamp(s + g * push, -cellSwing, cellSwing);
    s = std::clamp(y + g * push, -cellSwing * 1.1f, cellSwing * 1.1f);
    return y;
}

/// @brief @p volts (C141's) toward @p to: at most @p perSample.
void Board::slew(float& volts, float to, float perSample) const
{
    const float gap = to - volts;
    if (std::fabs(gap) > 0.6f) {   // D110/D111: the pair is hard over
        volts += std::copysign(std::min(perSample, std::fabs(gap)), gap);
    } else {   // the pair's tanh: sinh of the gap dies away exponentially
        const float u = std::asinh(std::sinh(gap / (2.0f * vt)) * std::exp(-perSample / (2.0f * vt)));
        volts = std::fabs(u) < 1e-6f ? to : to - 2.0f * vt * u;
    }
}

void Board::process(const float* audioIn, float* out, unsigned int frames, Keys* keys)
{
    derive();
    const float dt = 1.0f / fs;
    // the chips wander a cent or so, slowly (once a block is often enough)
    {
        const float span = static_cast<float>(frames) * dt, tau = 12.0f, sigma = 0.0008f;
        const auto gauss = [&] {
            float sum = 0.0f;
            for (int i = 0; i < 4; ++i) {
                rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
                sum += static_cast<float>(rng >> 8) * (1.0f / 16777216.0f);
            }
            return (sum - 2.0f) * 1.7320508f;
        };
        const float pull = std::min(1.0f, span / tau), kick = sigma * std::sqrt(2.0f * pull);
        driftA += -driftA * pull + kick * gauss();
        driftB += -driftB * pull + kick * gauss();
    }
    const float hpCoef = 1.0f - std::exp(-2.0f * pi * 1.064f / fsOver);    // C143 (2.2 uF) into R1145 (68K)
    const float pre1 = 1.0f - std::exp(-2.0f * pi * 15.9f / fsOver);       // C137 (.01) into R1127 (1M)
    const float pre2 = 1.0f - std::exp(-2.0f * pi * 30.8f / fsOver);       // R1121 (4.7K) on C132 + C133
    const float preLp = 1.0f - std::exp(-2.0f * pi * 15900.0f / fsOver);   // C136 (10 pF) across R1123 (1M)
    const float preGain = 1.0f + 1.0e6f / 4700.0f;
    const float noiseVolts = 0.022f * std::clamp(p.mixNoise, 0.0f, 1.0f);   // at R1134's wiper
    const float extKnob = std::clamp(p.mixNoise, 0.0f, 1.0f);
    const float autoDecay = std::exp(-dt / (0.1e-6f * 119000.0f));         // C149 into R1167 beside R1166 + the pot
    const float maxInc = 0.45f, singsGain = cellGain(resShare(singsAt));
    const float step = 1.0f / static_cast<float>(oversample);
    const float mixTri = std::clamp(p.aTri, 0.0f, 1.0f), saw = d.aSaw * (1.0f - mixTri), tri = d.aSaw * mixTri * sawVolts;   // the mod
    const float modWheel = std::clamp(p.modWheel, 0.0f, 1.0f);
    const auto take = [&](int dest, float wheelBus, float directBus) {
        return dest == Panel::toWheel ? wheelBus : dest == Panel::toDirect ? directBus : 0.0f;
    };

    for (unsigned int i = 0; i < frames; ++i) {
        // --- U106, the LFO: the same summer as OSC B's ---
        lfoPhase += static_cast<double>(d.lfoInc);
        if (lfoPhase >= 1.0) {
            lfoPhase -= 1.0;
            dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
            held = (static_cast<float>(dice >> 8) * (1.0f / 16777216.0f) - 0.5f) * 5.0f;   // the mod's sample & hold: as far as the triangle goes
        }
        const float lp = static_cast<float>(lfoPhase);
        bool clock = lp < lfoSquare;
        // --- U113 (or who plays in its place): the keys, the mode switches, the clock ---
        bool trigger;
        float dacVolts, dacB;
        if (keys) {
            const Keys::Now n = keys->tick(clock);
            if (n.restart) lfoPhase = 0.0, clock = true;
            gateNow = n.gate, trigger = n.trigger && n.gate;
            dacVolts = n.a, dacB = n.b;
        } else {
            trigger = cpu.tick(p, clock);
            if (cpu.takeClockSync()) {   // Q102 empties the LFO's capacitor: the first step comes at once
                lfoPhase = 0.0;
                clock = true;
                trigger = cpu.tick(p, clock) || trigger;
            }
            gateNow = cpu.gate();
            dacVolts = dacB = static_cast<float>(cpu.dac()) / 12.0f;
        }
        const float lfoNow = static_cast<float>(lfoPhase);
        float lfoVolts = clip(d.lSaw * sawVolts * lfoNow + d.lPulse * (clock ? pulseVolts : 0.0f) +
                                        d.lTri * triVolts * (1.0f - std::fabs(2.0f * lfoNow - 1.0f)) + d.lOffset,
                                    rail);
        if (p.lfoSource == Panel::lfoInverted) lfoVolts = -lfoVolts;
        else if (p.lfoSource == Panel::lfoSampleHold) lfoVolts = held;

        // --- U112 and the glide circuit: the DAC's step slewed into C141, then the 1 V subtracter ---
        if (gateNow && !gateWas) autoPulse = 1.0f;
        gateWas = gateNow;
        autoPulse *= autoDecay;
        if (glideV != dacVolts || glideB != dacB) {
            const float vb = p.glideAuto ? d.glideVb * (1.0f - 1.163f * autoPulse) : d.glideVb;   // AUTO: -GATE through C149 pulls the base down
            const float perSample = glideSource * std::exp(-std::max(vb, 0.0f) / vt) / glideFarads * dt;   // volts a sample, flat out
            const bool one = glideV == glideB && dacVolts == dacB;
            slew(glideV, dacVolts, perSample);
            if (one) glideB = glideV;
            else slew(glideB, dacB, perSample);
        }
        const float kybdB = glideB - 1.0f;
        const float kybd = glideV - 1.0f;

        // --- U116, U117 ---
        stepEnv(filtEnv, gateNow, trigger, d.fa, d.fd, d.fr, d.fs);
        stepEnv(ampEnv, gateNow, trigger, d.aa, d.ad, d.ar, d.as);
        // Q104 turns the amplifier envelope into the VCA's bias: R1168 lifts it 0.32 V against the
        // transistor's drop, R1143 (3.9K) sets the current; 1 is all of it
        const float amp = softplus((ampEnv.v * d.volume * (1.0f + 1.0f / 47.0f) + 15.0f / 47.0f - 0.58f) / 0.03f) * 0.03f / 4.846f;

        const float slowA = d.aBase + kybd + driftA;
        const float slowB = d.bBase + d.bKybd * kybdB + driftB;
        const float contour = p.envInvert ? -filtEnv.v : filtEnv.v;
        const float slowDirect = d.dirEnv * contour + d.dirLfo * lfoVolts;
        const float slowWheel = d.whEnv * contour + d.whLfo * lfoVolts;
        const float slowCut = d.cutBase - d.cutKybd * kybd - d.cutEnv * contour;
        const float ext = audioIn ? audioIn[i] : 0.0f;

        if (p.rest && silent() && ampWas < 1e-3f && d.resonance < 3.8f && p.destRes == Panel::off) {   // nothing gets through: only the oscillators run on (a filter that sings must not stop)
            const auto on = [&](Vco& v, float octaves) {
                v.phase += static_cast<double>(std::min(440.0f * pow2(octaves) / fsOver, maxInc)) * oversample;
                v.phase -= std::floor(v.phase);
            };
            on(a, slowA), on(b, slowB);
            // C143 stays charged to what the oscillators average, so a note starts without a thump
            const float dutyA = std::clamp(d.aPw * 0.2f, 0.0f, 1.0f), dutyB = std::clamp(d.bPw * 0.2f, 0.0f, 1.0f);
            const float mean = d.mixA * (0.5f * saw * sawVolts + 0.5f * tri + d.aPulseLow + dutyA * d.aPulseSwing) +
                               d.mixB * (0.5f * d.bSaw * sawVolts + dutyB * d.bPulse * pulseVolts + 0.5f * d.bTri * triVolts + d.bOffset);
            s1 = s2 = s3 = s4 = y4 = hp = clip(mean, cellSwing);
            ampWas = 0.0f;
            extWas = ext;
            for (int n = 0; n < oversample; ++n) {
                line[static_cast<std::size_t>(lineAt)] = line[static_cast<std::size_t>(lineAt + taps)] = 0.0f;
                if (++lineAt >= taps) lineAt = 0;
            }
            if (quiet < taps) quiet += oversample;
        } else {
            quiet = 0;
        }

        for (int n = quiet > 0 ? oversample : 0; n < oversample; ++n) {
            const float frac = static_cast<float>(n + 1) * step;
            // --- the busses, with OSC B as it was a moment ago ---
            const float directBus = clip(slowDirect + d.dirB * bOut, rail);
            const float wheelBus = modWheel * clip(slowWheel + d.whB * bOut, rail);

            // --- U103, OSC B ---
            const float incB = std::min(440.0f * pow2(slowB + take(p.destBFreq, wheelBus, directBus)) / fsOver, maxInc);
            const float widthB = (d.bPw - take(p.destBPw, wheelBus, directBus)) * 0.2f;
            float before = 0.0f, now = 0.0f;
            const double wasB = b.phase;
            b.phase += static_cast<double>(incB);
            bool wrapB = false;
            float sinceB = 0.0f;
            if (b.phase >= 1.0) {
                b.phase -= 1.0;
                wrapB = true;
                sinceB = std::clamp(static_cast<float>(b.phase) / incB, 0.0f, 1.0f);
                float height = -sawVolts * d.bSaw;
                if (!b.high && widthB > 0.0f) {
                    b.high = true;
                    height += pulseVolts * d.bPulse;
                }
                edge(height, sinceB, before, now);
                corner(2.0f * sawVolts * incB * d.bTri, sinceB, before, now);
            } else if (wasB < 0.5 && b.phase >= 0.5) {
                corner(-2.0f * sawVolts * incB * d.bTri, std::clamp((static_cast<float>(b.phase) - 0.5f) / incB, 0.0f, 1.0f), before, now);
            }
            const float phB = static_cast<float>(b.phase);
            if (b.high && phB >= widthB) {
                b.high = false;
                edge(-pulseVolts * d.bPulse, std::clamp((phB - widthB) / incB, 0.0f, 1.0f), before, now);
            } else if (!b.high && phB < widthB && !wrapB) {   // the width swept past it
                b.high = true;
                edge(pulseVolts * d.bPulse, 0.5f, before, now);
            }
            const float rawB = d.bSaw * sawVolts * phB + d.bPulse * (b.high ? pulseVolts : 0.0f) +
                               d.bTri * triVolts * (1.0f - std::fabs(2.0f * phB - 1.0f)) + d.bOffset;
            bOut = clip(bHold + before, rail);
            bHold = rawB + now;

            // --- U102, OSC A; Q101 resets it on OSC B's sawtooth edge ---
            const float incA = std::min(440.0f * pow2(slowA + take(p.destAFreq, wheelBus, directBus)) / fsOver, maxInc);
            const float widthA = (d.aPw - take(p.destAPw, wheelBus, directBus)) * 0.2f;
            before = now = 0.0f;
            const auto wrapA = [&](float since) {
                float height = -sawVolts * saw;
                if (!a.high && widthA > 0.0f) {
                    a.high = true;
                    height += d.aPulseSwing;
                }
                edge(height, std::clamp(since, 0.0f, 1.0f), before, now);
                if (tri > 0.0f) corner(4.0f * tri * incA, std::clamp(since, 0.0f, 1.0f), before, now);
            };
            const double wasA = a.phase;
            bool wrappedA = false;
            if (p.aSync && wrapB) {
                double ran = a.phase + static_cast<double>(incA) * static_cast<double>(1.0f - sinceB);   // where it was when the reset came
                if (ran >= 1.0) {
                    ran -= 1.0;
                    wrapA(sinceB + static_cast<float>(ran) / incA);
                }
                float height = -sawVolts * static_cast<float>(ran) * saw - tri * (1.0f - std::fabs(2.0f * static_cast<float>(ran) - 1.0f));
                if (!a.high && widthA > 0.0f) {
                    a.high = true;
                    height += d.aPulseSwing;
                }
                edge(height, sinceB, before, now);
                a.phase = static_cast<double>(incA) * static_cast<double>(sinceB);
                wrappedA = true;
            } else {
                a.phase += static_cast<double>(incA);
                if (a.phase >= 1.0) {
                    a.phase -= 1.0;
                    wrapA(static_cast<float>(a.phase) / incA);
                    wrappedA = true;
                } else if (tri > 0.0f && wasA < 0.5 && a.phase >= 0.5) {
                    corner(-4.0f * tri * incA, std::clamp((static_cast<float>(a.phase) - 0.5f) / incA, 0.0f, 1.0f), before, now);
                }
            }
            const float phA = static_cast<float>(a.phase);
            if (a.high && phA >= widthA) {
                a.high = false;
                edge(-d.aPulseSwing, std::clamp((phA - widthA) / incA, 0.0f, 1.0f), before, now);
            } else if (!a.high && phA < widthA && !wrappedA) {
                a.high = true;
                edge(d.aPulseSwing, 0.5f, before, now);
            }
            const float rawA = saw * sawVolts * phA + (tri > 0.0f ? tri * (1.0f - std::fabs(2.0f * phA - 1.0f)) : 0.0f) + d.aPulseLow + (a.high ? d.aPulseSwing : 0.0f);
            const float aOut = aHold + before;
            aHold = rawA + now;

            // --- Q103's noise or AUDIO IN, R1134, then U108's preamp ---
            float source;
            if (p.ext && audioIn) {
                source = (extWas + (ext - extWas) * frac) * extKnob;
            } else {
                float sum = 0.0f;
                for (int g = 0; g < 4; ++g) {
                    rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
                    sum += static_cast<float>(rng >> 8) * (1.0f / 16777216.0f);
                }
                float w = (sum - 2.0f) * 1.7320508f;
                if (p.noise == Panel::pink) {   // the mod's, three poles at this rate
                    pinks[0] = 0.9994122f * pinks[0] + w * 0.024773f;
                    pinks[1] = 0.990619f * pinks[1] + w * 0.07518f;
                    pinks[2] = 0.868899f * pinks[2] + w * 0.32095f;
                    w = (pinks[0] + pinks[1] + pinks[2] + w * 0.1848f) * 0.25f;
                } else if (p.noise == Panel::red) {
                    redLp = 0.998748f * redLp + w * 0.02505f;
                    w = redLp * 0.9f;
                }
                source = w * noiseVolts;
            }
            preHp1 += (source - preHp1) * pre1;
            noiseLp += ((source - preHp1) * preGain - noiseLp) * preLp;
            preHp2 += (noiseLp - preHp2) * pre2;
            const float preamp = clip(noiseLp - preHp2, rail);

            // --- U111, the filter (with the hiss of its first cell: what an oscillating filter starts from) ---
            rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
            const float hiss = (static_cast<float>(rng >> 8) * (1.0f / 16777216.0f) - 0.5f) * cellHiss;
            const float in = d.mixA * aOut + d.mixB * bOut + d.mixNoise * preamp + hiss;
            const float pin12 = slowCut - (2000.0f / 39000.0f) * take(p.destFilter, wheelBus, directBus);   // R1170
            const float hz = std::clamp(poleHz * pow2(-pin12 / octaveVolts), 4.0f, 0.3f * fsOver);
            const float g = tanSmall(pi * hz / fsOver);
            // the resonance cell's share: found with the loop closed (no sample of delay round it),
            // the pair's tanh taken at where the output is about to be
            const float loop = p.destRes == Panel::off ? d.resonance   // the mod: the bus into pin 9 beside the knob
                                                       : 4.0f * cellGain(std::clamp(d.resAt + take(p.destRes, wheelBus, directBus) / 7.5f, 0.0f, 2.0f)) / singsGain;
            const float G = g / (1.0f + g), G2 = G * G, G4 = G2 * G2, keep = 1.0f - G;
            const float rest = keep * (G2 * G * s1 + G2 * s2 + G * s3 + s4);
            const float was = clip(y4 - hp, rail / bufferGain) * qSlope;
            const float secant = std::fabs(was) < 1e-3f ? 1.0f : std::tanh(was) / was;
            const float ahead = (G4 * in + rest) / (1.0f + loop * secant * G4);
            const float back = loop / qSlope * std::tanh(clip(ahead - hp, rail / bufferGain) * qSlope);
            const float y1 = stage(in - back, s1, g, true);
            const float y2 = stage(y1, s2, g, false);
            const float y3 = stage(y2, s3, g, true);
            y4 = stage(y3, s4, g, false);
            lastCutoffHz = hz;

            // --- C143, U110's buffer, the final VCA ---
            const float ac = y4 - hp;
            hp += ac * hpCoef;
            const float buffer = clip(bufferGain * ac, rail);
            const float vca = (ampWas + (amp - ampWas) * frac) * diodes(buffer / vcaLinearVolts);

            line[static_cast<std::size_t>(lineAt)] = vca;
            line[static_cast<std::size_t>(lineAt + taps)] = vca;
            if (++lineAt >= taps) lineAt = 0;
            lastAHz = incA * fsOver;
        }
        if (quiet == 0) ampWas = amp;
        extWas = ext;
        if (quiet >= taps) {
            out[i] = 0.0f;
            continue;
        }
        float sum = 0.0f;
        const float* window = line.data() + lineAt;
        for (int t = 0; t < taps; ++t) sum += fir[static_cast<std::size_t>(t)] * window[t];
        out[i] = sum;
    }
}

}  // namespace p1
