#include "Mc202.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

/// @file Mc202.cpp
/// @brief The MC-202's synth and its two-channel sequencer (Mc202.hpp).

namespace {
inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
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
}  // namespace

const Mc202::Spec& Mc202::spec(int c)
{
    static const Spec specs[controlCount] = {
        {"lforate", "LFO RATE", 0, 0.45f},     {"lfodelay", "LFO DELAY", 0, 0.0f},
        {"vcomod", "VCO MOD", 0, 0.0f},        {"range", "VCO RANGE", 4, 2.0f},   // 2' 4' 8' 16': 8'
        {"pw", "PULSE WIDTH", 0, 0.0f},        {"pwsrc", "PWM SOURCE", 3, 1.0f},  // LFO MAN ENV: MAN
        {"pulse", "PULSE LEVEL", 0, 0.0f},     {"saw", "SAW LEVEL", 0, 0.8f},
        {"sub", "SUB OSC LEVEL", 0, 0.0f},     {"submode", "SUB OSC", 3, 0.0f},
        {"freq", "VCF FREQ", 0, 0.45f},        {"res", "VCF RES", 0, 0.35f},
        {"env", "VCF ENV", 0, 0.55f},          {"mod", "VCF MOD", 0, 0.0f},
        {"kybd", "VCF KYBD", 0, 0.5f},         {"vca", "VCA", 2, 0.0f},           // ENV GATE
        {"a", "ENV A", 0, 0.0f},               {"d", "ENV D", 0, 0.35f},
        {"s", "ENV S", 0, 0.2f},               {"r", "ENV R", 0, 0.2f},
        {"tune", "TUNE", 0, 0.5f},             {"porta", "PORTAMENTO", 0, 0.25f},
        {"tempo", "TEMPO", 0, 0.31f},          {"accent", "ACCENT", 0, 0.6f},
        {"volume", "VOLUME", 0, 0.7f},         {"accmode", "ACCENT ON", 2, 0.0f}, // VCA, VCF+VCA
        {"cycle", "CYCLE", 2, 1.0f},           {"sync", "SYNC", 2, 1.0f},         // its own, the transport
        {"swap", "CHANNEL", 2, 0.0f},          // CH-1 the synth (CH-2 MIDI), or swapped
    };
    return specs[std::clamp(c, 0, controlCount - 1)];
}

const char* Mc202::positionName(int c, int p)
{
    switch (c) {
    case vcoRange: { static const char* n[4] = {"2'", "4'", "8'", "16'"}; return n[std::clamp(p, 0, 3)]; }
    case pwSource: { static const char* n[3] = {"LFO", "MAN", "ENV"}; return n[std::clamp(p, 0, 2)]; }
    case subMode: { static const char* n[3] = {"1 OCT", "2 OCT", "2 OCT PW"}; return n[std::clamp(p, 0, 2)]; }
    case vcaMode: return p ? "GATE" : "ENV";
    case accentMode: return p ? "VCF+VCA" : "VCA";
    case cycle: return p ? "CYCLE" : "ONCE";
    case sync: return p ? "TRANSPORT" : "OWN";
    case swap: return p ? "CH-2" : "CH-1";
    default: return "";
    }
}

float Mc202::attackSeconds(float k) { return 0.002f * std::pow(750.0f, clamp01(k)); }     // 2 ms .. 1.5 s
float Mc202::decaySeconds(float k) { return 0.002f * std::pow(2500.0f, clamp01(k)); }     // 2 ms .. 5 s
float Mc202::releaseSeconds(float k) { return 0.001f * std::pow(5000.0f, clamp01(k)); }   // 1 ms .. 5 s
float Mc202::lfoHz(float k) { return 0.1f * std::pow(300.0f, clamp01(k)); }               // 0.1 .. 30 Hz

Mc202::Mc202()
{
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
    factory();
}

