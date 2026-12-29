#include "Wasp.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

/// @file Wasp.cpp
/// @brief The Wasp's controls and its voice (Wasp.hpp).

namespace {
constexpr float pi = 3.14159265f;

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

/// @brief tanh, near enough (a rational fit, exact at 0, 1 beyond +-3): the filter runs it six
///        times an oversampled step.
inline float softTanh(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

/// @brief A pulse of width @p w (0..1) at phase @p t, band-limited.
inline float pulse(float t, float dt, float w)
{
    float p = t < w ? 1.0f : -1.0f;
    p += blep(t, dt);
    float tf = t - w;
    if (tf < 0.0f) tf += 1.0f;
    p -= blep(tf, dt);
    return p;
}

// --- the filter's parts -----------------------------------------------------------------------------
// Signal levels are in units where an oscillator into the filter is +-0.5.

/// The inverters' open-loop gain: each integrator leaks with it, which caps the Q at about A / 2.
constexpr float inverterGain = 24.0f;
/// An OTA's input pair: linear for small signals, a tanh past its range.
constexpr float otaRange = 1.2f;
inline float ota(float u) { return otaRange * softTanh(u / otaRange); }
/// An inverter's output: soft, and further toward one rail than the other (its two transistors
/// unmatched) - so as it clips it bends the wave unevenly and adds even harmonics.
constexpr float railUp = 1.5f, railDown = 1.1f;
inline float inverter(float x) { return x >= 0.0f ? railUp * softTanh(x / railUp) : railDown * softTanh(x / railDown); }
/// The summing inverter (the high-pass): the same, with its resistors' headroom.
constexpr float sumUp = 2.4f, sumDown = 2.0f;
inline float summer(float x) { return x >= 0.0f ? sumUp * softTanh(x / sumUp) : sumDown * softTanh(x / sumDown); }
}  // namespace

float Wasp::Filter::process(float x, float g, float k, int mode)
{
    // A state-variable loop, solved for the high-pass as if it were linear (zero delay), then run
    // through its saturating parts: the summer, each OTA's input, each inverter's output. The
    // integrators' leak is damping added to the Q knob's.
    const float d = k + 2.0f / inverterGain;
    const float hp = summer((x - (d + g) * s1 - s2) / (1.0f + d * g + g * g));
    const float v1 = g * ota(hp);
    const float bp = inverter(v1 + s1);
    s1 = std::clamp(bp + v1, -4.0f, 4.0f);
    const float v2 = g * ota(bp);
    const float lp = inverter(v2 + s2);
    s2 = std::clamp(lp + v2, -4.0f, 4.0f);
    return mode == 0 ? lp : mode == 1 ? bp : hp;
}

namespace {
const Wasp::Spec panelSpecs[Wasp::sqKnobs] = {
        {"bend", "BEND", 0, 0.5f},             {"tune", "TUNE", 0, 0.5f},             {"glide", "GLIDE", 0, 0.0f},
        {"ft1", "OSC 1 FT", 5, 2.0f},          {"width", "OSC 1 WIDTH", 0, 1.0f},     {"wave1", "OSC 1 WAVE", 3, 1.0f},
        {"ft2", "OSC 2 FT", 5, 2.0f},          {"pitch2", "OSC 2 PITCH", 0, 11.0f / 15.0f}, {"wave2", "OSC 2 WAVE", 3, 0.0f},
        {"lfofreq", "CONTROL OSC FREQ", 0, 0.5f}, {"pitchmod", "PITCH MOD", 0, 0.0f},
        {"noise", "NOISE SIGNAL", 0, 0.0f},    {"lfowave", "CONTROL OSC WAVE", 6, 0.0f},
        {"freq", "FILTER FREQ", 0, 0.32f},     {"mode", "FILTER MODE", 3, 0.0f},      {"q", "Q", 0, 0.62f},
        {"flfo", "FILTER CONTROL OSC", 0, 0.5f}, {"fenv", "FILTER CONTROL ENV", 0, 0.88f},
        {"va", "VCA ATTACK", 0, 0.0f},         {"vd", "VCA DECAY", 0, 0.42f},         {"vs", "SUSTAIN LEVEL", 0, 0.55f},
        {"ea", "CONTROL ATTACK", 0, 0.0f},     {"ed", "CONTROL DECAY", 0, 0.38f},     {"edelay", "DELAY", 0, 0.025f},
        {"volume", "VOLUME", 0, 0.8f},
};

/// What the sequencer's pages can go to past OFF and PITCH: the panel's knobs.
const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> v;
        for (int c = 0; c < Wasp::sqKnobs; ++c)
            if (panelSpecs[c].positions == 0) v.push_back(c);
        return v;
    }();
    return list;
}
}  // namespace

