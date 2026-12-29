#include "Laika.hpp"

#include <string>
#include <vector>

/// @file Laika.cpp
/// @brief The Laika's controls and its voice (Laika.hpp).

using namespace soviet;

namespace {
inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

const Laika::Spec panelSpecs[Laika::sqKnobs] = {
    {"v1coarse", "VCO 1 COARSE", 0, 0.5f}, {"v1fine", "VCO 1 FINE", 0, 0.5f},
    {"v1fm1", "VCO 1 FM LFO", 0, 0.0f},    {"v1fm1src", "VCO 1 FM LFO WAVE", 2, 0.0f},
    {"v1fm2", "VCO 1 FM S/H ADSR", 0, 0.0f}, {"v1fm2src", "VCO 1 FM SOURCE", 2, 0.0f},
    {"v1pw", "VCO 1 PULSE WIDTH", 0, 0.0f}, {"v1pwm", "VCO 1 PWM", 0, 0.0f}, {"v1pwmsrc", "VCO 1 PWM SOURCE", 2, 0.0f},
    {"v1kbd", "VCO 1 KYBD / LO FREQ", 2, 0.0f},
    {"v2coarse", "VCO 2 COARSE", 0, 0.5f}, {"v2fine", "VCO 2 FINE", 0, 0.52f},
    {"v2fm1", "VCO 2 FM LFO", 0, 0.0f},    {"v2fm1src", "VCO 2 FM LFO SOURCE", 2, 0.0f},
    {"v2fm2", "VCO 2 FM S/H ADSR", 0, 0.0f}, {"v2fm2src", "VCO 2 FM SOURCE", 2, 0.0f},
    {"v2pw", "VCO 2 PULSE WIDTH", 0, 0.0f}, {"v2pwm", "VCO 2 PWM", 0, 0.0f}, {"v2pwmsrc", "VCO 2 PWM SOURCE", 2, 0.0f},
    {"v2sync", "VCO 2 SYNC", 2, 0.0f},
    {"lfofreq", "LFO FREQ", 0, 0.65f},     {"glide", "PORTAMENTO", 0, 0.0f}, {"octave", "TRANSPOSE", 3, 1.0f}, {"duo", "VOICES", 2, 0.0f},
    {"sha", "S/H MIXER 1", 0, 0.0f},       {"shasrc", "S/H MIXER 1 SOURCE", 2, 0.0f},
    {"shb", "S/H MIXER 2", 0, 1.0f},       {"shbsrc", "S/H MIXER 2 SOURCE", 2, 0.0f},
    {"shlag", "S/H OUTPUT LAG", 0, 0.0f},  {"shtrig", "S/H TRIGGER", 2, 0.0f},
    {"mixn", "MIXER NOISE / RING", 0, 0.0f}, {"mixnsrc", "MIXER NOISE / RING SOURCE", 2, 0.0f},
    {"mix1", "MIXER VCO 1", 0, 0.8f},      {"mix1src", "MIXER VCO 1 WAVE", 2, 0.0f},
    {"mix2", "MIXER VCO 2", 0, 0.6f},      {"mix2src", "MIXER VCO 2 WAVE", 2, 1.0f},
    {"colour", "NOISE COLOUR", 2, 0.0f},
    {"freq", "VCF FREQ", 0, 0.45f},        {"res", "VCF RESONANCE", 0, 0.35f},
    {"fkbd", "VCF KYBD", 0, 0.5f},         {"fkbdsrc", "VCF KYBD / S/H MIXER", 2, 0.0f},
    {"fmod", "VCF MOD", 0, 0.0f},          {"fmodsrc", "VCF MOD SOURCE", 2, 1.0f},
    {"fenv", "VCF ENVELOPE", 0, 0.45f},    {"fenvsrc", "VCF ENVELOPE SOURCE", 2, 0.0f},
    {"hpf", "HPF FREQ", 0, 0.0f},
    {"vcagain", "VCA GAIN", 0, 0.0f},      {"vcaenv", "VCA ENVELOPE", 0, 0.9f}, {"vcasrc", "VCA SOURCE", 2, 1.0f},
    {"ara", "AR ATTACK", 0, 0.0f},         {"arr", "AR RELEASE", 0, 0.4f},   {"artrig", "AR TRIGGER", 2, 0.0f},
    {"adsra", "ADSR ATTACK", 0, 0.0f},     {"adsrd", "ADSR DECAY", 0, 0.5f}, {"adsrs", "ADSR SUSTAIN", 0, 0.4f},
    {"adsrr", "ADSR RELEASE", 0, 0.4f},    {"adsrtrig", "ADSR TRIGGER", 2, 0.0f},
    {"volume", "VOLUME", 0, 0.8f},           {"noise", "HUM AND HISS", 2, 0.0f},
};

constexpr float noiseLevel = 0.0028f; // the set's hum and hiss, with NOISE on
constexpr float resetTime = 2e-6f;   // the KT315 shorting the oscillator's capacitor
constexpr float bow = 0.06f;         // 5 V of saw against the transistor's 80 V Early voltage

/// @brief The saw at phase @p t, -1..1, bowed, not band-limited.
inline float sawShape(float t) { return 2.0f * (t + bow * t * (1.0f - t)) - 1.0f; }

inline float pulseAt(float t, float dt, float w)
{
    float p = t < w ? 1.0f : -1.0f;
    p += blep(t, dt);
    float tf = t - w;
    if (tf < 0.0f) tf += 1.0f;
    return p - blep(tf, dt);
}

/// What the sequencer's pages can go to past OFF, PITCH 1 and PITCH 2 (here as a -1): the panel's knobs.
const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> v{-1};
        for (int c = 0; c < Laika::sqKnobs; ++c)
            if (panelSpecs[c].positions == 0) v.push_back(c);
        return v;
    }();
    return list;
}

}  // namespace