void Mc202::factory()
{
    // as the unit plays its sample tape
    static constexpr std::uint8_t line[16] = {36, 36, 48, 36, 39, 36, 46, 36, 36, 43, 36, 48, 41, 36, 46, 39};
    edit(0, [](Channel& c) {
        for (int i = 0; i < 16; ++i) {
            Note& n = c.notes[static_cast<std::size_t>(i)];
            n.pitch = line[i];
            n.step = 12;
            n.gate = (i % 4 == 3) ? 12 : 6;
            n.flags = (i % 4 == 0 ? accentFlag : 0) | (i == 7 || i == 14 ? portaFlag : 0);
        }
        c.count = 16;
    });
    edit(1, [](Channel& c) { c.count = 0; });
}

void Mc202::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    ladder.fill(0.0f);
    ladderOut = 0.0f;
    env = 0.0f;
    stage = idle;
}

std::string Mc202::capture() const
{
    std::string out;
    char buf[48];
    for (int ch = 0; ch < 2; ++ch) {
        const Channel& c = seq[static_cast<std::size_t>(ch)];
        std::string line = "mc202 " + std::to_string(ch);
        for (int i = 0; i < c.count; ++i) {
            const Note& n = c.notes[static_cast<std::size_t>(i)];
            std::snprintf(buf, sizeof buf, " %d.%d.%d.%d", n.pitch, n.step, n.gate, n.flags);
            line += buf;
        }
        out += line + "\n";
    }
    return out;
}

bool Mc202::apply(const std::string& line)
{
    if (line.rfind("mc202 ", 0) != 0) return false;
    std::istringstream in(line.substr(6));
    int ch = 0;
    if (!(in >> ch) || ch < 0 || ch > 1) return true;
    edit(ch, [&](Channel& c) {
        c.count = 0;
        std::string tok;
        while (in >> tok && c.count < maxNotes) {
            int p = 60, s = 24, g = 12, f = 0;
            if (std::sscanf(tok.c_str(), "%d.%d.%d.%d", &p, &s, &g, &f) < 3) continue;
            Note& n = c.notes[static_cast<std::size_t>(c.count++)];
            n.pitch = static_cast<std::uint8_t>(std::clamp(p, 0, 127));
            n.step = static_cast<std::uint16_t>(std::clamp(s, 1, 192 * 4));
            n.gate = static_cast<std::uint16_t>(std::clamp(g, 0, 192 * 4));
            n.flags = static_cast<std::uint8_t>(f & 3);
        }
    });
    return true;
}

void Mc202::clearAll()
{
    for (int ch = 0; ch < 2; ++ch) edit(ch, [](Channel& c) { c.count = 0; });
}

void Mc202::noteOn(int note, int velocity)
{
    if (velocity <= 0) { noteOff(note); return; }
    const unsigned t = keyTail.load(std::memory_order_relaxed);
    if (t - keyHead.load(std::memory_order_acquire) >= keys.size()) return;
    keys[t % keys.size()] = {1, static_cast<std::uint8_t>(std::clamp(note, 0, 127)), static_cast<std::uint8_t>(std::clamp(velocity, 1, 127))};
    keyTail.store(t + 1, std::memory_order_release);
}

void Mc202::noteOff(int note)
{
    const unsigned t = keyTail.load(std::memory_order_relaxed);
    if (t - keyHead.load(std::memory_order_acquire) >= keys.size()) return;
    keys[t % keys.size()] = {0, static_cast<std::uint8_t>(std::clamp(note, 0, 127)), 0};
    keyTail.store(t + 1, std::memory_order_release);
}

void Mc202::pushOut(OutEvent e)
{
    const unsigned t = outTail.load(std::memory_order_relaxed);
    if (t - outHead.load(std::memory_order_acquire) >= out.size()) return;
    out[t % out.size()] = e;
    outTail.store(t + 1, std::memory_order_release);
}

bool Mc202::popOut(OutEvent& e)
{
    const unsigned h = outHead.load(std::memory_order_relaxed);
    if (h == outTail.load(std::memory_order_acquire)) return false;
    e = out[h % out.size()];
    outHead.store(h + 1, std::memory_order_release);
    return true;
}

void Mc202::startNote(int note, bool accented, bool porta, bool legato)
{
    target = static_cast<float>(note);
    glide = porta;
    if (!porta) pitch = target;
    accentNow = accented;
    if (!legato) {   // a new gate: the envelope from where it is, the LFO's delay from the start
        stage = attackStage;
        lfoFade = 0.0f;
    }
    gate = true;
}