int Wasp::sqDestCount() { return 3 + static_cast<int>(destKnobs().size()); }   // the last: oscillator 2's own pitch
int Wasp::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    if (d == sqDestCount() - 1) return -3;
    const std::size_t k = static_cast<std::size_t>(d - 2);
    return k < destKnobs().size() ? destKnobs()[k] : -1;
}

const Wasp::Spec& Wasp::spec(int c)
{
    // the panel's, then the step sequencer's, named once
    struct Table {
        std::array<Spec, controlCount> specs{};
        std::array<std::string, controlCount> keys, names;
        Table()
        {
            for (int k = 0; k < sqKnobs; ++k) specs[static_cast<std::size_t>(k)] = panelSpecs[k];
            const int freqAt = static_cast<int>(std::find(destKnobs().begin(), destKnobs().end(), static_cast<int>(filterFreq)) - destKnobs().begin()) + 2;
            const float destDef[StepSeq::pages] = {1.0f, static_cast<float>(freqAt), 0.0f};   // PITCH, FILTER FREQ, OFF
            const float amountDef[StepSeq::pages] = {1.0f, 0.75f, 0.75f};
            for (int o = 0; o < StepSeq::count; ++o) {
                const std::size_t i = static_cast<std::size_t>(sqKnobs + o);
                int positions = 0;
                float def = 0.0f;
                StepSeq::describe(o, keys[i], names[i], positions, def, sqDestCount(), destDef, amountDef);
                specs[i] = {keys[i].c_str(), names[i].c_str(), positions, def};
            }
        }
    };
    static const Table table;
    return table.specs[static_cast<std::size_t>(std::clamp(c, 0, controlCount - 1))];
}

const char* Wasp::positionName(int c, int p)
{
    switch (c) {
    case osc1Ft: case osc2Ft: { static const char* n[5] = {"32", "16", "8", "4", "2"}; return n[std::clamp(p, 0, 4)]; }
    case osc1Wave: { static const char* n[3] = {"OFF", "SAW", "PULSE"}; return n[std::clamp(p, 0, 2)]; }
    case osc2Wave: { static const char* n[3] = {"OFF", "SAW", "SQUARE"}; return n[std::clamp(p, 0, 2)]; }
    case lfoWave: { static const char* n[6] = {"SINE", "RISE", "FALL", "SQUARE", "NOISE", "RND"}; return n[std::clamp(p, 0, 5)]; }
    case filterMode: { static const char* n[3] = {"LO", "BAND", "HI"}; return n[std::clamp(p, 0, 2)]; }
    default:
        if (c >= sqDest && c < sqDest + StepSeq::pages) {
            const int d = sqDestControl(p);
            return d == -1 ? "OFF" : d == -2 ? "PITCH" : d == -3 ? "PITCH OSC 2" : spec(d).name;
        }
        if (c >= sqKnobs) return StepSeq::positionName(c - sqKnobs, p);
        return "";
    }
}