int Laika::sqDestCount() { return 2 + static_cast<int>(destKnobs().size()); }
int Laika::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    const std::size_t k = static_cast<std::size_t>(d - 2);
    return k >= destKnobs().size() ? -1 : destKnobs()[k] < 0 ? -3 : destKnobs()[k];
}

const Laika::Spec& Laika::spec(int c)
{
    // the panel's, then the step sequencer's, named once
    struct Table {
        std::array<Spec, controlCount> specs{};
        std::array<std::string, controlCount> keys, names;
        Table()
        {
            for (int k = 0; k < sqKnobs; ++k) specs[static_cast<std::size_t>(k)] = panelSpecs[k];
            const auto at = [](int control) { return static_cast<float>(std::find(destKnobs().begin(), destKnobs().end(), control) - destKnobs().begin() + 2); };
            const float destDef[StepSeq::pages] = {1.0f, 2.0f, at(vcfFreq)};
            const float amountDef[StepSeq::pages] = {1.0f, 1.0f, 0.75f};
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

const char* Laika::positionName(int c, int p)
{
    const auto pick = [p](const char* x, const char* y) { return p > 0 ? y : x; };
    switch (c) {
    case v1Fm1Src: return pick("SINE", "SQR");
    case v2Fm1Src: return pick("SINE", "S/H MX");
    case v1Fm2Src: case v2Fm2Src: return pick("S/H", "ADSR");
    case v1PwmSrc: case v2PwmSrc: return pick("SINE", "ADSR");
    case v1Kbd: return pick("KYBD", "LO FRQ");
    case v2Sync: return pick("OFF", "SYNC");
    case octave: return p <= 0 ? "-2" : p == 1 ? "0" : "+2";
    case duo: return pick("MONO", "DUO");
    case shASrc: return pick("V1 SAW", "V1 SQR");
    case shBSrc: return pick("NOISE", "V2 SQR");
    case shTrig: return pick("LFO", "KYBD");
    case mixNoiseSrc: return pick("NOISE", "RING");
    case mix1Src: case mix2Src: return pick("SAW", "SQR");
    case colour: return pick("WHITE", "PINK");
    case vcfKbdSrc: return pick("KYBD", "S/H MX");
    case vcfModSrc: return pick("S/H", "LFO");
    case vcfEnvSrc: return pick("ADSR", "AR");
    case vcaSrc: return pick("AR", "ADSR");
    case arTrig: case adsrTrig: return pick("KYBD", "LFO");
    default:
        if (c >= sqDest && c < sqDest + StepSeq::pages) {
            const int d = sqDestControl(p);
            return d == -1 ? "OFF" : d == -2 ? "PITCH 1" : d == -3 ? "PITCH 2" : spec(d).name;
        }
        if (c >= sqKnobs) return StepSeq::positionName(c - sqKnobs, p);
        return "";
    }
}

float Laika::Ladder::process(float x, float g, float k)
{
    // Moore's ladder, in units of the pairs' range: each stage's pair saturates, sits a little
    // off-centre, and drives a capacitor 5 % from its neighbours'
    static constexpr float offset[4] = {0.05f, -0.03f, 0.04f, -0.05f};
    static constexpr float spread[4] = {1.03f, 0.97f, 1.04f, 0.965f};
    float in = softTanh(x - 1.15f * softTanh(k * s[3] / 1.15f));
    for (int i = 0; i < 4; ++i) {
        const std::size_t j = static_cast<std::size_t>(i);
        const float own = softTanh(s[j] + offset[j]) - offset[j];
        s[j] += std::min(0.95f, g * spread[j]) * (in - own);
        in = softTanh(s[j]);
    }
    return s[3];
}

Laika::Laika()
{
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
    seq.setSecondPitch(2);
}

void Laika::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    over = rate > 100000.0f ? 1 : rate > 50000.0f ? 2 : 4;
    decimator.prepare(rate, over);
    ladder = Ladder{};
    a = Vco{};
    b = Vco{};
    lastIn = hpIn = hpOut = dcIn = dcOut = adsrEnv = arEnv = 0.0f;
    adsrStage = arStage = idle;
    quiet = 1e9f;
}

float Laika::white()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(static_cast<std::int32_t>(seed)) * (1.0f / 2147483648.0f);
}

bool Laika::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    if (panic.exchange(false, std::memory_order_acq_rel)) { heldCount = 0; seq.keysUp(); }
    // the step sequencer: its switches and buttons, what its pages add to the knobs
    // the keys that go down and up in this block, first: recorded, it lets them have the voice
    keys.peek([this](const KeyQueue::Event& k) { seq.key(k.on, k.note); });
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], rate);
    const bool driving = powered && seq.driving();
    modOff.fill(0.0f);
    seq.addTo(modOff.data(), destKnobs());
    if (driving) heldCount = 0;
    bool trigger = false;
    KeyQueue::Event e;
    while (keys.pop(e)) {
        if (driving) {   // a key transposes it
            if (e.on) seq.keyShift(std::clamp(static_cast<int>(e.note) - 48, -36, 36));
            continue;
        }
        int w = 0;
        for (int i = 0; i < heldCount; ++i)
            if (held[static_cast<std::size_t>(i)] != e.note) held[static_cast<std::size_t>(w++)] = held[static_cast<std::size_t>(i)];
        heldCount = w;
        if (e.on && heldCount < static_cast<int>(held.size())) {
            held[static_cast<std::size_t>(heldCount++)] = e.note;
            trigger = true;   // as the Odyssey's: every new key starts the envelopes
        }
    }
    if (!powered) heldCount = 0;
    gate = driving ? seqGate : heldCount > 0;

    const auto k = [this](int c) { return clamp01(get(c) + modOff[static_cast<std::size_t>(c)]); };
    const auto sw = [this](int c) { return get(c) >= 0.5f; };
    if (gate && !driving) {
        // one voice: the last key; two: the lowest to VCO 1, the highest to VCO 2
        const auto last = held.begin() + heldCount;
        lowNote = highNote = held[static_cast<std::size_t>(heldCount - 1)];
        if (sw(duo)) {
            lowNote = *std::min_element(held.begin(), last);
            highNote = *std::max_element(held.begin(), last);
        }
        quiet = 0.0f;
    }
    // quiet: everything it could sound with has died away
    if (!driving) seqGate = false;
    const bool noisy = powered && get(Control::noise) >= 0.5f;
    if (!gate && !driving && !noisy && setNoise.silent() && (!powered || k(vcaGain) < 0.002f) && quiet > 0.5f && adsrEnv < 1e-4f && arEnv < 1e-4f) {
        seq.end();
        gateLed.store(false, std::memory_order_relaxed);
        return false;
    }

    const float transpose = 24.0f * static_cast<float>(std::clamp(static_cast<int>(std::lround(get(octave))), 0, 2) - 1) +
                            2.0f * std::clamp(midiBend.load(std::memory_order_relaxed), -1.0f, 1.0f);
    const float tune1 = 24.0f * (k(v1Coarse) * 2.0f - 1.0f) + 2.0f * (k(v1Fine) * 2.0f - 1.0f);
    const float tune2 = 24.0f * (k(v2Coarse) * 2.0f - 1.0f) + 2.0f * (k(v2Fine) * 2.0f - 1.0f);
    const auto taper = [&](int c, float semis) { const float v = k(c); return v * v * semis; };
    const float fm11 = taper(v1Fm1, 24.0f), fm12 = taper(v1Fm2, 48.0f), fm21 = taper(v2Fm1, 24.0f), fm22 = taper(v2Fm2, 48.0f);
    const bool fm11Sqr = sw(v1Fm1Src), fm12Env = sw(v1Fm2Src), fm21Mix = sw(v2Fm1Src), fm22Env = sw(v2Fm2Src);
    const float pw1 = 0.5f - 0.45f * k(v1Pw), pw2 = 0.5f - 0.45f * k(v2Pw), pwm1 = 0.45f * k(v1Pwm), pwm2 = 0.45f * k(v2Pwm);
    const bool pwm1Env = sw(v1PwmSrc), pwm2Env = sw(v2PwmSrc), low1 = sw(v1Kbd), sync = sw(v2Sync);
    const float lfoInc = lfoHz(k(lfoFreq)) / rate;
    const float gl = k(glide), lag = gl > 0.005f ? std::exp(-1.0f / (0.35f * gl * gl * rate)) : 0.0f;
    const float sA = k(shA), sB = k(shB);
    const bool sASqr = sw(shASrc), sBSqr = sw(shBSrc), shKbd = sw(shTrig);
    const float sl = k(shLag), shLagCoef = sl > 0.005f ? std::exp(-1.0f / (0.5f * sl * sl * rate)) : 0.0f;
    const float droop = std::exp(-1.0f / (8.0f * rate));
    const float mN = k(mixNoise), m1 = k(mix1), m2 = k(mix2);
    const bool ringOn = sw(mixNoiseSrc), sqr1 = sw(mix1Src), sqr2 = sw(mix2Src), pink = sw(colour);
    const float cutSemis = 12.0f * std::log2(cutoffHz(k(vcfFreq)) / 16.0f);
    const float fb = 4.6f * k(vcfRes), kbdAmt = k(vcfKbd), modAmt = taper(vcfMod, 60.0f), envAmt = 84.0f * k(vcfEnv);
    const bool kbdMix = sw(vcfKbdSrc), modLfo = sw(vcfModSrc), envAr = sw(vcfEnvSrc), vcaAdsr = sw(vcaSrc);
    const float hpA = std::exp(-2.0f * pi * (16.0f * std::pow(250.0f, k(hpfFreq))) / rate);
    const float gain0 = powered ? k(vcaGain) : 0.0f, gainEnv = k(vcaEnv);
    const auto charge = [this](float seconds) { return 1.0f - std::exp(-1.0f / (seconds * rate)); };
    // an attack aims a third past the top, and gets there in its time; a decay is to 1 %
    const float aRate = charge(attackSeconds(k(adsrA)) / 1.386f), dRate = charge(decaySeconds(k(adsrD)) / 4.6f), rRate = charge(decaySeconds(k(adsrR)) / 4.6f);
    const float arARate = charge(attackSeconds(k(arA)) / 1.386f), arRRate = charge(decaySeconds(k(arR)) / 4.6f);
    const float sustain = k(adsrS);
    const bool adsrLfo = sw(adsrTrig), arLfo = sw(arTrig);
    const float want = k(volume) * k(volume);
    const float osRate = rate * static_cast<float>(over), overInv = 1.0f / static_cast<float>(over);
    const auto start = [&] {
        if (!adsrLfo) adsrStage = attack;
        if (!arLfo) arStage = attack;
        if (shKbd) sampled = shMix;
    };
    if (trigger) start();
    const bool seq1 = driving && seq.drivesFirst(), seq2 = driving && seq.drivesSecond();

    // the drift: a slow wander of a few cents, each oscillator's its own
    const float block = static_cast<float>(frames) / rate, w = std::exp(-block / 20.0f), kick = 0.05f * std::sqrt(1.0f - w * w);
    a.drift = a.drift * w + kick * white() * 1.7f;
    b.drift = b.drift * w + kick * white() * 1.7f;

    for (unsigned int i = 0; i < frames; ++i) {
        // --- the step sequencer: its gate, and a page's pitch for each oscillator ------------------------
        const bool seqStart = seq.sample(i);
        if (driving) {
            gate = seqGate = seq.gate();
            if (seqStart && gate) start();
            if (gate) quiet = 0.0f;
        }

        // --- the LFO, what it triggers -----------------------------------------------------------------
        lfoPhase += lfoInc;
        bool tick = false;
        if (lfoPhase >= 1.0f) { lfoPhase -= 1.0f; tick = true; }
        const float lfoSqr = lfoPhase < 0.5f ? 1.0f : -1.0f;
        const float lx = lfoPhase < 0.5f ? 4.0f * lfoPhase - 1.0f : 3.0f - 4.0f * lfoPhase;   // a triangle, bent to a sine
        const float lfoSine = lx * (1.5f - 0.5f * lx * lx);
        const float noiseW = white();
        p0 = 0.99765f * p0 + noiseW * 0.0990460f;
        p1 = 0.96300f * p1 + noiseW * 0.2965164f;
        p2 = 0.57000f * p2 + noiseW * 1.0526913f;
        const float noise = pink ? 0.25f * (p0 + p1 + p2 + noiseW * 0.1848f) : noiseW;
        shMix = sA * (sASqr ? pulse1 : saw1) + sB * (sBSqr ? pulse2 : noiseW);
        if (tick && !shKbd) sampled = shMix;
        sampled *= droop;
        shOut = sampled + (shOut - sampled) * shLagCoef;

        // --- the envelopes ------------------------------------------------------------------------------
        // on the LFO they repeat while a key is held
        if (tick && gate) {
            if (adsrLfo) adsrStage = attack;
            if (arLfo) arStage = attack;
        }
        const bool arGate = gate && (!arLfo || lfoPhase < 0.5f), adsrGate = gate && (!adsrLfo || lfoPhase < 0.5f);
        if (!adsrGate) adsrStage = idle;
        if (!arGate) arStage = idle;
        if (adsrStage == attack) {
            adsrEnv += (1.333f - adsrEnv) * aRate;
            if (adsrEnv >= 1.0f) { adsrEnv = 1.0f; adsrStage = decay; }
        } else if (adsrStage == decay) adsrEnv += (sustain - adsrEnv) * dRate;
        else adsrEnv -= adsrEnv * rRate;
        if (arStage == attack) {
            arEnv += (1.333f - arEnv) * arARate;
            if (arEnv >= 1.0f) { arEnv = 1.0f; arStage = decay; }   // and holds
        } else if (arStage == idle) arEnv -= arEnv * arRRate;

        // --- the oscillators ---------------------------------------------------------------------------
        const float key1 = (seq1 ? 48.0f + seq.semis() : static_cast<float>(lowNote)) + transpose;
        const float key2 = (seq2 ? 48.0f + seq.semis2() : seq1 ? 48.0f + seq.semis() : static_cast<float>(highNote)) + transpose;
        a.semis = key1 + (a.semis - key1) * lag;
        b.semis = key2 + (b.semis - key2) * lag;
        const float base1 = low1 ? -33.0f : a.semis;   // LO FREQ: off the keys, around 1.2 Hz
        const float n1 = base1 + tune1 + a.drift + fm11 * (fm11Sqr ? lfoSqr : lfoSine) + fm12 * (fm12Env ? adsrEnv : shOut);
        const float n2 = b.semis + tune2 + b.drift + fm21 * (fm21Mix ? shMix : lfoSine) + fm22 * (fm22Env ? adsrEnv : shOut);
        const float h1 = 440.0f * std::exp2((std::min(n1, 140.0f) - 69.0f) / 12.0f), h2 = 440.0f * std::exp2((std::min(n2, 140.0f) - 69.0f) / 12.0f);
        const float d1 = std::min(0.4f, h1 / (1.0f + h1 * resetTime) / rate), d2 = std::min(0.4f, h2 / (1.0f + h2 * resetTime) / rate);
        a.phase += d1;
        bool wrapped = false;
        if (a.phase >= 1.0f) { a.phase -= 1.0f; wrapped = true; }
        b.phase += d2;
        if (b.phase >= 1.0f) b.phase -= 1.0f;
        const float width1 = std::clamp(pw1 - pwm1 * (pwm1Env ? adsrEnv : 0.5f + 0.5f * lfoSine), 0.04f, 0.5f);
        const float width2 = std::clamp(pw2 - pwm2 * (pwm2Env ? adsrEnv : 0.5f + 0.5f * lfoSine), 0.04f, 0.5f);
        saw1 = sawShape(a.phase) - blep(a.phase, d1);
        pulse1 = pulseAt(a.phase, d1, width1);
        float saw2, sqr2Now;
        if (sync && wrapped) {
            // VCO 1 shorts VCO 2's capacitor: its saw falls from wherever it was
            const float was = b.phase, t = a.phase / d1;
            b.phase = t * d2;
            const float fall = sawShape(was) + 1.0f;
            saw2 = sawShape(b.phase) + 0.5f * fall * (1.0f - t) * (1.0f - t);
            sqr2Now = was < width2 ? 1.0f : 1.0f - (1.0f - t) * (1.0f - t);
        } else {
            saw2 = sawShape(b.phase) - blep(b.phase, d2);
            sqr2Now = pulseAt(b.phase, d2, width2);
        }
        pulse2 = sqr2Now;
        const float ring = pulse1 * pulse2;   // the exclusive-or

        // --- the mixer, the filter ----------------------------------------------------------------------
        const float x = 0.75f * (mN * (ringOn ? ring : noise) + m1 * (sqr1 ? pulse1 : saw1) + m2 * (sqr2 ? pulse2 : saw2));
        const float cut = cutSemis + kbdAmt * (kbdMix ? 24.0f * shMix : a.semis - 48.0f) + modAmt * (modLfo ? lfoSine : shOut) +
                          envAmt * (envAr ? arEnv : adsrEnv);
        const float fc = std::min(16.0f * std::exp2(std::clamp(cut, 0.0f, 122.0f) / 12.0f), 0.3f * rate);
        const float g = 1.0f - std::exp(-2.0f * pi * fc / osRate);
        float y = 0.0f;
        for (int s = 0; s < over; ++s) {
            const float in = lastIn + (x - lastIn) * static_cast<float>(s + 1) * overInv;
            y = ladder.process(in, g, fb);
            if (over > 1) y = decimator.run(y);
        }
        lastIn = x;
        hpOut = hpA * (hpOut + y - hpIn);
        hpIn = y;

        // --- the VCA, the output ------------------------------------------------------------------------
        const float env = vcaAdsr ? adsrEnv : arEnv;
        const float vca = std::min(1.0f, gain0 + gainEnv * env);
        level += ((powered ? want : 0.0f) - level) * 0.002f;
        const float out = (softTanh(hpOut * 1.3f + 0.015f) * vca) * level * 0.9f;
        dcOut = 0.9987f * (dcOut + out - dcIn);
        dcIn = out;
        const float sounds = dcOut + noiseLevel * setNoise.run(noisy, rate);
        left[i] = sounds;
        right[i] = sounds;
        if (i + 1 == frames) lfoLed.store(0.5f + 0.5f * lfoSine, std::memory_order_relaxed);
    }
    if (!gate) quiet += block;
    gateLed.store(gate, std::memory_order_relaxed);
    seq.end();
    return true;
}