bool Mc202::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    if (!powered && stage == idle) {
        gateLed.store(false, std::memory_order_relaxed);
        return false;
    }
    // the sequence, when the screen changed it (a sequence lock: never a half-written one)
    {
        const unsigned v1 = seqVersion.load(std::memory_order_acquire);
        if (v1 != seenVersion && (v1 & 1u) == 0) {
            const std::array<Channel, 2> copy = seq;
            if (seqVersion.load(std::memory_order_acquire) == v1) {
                playing = copy;
                seenVersion = v1;
            }
        }
    }
    const auto sw = [this](int c) { return static_cast<int>(std::lround(get(c))); };

    // the live keys: the last held plays; a key over another glides when PORTAMENTO is up
    for (unsigned h = keyHead.load(std::memory_order_relaxed); h != keyTail.load(std::memory_order_acquire); ++h) {
        const KeyEvent e = keys[h % keys.size()];
        keyHead.store(h + 1, std::memory_order_release);
        if (e.on) {
            const bool legato = heldCount > 0;
            if (heldCount < static_cast<int>(held.size())) held[static_cast<std::size_t>(heldCount++)] = e.note;
            startNote(e.note, false, legato && get(portamento) > 0.01f, legato);
        } else {
            int w = 0;
            for (int i = 0; i < heldCount; ++i)
                if (held[static_cast<std::size_t>(i)] != e.note) held[static_cast<std::size_t>(w++)] = held[static_cast<std::size_t>(i)];
            heldCount = w;
            if (heldCount > 0) startNote(held[static_cast<std::size_t>(heldCount - 1)], false, get(portamento) > 0.01f, true);
            else gate = false;
        }
    }

    // the clock: with the transport, or its own TEMPO and START / STOP
    const bool synced = sw(sync) == 1;
    const bool play = powered && (synced ? transportRunning.load(std::memory_order_relaxed) : running.load(std::memory_order_relaxed));
    const float bpm = synced ? transportTempo.load(std::memory_order_relaxed) : tempoBpm(get(tempo));
    const double perSample = static_cast<double>(bpm) / 60.0 * 48.0 / static_cast<double>(rate);   // 48ths a sample
    if (play && !wasPlaying) {   // from the top
        index = {-1, -1};
        inNote = {0.0, 0.0};
        gateOpen = {false, false};
    }
    if (!play && wasPlaying) {   // stopped: what sounds lets go
        if (gateOpen[sw(swap) == 1 ? 1 : 0]) gate = false;
        gateOpen = {false, false};
        if (outNote >= 0) { pushOut({frameAt, static_cast<std::uint8_t>(outNote), 0}); outNote = -1; }
    }
    wasPlaying = play;
    const int synthCh = sw(swap) == 1 ? 1 : 0;
    const bool loop = sw(cycle) == 1;

    // the voice's settings
    const float lfoRateHz = lfoHz(get(lfoRate));
    const float lfoDelaySec = get(lfoDelay);
    const float aCoef = 1.0f - std::exp(-1.6f / (attackSeconds(get(envA)) * rate));
    const float dCoef = 1.0f - std::exp(-2.3f / (decaySeconds(get(envD)) * rate));
    const float rCoef = 1.0f - std::exp(-2.3f / (releaseSeconds(get(envR)) * rate));
    const float sus = get(envS);
    static constexpr float rangeOct[4] = {2.0f, 1.0f, 0.0f, -1.0f};   // 2' 4' 8' 16'
    const float rangeSemis = rangeOct[std::clamp(sw(vcoRange), 0, 3)] * 12.0f + (get(tune) - 0.5f) * 2.0f;   // TUNE +-100 cents
    const float modDepth = get(vcoMod) * get(vcoMod) * 12.0f;   // up to an octave of vibrato
    const int pwSrc = sw(pwSource);
    const float pwK = get(pulseWidth);
    const float lvPulse = get(mixPulse), lvSaw = get(mixSaw), lvSub = get(mixSub);
    const int sub = sw(subMode);
    const float cutBase = get(vcfFreq) * 130.0f;   // 10 Hz .. 20 kHz, in semitones above 10 Hz
    const float envSemis = get(vcfEnv) * 96.0f;
    const float lfoCut = get(vcfMod) * get(vcfMod) * 48.0f;
    const float kybd = get(vcfKybd);
    const float k = get(vcfRes) * 4.4f;
    const bool gateVca = sw(vcaMode) == 1;
    const float accentAmt = get(accent);
    const bool accentVcf = sw(accentMode) == 1;
    const float porta = get(portamento);
    const float glideCoef = porta > 0.002f ? std::exp(-1.0f / ((0.002f + porta * porta * 2.0f) * 0.33f * rate)) : 0.0f;   // 0 - 2 s to get there
    const float vol = get(volume);
    const float level = powered ? vol * vol : 0.0f;

    for (unsigned int i = 0; i < frames; ++i) {
        // --- the sequencer: each channel's notes, one after the other ----------------------------
        if (play)
            for (int ch = 0; ch < 2; ++ch) {
                const Channel& c = playing[static_cast<std::size_t>(ch)];
                if (c.count == 0) continue;
                double& t = inNote[static_cast<std::size_t>(ch)];
                int& idx = index[static_cast<std::size_t>(ch)];
                const bool first = idx < 0;
                if (!first) t += perSample;
                const Note* now = idx >= 0 && idx < c.count ? &c.notes[static_cast<std::size_t>(idx)] : nullptr;
                if (first || (now && t >= now->step)) {   // the next note
                    if (!first) t -= now->step;
                    const int prev = idx;
                    idx = idx + 1;
                    if (idx >= c.count) {
                        if (!loop) { idx = c.count; if (gateOpen[static_cast<std::size_t>(ch)]) { if (ch == synthCh) gate = false; gateOpen[static_cast<std::size_t>(ch)] = false; } continue; }
                        idx = 0;
                    }
                    const Note& n = c.notes[static_cast<std::size_t>(idx)];
                    const Note* p = prev >= 0 && prev < c.count ? &c.notes[static_cast<std::size_t>(prev)] : nullptr;
                    const bool tied = p && p->gate >= p->step && gateOpen[static_cast<std::size_t>(ch)];
                    if (n.gate > 0) {
                        const bool porta = (n.flags & portaFlag) != 0;
                        if (ch == synthCh) {
                            startNote(n.pitch, (n.flags & accentFlag) != 0, porta, tied);
                        } else {
                            if (outNote >= 0 && !tied) pushOut({frameAt + i, static_cast<std::uint8_t>(outNote), 0});
                            if (!tied || outNote != n.pitch) {
                                if (outNote >= 0 && tied) pushOut({frameAt + i, static_cast<std::uint8_t>(outNote), 0});
                                pushOut({frameAt + i, n.pitch, static_cast<std::uint8_t>((n.flags & accentFlag) ? 127 : 96)});
                            }
                            outNote = n.pitch;
                        }
                        gateOpen[static_cast<std::size_t>(ch)] = true;
                    } else if (gateOpen[static_cast<std::size_t>(ch)]) {   // a rest
                        if (ch == synthCh) gate = false;
                        else if (outNote >= 0) { pushOut({frameAt + i, static_cast<std::uint8_t>(outNote), 0}); outNote = -1; }
                        gateOpen[static_cast<std::size_t>(ch)] = false;
                    }
                    playIndexShown[static_cast<std::size_t>(ch)].store(idx, std::memory_order_relaxed);
                } else if (now && gateOpen[static_cast<std::size_t>(ch)] && now->gate < now->step && t >= now->gate) {
                    // the gate time over: let go (a TIE holds into the next)
                    if (ch == synthCh) gate = false;
                    else if (outNote >= 0) { pushOut({frameAt + i, static_cast<std::uint8_t>(outNote), 0}); outNote = -1; }
                    gateOpen[static_cast<std::size_t>(ch)] = false;
                }
            }

        // --- the envelope ------------------------------------------------------------------------
        if (gate != gateWas) {
            if (!gate && stage != idle) stage = releaseStage;
            if (gate && stage == idle) stage = attackStage;
            gateWas = gate;
        }
        switch (stage) {
        case attackStage: env += (1.25f - env) * aCoef; if (env >= 1.0f) { env = 1.0f; stage = decayStage; } break;
        case decayStage: env += (sus - env) * dCoef; if (std::fabs(env - sus) < 1e-4f) stage = sustainStage; break;
        case sustainStage: env += (sus - env) * dCoef; break;
        case releaseStage: env -= env * rCoef; if (env < 1e-5f) { env = 0.0f; stage = idle; } break;
        case idle: break;
        }

        // --- the LFO: a triangle, faded in over DELAY after a gate -----------------------------
        lfoPhase += lfoRateHz / rate;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        const float lp = static_cast<float>(lfoPhase);
        const float tri = lp < 0.5f ? 4.0f * lp - 1.0f : 3.0f - 4.0f * lp;
        if (gate) lfoFade = std::min(1.0f, lfoFade + (lfoDelaySec > 0.005f ? 1.0f / (lfoDelaySec * rate) : 1.0f));
        const float lfo = tri * lfoFade;

        // --- the VCO and the sub ----------------------------------------------------------------
        if (glide) pitch = target + (pitch - target) * glideCoef;
        else pitch = target;
        const float note = pitch + rangeSemis + lfo * modDepth;
        const float inc = std::min(0.45f, 440.0f * std::exp2((note - 69.0f) / 12.0f) / rate);
        phase += inc;
        bool wrap = false;
        if (phase >= 1.0) { phase -= 1.0; wrap = true; }
        const float t = static_cast<float>(phase);
        // PULSE WIDTH: 50 % down to the minimum, by hand, by the LFO or by the envelope
        const float pwAmt = pwSrc == 1 ? pwK : pwSrc == 0 ? pwK * (0.5f + 0.5f * lfo) : pwK * env;
        const float width = 0.5f - 0.45f * clamp01(pwAmt);
        const float saw = 2.0f * t - 1.0f - blep(t, inc);
        const float pul = pulse(t, inc, width);
        // the sub: a divider off the VCO, 1 or 2 octaves down, a square or (2 down) a narrow pulse
        // (its phase from the VCO's - the cycles counted - so its edges land between samples where they fall)
        const int div = sub == 0 ? 2 : 4;
        if (wrap) subPhase = std::fmod(subPhase + 1.0, 4.0);   // the VCO's cycles, counted
        const float sp = static_cast<float>(std::fmod(subPhase, static_cast<double>(div)) + phase) / static_cast<float>(div);
        const float subInc = inc / static_cast<float>(div);
        const float subOut = sub == 2 ? pulse(sp, subInc, 0.25f) : pulse(sp, subInc, 0.5f);
        const float mix = 0.4f * (lvPulse * pul + lvSaw * saw + lvSub * subOut);

        // --- the VCF: four poles, its feedback saturated; ENV, MOD, KYBD and the accent ---------
        const float acc = accentNow ? accentAmt : 0.0f;
        const float cutNote = cutBase + envSemis * env * (1.0f + (accentVcf ? acc * 0.6f : 0.0f)) + lfo * lfoCut + kybd * (pitch - 60.0f);
        const float hz = std::clamp(10.0f * std::exp2(cutNote / 12.0f), 10.0f, rate * 0.45f);
        const float gw = std::tan(3.14159265f * hz / rate);
        const float G = gw / (1.0f + gw);
        float y = std::tanh(mix * 1.3f) - std::tanh(ladderOut * k);
        for (float& z : ladder) {
            const float v = (y - z) * G;
            const float o = v + z;
            z = o + v;
            y = o;
        }
        ladderOut = y;

        // --- the VCA: the envelope or the gate, the accent louder -------------------------------
        const float amp = (gateVca ? (gate ? 1.0f : 0.0f) : env) * (1.0f + acc * 0.8f);
        levelSmooth += (level - levelSmooth) * 0.002f;
        const float s = y * (1.0f + k * 0.1f) * amp * levelSmooth * 1.2f;
        const float dc = s - dcIn + 0.9987f * dcOut;
        dcIn = s;
        dcOut = dc;
        const float o = std::tanh(dc);
        left[i] = o;
        right[i] = o;
    }
    frameAt += frames;
    gateLed.store(gate, std::memory_order_relaxed);
    lfoLed.store(static_cast<float>(std::fabs(lfoPhase - 0.5) * 2.0), std::memory_order_relaxed);
    return true;
}