float Wasp::vcaAttackSeconds(float k) { return 0.003f * std::pow(2.0f / 0.003f, clamp01(k)); }
float Wasp::vcaDecaySeconds(float k) { return 0.003f * std::pow(12.0f / 0.003f, clamp01(k)); }
float Wasp::envSeconds(float k) { return 0.015f * std::pow(6.0f / 0.015f, clamp01(k)); }
float Wasp::envDelaySeconds(float k) { return repeatAt(k) ? 0.0f : (clamp01(k) - 0.02f) / 0.98f; }
float Wasp::lfoHz(float k) { return std::pow(100.0f, clamp01(k)); }
float Wasp::cutoffHz(float k) { return 30.0f * std::pow(16000.0f / 30.0f, clamp01(k)); }
float Wasp::glideSeconds(float k) { const float c = clamp01(k); return 3.0f * c * c; }
float Wasp::osc2Semis(float k) { return -11.0f + 15.0f * clamp01(k); }
float Wasp::bendSemis(float k)
{
    // 270 degrees of travel, the middle 90 dead: a third of it does nothing, the rest a semitone
    const float off = clamp01(k) - 0.5f;
    const float dead = 1.0f / 6.0f;
    if (std::fabs(off) <= dead) return 0.0f;
    return (off > 0.0f ? 1.0f : -1.0f) * (std::fabs(off) - dead) / (0.5f - dead);
}

Wasp::Wasp()
{
    seq.setSecondPitch(sqDestCount() - 1);
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
}

void Wasp::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    over = rate > 100000.0f ? 1 : rate > 50000.0f ? 2 : 4;
    filter = Filter{};
    lastIn = 0.0f;
    vcaEnv = ctlEnv = 0.0f;
    vcaStage = idle;
    ctlStage = cIdle;
    // the decimator: a fourth-order Butterworth low-pass at 0.45 of the output rate
    const float fs = rate * static_cast<float>(over);
    const float fc = std::min(0.45f * rate, 0.45f * fs);
    static constexpr float qs[2] = {0.5411961f, 1.3065630f};
    for (int s = 0; s < 2; ++s) {
        const float w = 2.0f * pi * fc / fs, cw = std::cos(w), alpha = std::sin(w) / (2.0f * qs[s]);
        const float a0 = 1.0f + alpha;
        Biquad& b = decimator[static_cast<std::size_t>(s)];
        b = Biquad{};
        b.b0 = (1.0f - cw) * 0.5f / a0;
        b.b1 = (1.0f - cw) / a0;
        b.b2 = b.b0;
        b.a1 = -2.0f * cw / a0;
        b.a2 = (1.0f - alpha) / a0;
    }
}

void Wasp::noteOn(int n, int velocity)
{
    if (velocity <= 0) { noteOff(n); return; }
    const unsigned t = keyTail.load(std::memory_order_relaxed);
    if (t - keyHead.load(std::memory_order_acquire) >= keys.size()) return;
    keys[t % keys.size()] = {1, static_cast<std::uint8_t>(std::clamp(n, 0, 127))};
    keyTail.store(t + 1, std::memory_order_release);
}

void Wasp::noteOff(int n)
{
    const unsigned t = keyTail.load(std::memory_order_relaxed);
    if (t - keyHead.load(std::memory_order_acquire) >= keys.size()) return;
    keys[t % keys.size()] = {0, static_cast<std::uint8_t>(std::clamp(n, 0, 127))};
    keyTail.store(t + 1, std::memory_order_release);
}

void Wasp::allNotesOff() { panic.store(true, std::memory_order_release); }

float Wasp::noiseValue()
{
    // a 23-stage shift register, taps 23 and 18 (as a CMOS noise source has it), clocked each sample
    const std::uint32_t bit = ((lfsr >> 22) ^ (lfsr >> 17)) & 1u;
    lfsr = ((lfsr << 1) | bit) & 0x7fffffu;
    if (lfsr == 0) lfsr = 1;
    return (lfsr & 1u) ? 1.0f : -1.0f;
}

void Wasp::trigger()
{
    // a key from none held: the VCA envelope from where it is, the control envelope after its DELAY
    vcaStage = attackStage;
    ctlStage = cDelay;
    ctlTime = 0.0f;
}

bool Wasp::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    if (panic.exchange(false, std::memory_order_acq_rel)) {
        heldCount = 0;
        seq.keysUp();
        gate = false;
    }
    // the step sequencer: its switches and buttons, what its pages add to the knobs
    // the keys that go down and up in this block, first: recorded, it lets them have the voice
    for (unsigned h = keyHead.load(std::memory_order_relaxed); h != keyTail.load(std::memory_order_acquire); ++h) seq.key(keys[h % keys.size()].on, keys[h % keys.size()].note);
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], rate);
    const bool driving = seq.driving();
    modOff.fill(0.0f);
    seq.addTo(modOff.data(), destKnobs());
    if (!driving && seqGate) { gate = heldCount > 0; seqGate = false; }   // it stopped playing the voice: the keys again
    // the keys: the last held plays; a key over another moves the pitch without a new attack -
    // while the sequencer plays the voice, a key transposes it
    for (unsigned h = keyHead.load(std::memory_order_relaxed); h != keyTail.load(std::memory_order_acquire); ++h) {
        const KeyEvent e = keys[h % keys.size()];
        keyHead.store(h + 1, std::memory_order_release);
        if (driving) {
            if (e.on) {
                seq.keyShift(std::clamp(static_cast<int>(e.note) - 48, -36, 36));
                continue;
            }
            int w = 0;   // a key held since before it played: up
            for (int i = 0; i < heldCount; ++i)
                if (held[static_cast<std::size_t>(i)] != e.note) held[static_cast<std::size_t>(w++)] = held[static_cast<std::size_t>(i)];
            heldCount = w;
            continue;
        }
        if (e.on) {
            const bool legato = heldCount > 0 && gate;
            if (heldCount < static_cast<int>(held.size())) held[static_cast<std::size_t>(heldCount++)] = e.note;
            note = e.note;
            if (!legato) trigger();
            gate = true;
        } else {
            int w = 0;
            for (int i = 0; i < heldCount; ++i)
                if (held[static_cast<std::size_t>(i)] != e.note) held[static_cast<std::size_t>(w++)] = held[static_cast<std::size_t>(i)];
            heldCount = w;
            if (heldCount > 0) note = held[static_cast<std::size_t>(heldCount - 1)];
            else gate = false;
        }
    }
    if (!powered) gate = false;
    if (!gate && vcaStage != idle && vcaStage != releaseStage) vcaStage = releaseStage;
    if (!powered && vcaStage == idle) {
        seq.end();
        gateLed.store(false, std::memory_order_relaxed);
        return false;
    }
    const auto sw = [this](int c) { return static_cast<int>(std::lround(get(c))); };

    // the settings, once a block (the knobs with what the sequencer's pages add)
    const auto kn = [this](int c) { return clamp01(get(c) + modOff[static_cast<std::size_t>(c)]); };
    const float ft1 = 12.0f * static_cast<float>(std::clamp(sw(osc1Ft), 0, 4) - 2);
    const float ft2 = 12.0f * static_cast<float>(std::clamp(sw(osc2Ft), 0, 4) - 2);
    const int wave1 = std::clamp(sw(osc1Wave), 0, 2), wave2 = std::clamp(sw(osc2Wave), 0, 2);
    const float width = 0.10f + 0.40f * clamp01(kn(osc1Width));
    const float interval = osc2Semis(kn(osc2Pitch));
    const float bendNow = bendSemis(kn(bend)) + std::clamp(midiBend.load(std::memory_order_relaxed), -1.0f, 1.0f);
    const float tuneNow = (clamp01(kn(tune)) - 0.5f) * 4.0f;   // a tone either way
    const float lfoRate = lfoHz(kn(lfoFreq));
    const int lfoShape = std::clamp(sw(lfoWave), 0, 5);
    const float pmDepth = 2.0f * clamp01(kn(pitchMod));   // up to a tone
    const float noiseLevel = clamp01(kn(noise));
    const float cutBase = std::log2(cutoffHz(kn(filterFreq)) / 30.0f) * 12.0f;   // semitones over 30 Hz
    const int mode = std::clamp(sw(filterMode), 0, 2);
    const float qk = clamp01(kn(filterQ));
    // Q: maximally flat (damping 1.414) at the bottom, the damping squared away toward the top -
    // the inverters' leak is what is left; BAND keeps its fixed bandwidth
    const float damping = mode == 1 ? 1.0f : 1.41421356f * (1.0f - qk) * (1.0f - qk);
    const float lfoCut = (clamp01(kn(filterLfo)) - 0.5f) * 2.0f * 48.0f;   // +- four octaves
    const float envCut = (clamp01(kn(filterEnv)) - 0.5f) * 2.0f * 60.0f;   // +- five octaves
    const float aStep = 1.0f / (vcaAttackSeconds(kn(vcaAttack)) * rate);
    const float dCoef = std::exp(-4.6f / (vcaDecaySeconds(kn(vcaDecay)) * rate));
    const bool vcaRepeat = repeatAt(kn(vcaSustain));
    const float sus = vcaRepeat ? 0.0f : clamp01(kn(vcaSustain));
    const float caStep = 1.0f / (envSeconds(kn(envAttack)) * rate);
    const float cdStep = 1.0f / (envSeconds(kn(envDecay)) * rate);
    const bool ctlRepeat = repeatAt(kn(envDelay));
    const float delaySec = envDelaySeconds(kn(envDelay));
    // GLIDE: each oscillator's own lag (osc 2's a little slower, as two circuits are), to within a
    // semitone of two octaves in the time the manual gives
    const float gs = glideSeconds(kn(glide));
    const float lag1 = gs > 0.001f ? std::exp(-3.87f / (gs * rate)) : 0.0f;
    const float lag2 = gs > 0.001f ? std::exp(-3.87f / (gs * 1.2f * rate)) : 0.0f;
    const float level = powered ? clamp01(kn(volume)) : 0.0f;
    const float osRate = rate * static_cast<float>(over);
    const float overInv = 1.0f / static_cast<float>(over);

    const bool seq1 = seq.drivesFirst(), seq2 = seq.drivesSecond();
    const float seqNote = 48.0f + seq.semis(), seqNote2 = 48.0f + seq.semis2();
    for (unsigned int i = 0; i < frames; ++i) {
        // --- the step sequencer: its clock, and while it plays the voice its gate ------------------------
        const bool seqStart = seq.sample(i);
        if (driving) {
            if (seqStart && powered) trigger();
            gate = seq.gate() && powered;
            seqGate = true;
            if (!gate && vcaStage != idle && vcaStage != releaseStage) vcaStage = releaseStage;
        }

        // --- the control oscillator ------------------------------------------------------------------
        lfoPhase += lfoRate / rate;
        bool wrapped = false;
        if (lfoPhase >= 1.0) { lfoPhase -= 1.0; wrapped = true; }
        const float lp = static_cast<float>(lfoPhase);
        const float nz = noiseValue();
        if (wrapped) lfoHeld = static_cast<float>(lfsr & 0xffu) / 127.5f - 1.0f;   // RANDOM: the register sampled
        float lfo = 0.0f;
        switch (lfoShape) {
        case 0: lfo = std::sin(2.0f * pi * lp); break;
        case 1: lfo = 2.0f * lp - 1.0f; break;
        case 2: lfo = 1.0f - 2.0f * lp; break;
        case 3: lfo = lp < 0.5f ? 1.0f : -1.0f; break;
        case 4: lfo = nz; break;
        default: lfo = lfoHeld; break;
        }

        // --- the envelopes -----------------------------------------------------------------------------
        switch (vcaStage) {
        case attackStage: vcaEnv += aStep; if (vcaEnv >= 1.0f) { vcaEnv = 1.0f; vcaStage = decayStage; } break;
        case decayStage:
            vcaEnv = sus + (vcaEnv - sus) * dCoef;
            if (vcaRepeat) { if (vcaEnv < 0.01f) vcaStage = gate ? attackStage : releaseStage; }   // REPEAT: up again
            else if (std::fabs(vcaEnv - sus) < 1e-4f) vcaStage = sustainStage;
            break;
        case sustainStage: vcaEnv = sus + (vcaEnv - sus) * dCoef; if (vcaRepeat) vcaStage = decayStage; break;
        case releaseStage: vcaEnv *= dCoef; if (vcaEnv < 1e-5f) { vcaEnv = 0.0f; vcaStage = idle; } break;
        case idle: break;
        }
        switch (ctlStage) {
        case cDelay: ctlTime += 1.0f / rate; if (ctlTime >= delaySec) ctlStage = cAttack; break;
        case cAttack: ctlEnv += caStep; if (ctlEnv >= 1.0f) { ctlEnv = 1.0f; ctlStage = cDecay; } break;
        case cDecay:
            ctlEnv -= cdStep;
            if (ctlEnv <= 0.0f) { ctlEnv = 0.0f; ctlStage = ctlRepeat && gate ? cAttack : cIdle; }
            break;
        case cIdle: break;
        }

        // --- the oscillators: the keys, BEND, TUNE and the control oscillator, then each one's glide -------
        const float moved = bendNow + tuneNow + lfo * pmDepth;
        const float key = (seq1 ? seqNote : static_cast<float>(note)) + moved;
        const float key2 = seq2 ? seqNote2 + moved : key;   // a page on PITCH OSC 2: its own note
        const float want1 = key + ft1, want2 = key2 + ft2 + interval;
        const float target1 = 440.0f * std::exp2((want1 - 69.0f) / 12.0f);
        const float target2 = 440.0f * std::exp2((want2 - 69.0f) / 12.0f);
        // the lag in pitch (log frequency): hz from its octaves
        hz1 = lag1 > 0.0f ? target1 * std::exp2(std::log2(hz1 / target1) * lag1) : target1;
        hz2 = lag2 > 0.0f ? target2 * std::exp2(std::log2(hz2 / target2) * lag2) : target2;
        const float inc1 = std::min(0.45f, hz1 / rate), inc2 = std::min(0.45f, hz2 / rate);
        phase1 += inc1;
        if (phase1 >= 1.0) phase1 -= 1.0;
        phase2 += inc2;
        if (phase2 >= 1.0) phase2 -= 1.0;
        const float t1 = static_cast<float>(phase1), t2 = static_cast<float>(phase2);
        float o1 = 0.0f, o2 = 0.0f;
        if (wave1 == 1) o1 = 2.0f * t1 - 1.0f - blep(t1, inc1);
        else if (wave1 == 2) o1 = pulse(t1, inc1, width);
        if (wave2 == 1) o2 = 2.0f * t2 - 1.0f - blep(t2, inc2);
        else if (wave2 == 2) o2 = pulse(t2, inc2, 0.5f);
        const float x = 0.5f * (o1 + o2 + 0.9f * noiseLevel * nz);

        // --- the filter: FREQ, the control oscillator, the control envelope, the keyboard (from the
        //     oscillators' own glided pitch) and BEND; limited at both ends -------------------------------
        const float keyNow = std::log2(hz1 / 440.0f) * 12.0f + 69.0f - ft1;
        const float cut = cutBase + lfo * lfoCut + ctlEnv * envCut + (keyNow - 48.0f);
        const float hz = std::clamp(30.0f * std::exp2(cut / 12.0f), 30.0f, 16000.0f);
        const float g = std::tan(pi * std::min(hz, 0.45f * osRate) / osRate);
        float y = 0.0f;
        for (int s = 0; s < over; ++s) {
            const float in = lastIn + (x - lastIn) * static_cast<float>(s + 1) * overInv;
            float f = filter.process(in, g, damping, mode);
            if (over > 1) f = decimator[1].run(decimator[0].run(f));
            y = f;
        }
        lastIn = x;

        // --- the VCA and the output --------------------------------------------------------------------
        levelSmooth += (level - levelSmooth) * 0.002f;
        const float sOut = y * vcaEnv * levelSmooth * 0.8f;
        const float dc = sOut - dcIn + 0.9987f * dcOut;
        dcIn = sOut;
        dcOut = dc;
        const float o = std::tanh(dc);
        left[i] = o;
        right[i] = o;
        if (i + 1 == frames) lfoLed.store(0.5f + 0.5f * lfo, std::memory_order_relaxed);
    }
    gateLed.store(gate, std::memory_order_relaxed);
    seq.end();
    return true;
}
