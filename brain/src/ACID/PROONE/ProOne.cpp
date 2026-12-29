#include "ProOne.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

/// @file ProOne.cpp
/// @brief The Pro-One's controls, keys, arpeggiator and sequencers, played on the board (ProOne.hpp).

namespace {
inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

constexpr int keyC1 = 48;   ///< the Pro-One's C1, the sequencer's no-transpose key and OSC B's note with KYBD off
}  // namespace

namespace {
const ProOne::Spec panelSpecs[ProOne::sqKnobs] = {
        {"menv", "FIL ENV AMOUNT", 0, 0.0f},   {"menvr", "FIL ENV ROUTE", 2, 0.0f},
        {"mosc", "OSC B AMOUNT", 0, 0.0f},     {"moscr", "OSC B ROUTE", 2, 0.0f},
        {"mlfo", "LFO AMOUNT", 0, 0.08f},      {"mlfor", "LFO ROUTE", 2, 1.0f},
        {"dafreq", "TO OSC A FREQ", 3, 1.0f},  {"dapw", "TO OSC A PW", 3, 1.0f},
        {"dbfreq", "TO OSC B FREQ", 3, 1.0f},  {"dbpw", "TO OSC B PW", 3, 1.0f},
        {"dfilt", "TO FILTER", 3, 1.0f},
        {"afreq", "OSC A FREQUENCY", 0, 0.5f}, {"aoct", "OSC A OCTAVE", 4, 1.0f},
        {"asaw", "OSC A SAW", 2, 1.0f},        {"apulse", "OSC A PULSE", 2, 0.0f},
        {"apw", "OSC A PULSE WIDTH", 0, 0.62f}, {"async", "OSC A SYNC", 2, 0.0f},
        {"bfreq", "OSC B FREQUENCY", 0, 0.508f}, {"boct", "OSC B OCTAVE", 4, 1.0f},
        {"bsaw", "OSC B SAW", 2, 1.0f},        {"btri", "OSC B TRIANGLE", 2, 0.0f},
        {"bpulse", "OSC B PULSE", 2, 0.0f},    {"bpw", "OSC B PULSE WIDTH", 0, 0.62f},
        {"blo", "OSC B LO FREQ", 2, 0.0f},     {"bkbd", "OSC B KYBD", 2, 1.0f},
        {"lfreq", "LFO FREQUENCY", 0, 0.446f},  {"lsaw", "LFO SAW", 2, 0.0f},
        {"ltri", "LFO TRIANGLE", 2, 1.0f},     {"lpulse", "LFO PULSE", 2, 0.0f},
        {"seq", "SEQUENCER", 3, 1.0f},         {"rec", "RECORD / PLAY", 2, 0.0f},
        {"arp", "ARPEGGIATE", 3, 1.0f},        {"retrig", "RETRIG", 2, 0.0f},
        {"repeat", "REPEAT", 2, 0.0f},         {"drone", "DRONE", 2, 0.0f},
        {"mixa", "MIXER OSC A", 0, 0.75f},     {"mixb", "MIXER OSC B", 0, 0.6f},
        {"mixn", "MIXER NOISE", 0, 0.0f},      {"glide", "GLIDE RATE", 0, 0.0f},
        {"auto", "GLIDE AUTO", 2, 0.0f},
        {"cutoff", "CUTOFF", 0, 0.194f},        {"res", "RESONANCE", 0, 0.12f},
        {"fenv", "ENVELOPE AMOUNT", 0, 0.516f},  {"fkbd", "KEYBOARD AMOUNT", 0, 0.592f},
        {"fa", "FILTER ATTACK", 0, 0.0f},      {"fd", "FILTER DECAY", 0, 0.383f},
        {"fs", "FILTER SUSTAIN", 0, 0.3f},     {"fr", "FILTER RELEASE", 0, 0.268f},
        {"aa", "AMP ATTACK", 0, 0.0f},         {"ad", "AMP DECAY", 0, 0.383f},
        {"as", "AMP SUSTAIN", 0, 0.8f},        {"ar", "AMP RELEASE", 0, 0.229f},
        {"tune", "MASTER TUNE", 0, 0.5f},      {"volume", "VOLUME", 0, 0.517f},
        {"atri", "OSC A TRI MIX", 0, 0.0f},    {"noise", "NOISE COLOUR", 3, 0.0f},
        {"lfosrc", "LFO SOURCE", 3, 0.0f},     {"dres", "TO RESONANCE", 3, 1.0f},
        {"envinv", "FIL ENV INVERT", 2, 0.0f}, {"clock", "CLOCK", 2, 0.0f},
        {"wheel", "MOD WHEEL", 0, 0.0f},
};

/// What the pages can go to, past OFF and PITCH: the panel's knobs.
const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> v;
        for (int c = 0; c < ProOne::sqKnobs; ++c)
            if (panelSpecs[c].positions == 0) v.push_back(c);
        return v;
    }();
    return list;
}
}  // namespace

int ProOne::sqDestCount() { return 3 + static_cast<int>(destKnobs().size()); }   // the last: oscillator B's own pitch
int ProOne::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    if (d == sqDestCount() - 1) return -3;
    const std::size_t k = static_cast<std::size_t>(d - 2);
    return k < destKnobs().size() ? destKnobs()[k] : -1;
}
float ProOne::sqHz(float k) { return StepSeq::hz(k); }
double ProOne::sqBeats(float k) { return StepSeq::beats(k); }
const char* ProOne::sqDivisionName(float k) { return StepSeq::divisionName(k); }

const ProOne::Spec& ProOne::spec(int c)
{
    // the panel's as listed, then the step sequencer's, named here once
    struct Table {
        std::array<Spec, controlCount> specs{};
        std::array<std::string, controlCount> keys, names;
        Table()
        {
            for (int c = 0; c < sqKnobs; ++c) specs[static_cast<std::size_t>(c)] = panelSpecs[c];
            const auto put = [&](int c, std::string key, std::string name, int positions, float def) {
                const std::size_t i = static_cast<std::size_t>(c);
                keys[i] = std::move(key);
                names[i] = std::move(name);
                specs[i] = {keys[i].c_str(), names[i].c_str(), positions, def};
            };
            const int cutoffAt = static_cast<int>(std::find(destKnobs().begin(), destKnobs().end(), static_cast<int>(cutoff)) - destKnobs().begin()) + 2;
            const float destDef[sqPages] = {1.0f, static_cast<float>(cutoffAt), 0.0f};   // PITCH, CUTOFF, OFF
            const float amountDef[sqPages] = {1.0f, 0.69f, 0.75f};                      // +100 %, +38 % (as far as half of ten octaves), +50 %
            for (int o = 0; o < StepSeq::count; ++o) {
                std::string key, name;
                int positions = 0;
                float def = 0.0f;
                StepSeq::describe(o, key, name, positions, def, sqDestCount(), destDef, amountDef);
                put(sqKnobs + o, key, name, positions, def);
            }
        }
    };
    static const Table table;
    return table.specs[static_cast<std::size_t>(std::clamp(c, 0, controlCount - 1))];
}

const char* ProOne::positionName(int c, int position)
{
    switch (c) {
    case modEnvRoute: case modOscBRoute: case modLfoRoute: return position == 1 ? "WHEEL" : "DIRECT";
    case destAFreq: case destAPw: case destBFreq: case destBPw: case destFilter: case destRes: {
        static const char* n[3] = {"WH", "OFF", "DIR"};
        return n[std::clamp(position, 0, 2)];
    }
    case seqBank: { static const char* n[3] = {"SEQ 1", "OFF", "SEQ 2"}; return n[std::clamp(position, 0, 2)]; }
    case arpMode: { static const char* n[3] = {"UP", "OFF", "UP/DOWN"}; return n[std::clamp(position, 0, 2)]; }
    case noiseColour: { static const char* n[3] = {"WHITE", "PINK", "RED"}; return n[std::clamp(position, 0, 2)]; }
    case lfoSource: { static const char* n[3] = {"NORM", "INV", "S&H"}; return n[std::clamp(position, 0, 2)]; }
    case aSync: return position ? "SYNC" : "OFF";
    case bLoFreq: return position ? "LO FREQ" : "NORMAL";
    case bKybd: return position ? "KYBD" : "OFF";
    case glideAuto: return position ? "AUTO" : "NORMAL";
    case retrig: return position ? "RETRIG" : "NORMAL";
    case repeat: return position ? "REPEAT" : "NORMAL";
    case drone: return position ? "DRONE" : "OFF";
    case seqRecord: return position ? "RECORD" : "PLAY";
    case envInvert: return position ? "INV" : "NORM";
    case clockSync: return position ? "TEMPO" : "LFO";
    default:
        if (c >= sqKnobs) {   // the step sequencer's
            if (c >= sqDest && c < sqDest + sqPages) {
                const int d = sqDestControl(position);
                return d == -1 ? "OFF" : d == -2 ? "PITCH" : d == -3 ? "PITCH OSC B" : spec(d).name;
            }
            return StepSeq::positionName(c - sqKnobs, position);
        }
        return position ? "ON" : "OFF";
    }
}

// ---------------------------------------------------------------------------------------------
// settings made before the Pro-One was the board
// ---------------------------------------------------------------------------------------------

namespace {
/// @brief The knob where @p law (rising with it) gives @p want; an end where it cannot.
template <typename Law> float knobFor(float want, Law law)
{
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 24; ++i) {
        const float mid = 0.5f * (lo + hi);
        (law(mid) < want ? lo : hi) = mid;
    }
    return 0.5f * (lo + hi);
}
/// @brief The volts @p k of a source swinging @p volts puts on a bus by itself.
float busVolts(float k, float volts, bool wheel)
{
    const float g = 1.0f / (1.0f + k * (1.0f - k));
    return volts * (wheel ? 1.0f + 220.0f / 43.0f : 2.0f) / (2.0f + g) * g * k;
}
}  // namespace

void ProOne::convertOne(std::array<float, controlCount>& v)
{
    using p1::Board;
    const auto at = [&](int c) -> float& { return v[static_cast<std::size_t>(c)]; };
    const auto is = [&](int c, int position) { return std::lround(at(c)) == position; };
    // the envelopes: 2 ms .. 6 s for the attack's rise, and 2.3 time constants of the rest
    for (const int c : {fAttack, fDecay, fRelease, aAttack, aDecay, aRelease}) {
        const float seconds = 0.002f * std::pow(3000.0f, clamp01(at(c)));
        const bool attack = c == fAttack || c == aAttack, decay = c == fDecay || c == aDecay;
        at(c) = knobFor(seconds / (attack ? 1.466f : 2.3f), [&](float k) { return decay ? Board::decaySeconds(k) : Board::attackSeconds(k); });
    }
    at(lfoFreq) = knobFor(0.1f * std::pow(300.0f, clamp01(at(lfoFreq))), Board::lfoHz);
    // the oscillators: six semitones each way
    at(aFreq) = knobFor(at(aFreq) - 0.5f + Board::aOctaves(0.5f), Board::aOctaves);
    {
        const bool lo = is(bLoFreq, 1);
        // with KYBD off it plays MIDI 35 here, where it played 48
        const float want = at(bOctave) + at(bFreq) - 0.5f - (lo ? 6.0f : 0.0f) + (is(bKybd, 0) ? 13.0f / 12.0f : 0.0f) + Board::bOctaves(0.5f, false);
        float best = 1e9f, knob = 0.5f, octave = 1.0f;
        for (const int up : {0, 1, -1, 2, -2, 3, -3}) {   // the nearest OCTAVE that has it in the knob's reach
            const float o = at(bOctave) + static_cast<float>(up);
            if (o < 0.0f || o > 3.0f) continue;
            const float k = knobFor(want - o, [&](float x) { return Board::bOctaves(x, lo); });
            const float off = std::fabs(o + Board::bOctaves(k, lo) - want);
            if (off < best - 0.004f) best = off, knob = k, octave = o;
        }
        at(bFreq) = knob, at(bOctave) = octave;
    }
    const auto duty = [](float k) { return p1::pot(k, 5.0f, 100000.0f) / 5.0f; };
    at(aPw) = knobFor(at(aPw), duty);
    at(bPw) = knobFor(at(bPw), duty);
    // the modulation: three octaves of pitch and five of filter for a whole source, at an audio taper
    const auto goes = [&](int c, bool wheel) { return is(c, wheel ? 0 : 2); };
    const auto amount = [&](int c, int route, float volts) {
        const bool wheel = is(route, 1);
        const float k = clamp01(at(c));
        const float share = goes(destAFreq, wheel) || goes(destBFreq, wheel) ? 3.0f
                          : goes(destFilter, wheel)                          ? 5.0f / 2.85f
                          : goes(destAPw, wheel) || goes(destBPw, wheel)     ? 2.25f
                                                                             : 3.0f;
        if (k > 0.0f) at(c) = knobFor(k * k * share, [&](float x) { return busVolts(x, volts, wheel); });
    };
    amount(modEnvAmount, modEnvRoute, 5.0f);
    amount(modOscBAmount, modOscBRoute, 2.2f);
    amount(modLfoAmount, modLfoRoute, 2.3f);
    // the filter: 20 Hz .. 20 kHz at the C1 key, eight octaves of envelope, the keys followed at 7.5
    const float hz = 20.0f * std::exp2(10.0f * clamp01(at(cutoff)));
    if (at(filterKybd) > 0.0f) at(filterKybd) = knobFor(at(filterKybd) * 1.333f, Board::keyOctavesPerVolt);
    if (at(filterEnv) > 0.0f) at(filterEnv) = knobFor(at(filterEnv) * 8.0f / 5.0f, Board::envOctavesPerVolt);
    at(cutoff) = knobFor(hz / std::exp2(Board::keyOctavesPerVolt(at(filterKybd)) * 13.0f / 12.0f), Board::cutoffAt);
    if (at(resonance) > 0.0f) at(resonance) = knobFor(at(resonance) * 5.7f, Board::loopGain);
    if (const float g = at(glideRate); g > 0.002f)   // an octave in as long as it took to come nine tenths of the way
        at(glideRate) = knobFor(2.3f * (0.002f + g * g * 3.0f), [](float k) { return 1.0f / Board::glideVoltsPerSecond(k); });
    if (at(volume) > 0.0f) at(volume) = clamp01((at(volume) * at(volume) * 4.846f + 0.26f) / 5.1f);
}

void ProOne::convert(std::array<float, controlCount>& v)
{
    std::array<float, controlCount> now = v;
    convertOne(now);
    // the step sequencer's pages on a knob: as far as they reached before
    for (int pg = 0; pg < sqPages; ++pg) {
        const int c = sqDestControl(static_cast<int>(std::lround(v[static_cast<std::size_t>(sqDest + pg)])));
        if (c < 0) continue;
        const std::size_t knob = static_cast<std::size_t>(c), amount = static_cast<std::size_t>(sqAmount + pg);
        const float by = v[amount] * 2.0f - 1.0f;
        std::array<float, controlCount> far = v;
        far[knob] = clamp01(v[knob] + by);
        if (std::fabs(far[knob] - v[knob]) < 0.01f) continue;
        const float reach = far[knob] - v[knob];
        convertOne(far);
        now[amount] = clamp01(0.5f + 0.5f * (far[knob] - now[knob]) * by / reach);
    }
    v = now;
}

ProOne::ProOne()
{
    seq.setSecondPitch(sqDestCount() - 1);
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
    // the factory memory: a 20-note scale up in SEQ 1, down in SEQ 2
    static constexpr int scale[7] = {0, 2, 4, 5, 7, 9, 11};
    for (int i = 0; i < 20; ++i) {
        const int up = keyC1 - 12 + (i / 7) * 12 + scale[i % 7];
        mem[static_cast<std::size_t>(i)].store(up);
        mem[static_cast<std::size_t>(39 - i)].store(up);
    }
    len1.store(20);
    len2.store(20);
}

void ProOne::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    board.prepare(rate);
    fade = 0.0f;
}

void ProOne::push(Event e)
{
    const unsigned t = qTail.load(std::memory_order_relaxed);
    if (t - qHead.load(std::memory_order_acquire) >= queue.size()) return;   // full: dropped
    queue[t % queue.size()] = e;
    qTail.store(t + 1, std::memory_order_release);
}

void ProOne::noteOn(int note, int velocity)
{
    if (velocity <= 0) { noteOff(note); return; }
    push({1, static_cast<std::uint8_t>(std::clamp(note, 0, 127)), static_cast<std::uint8_t>(std::clamp(velocity, 1, 127))});
}

void ProOne::noteOff(int note) { push({0, static_cast<std::uint8_t>(std::clamp(note, 0, 127)), 0}); }
void ProOne::allNotesOff() { panic.store(true, std::memory_order_relaxed); }

void ProOne::memory(std::array<int, memorySize>& notes, int& seq1, int& seq2) const
{
    for (int i = 0; i < memorySize; ++i) notes[static_cast<std::size_t>(i)] = mem[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
    seq1 = len1.load(std::memory_order_relaxed);
    seq2 = len2.load(std::memory_order_relaxed);
}

void ProOne::setMemory(const std::array<int, memorySize>& notes, int seq1, int seq2)
{
    seq1 = std::clamp(seq1, 0, memorySize);
    seq2 = std::clamp(seq2, 0, memorySize - seq1);
    for (int i = 0; i < memorySize; ++i) mem[static_cast<std::size_t>(i)].store(std::clamp(notes[static_cast<std::size_t>(i)], rest, 127), std::memory_order_relaxed);
    len1.store(seq1, std::memory_order_relaxed);
    len2.store(seq2, std::memory_order_release);
}

void ProOne::record(int bank, int note)
{
    // the two banks as they are, the new note on the end of the one recording; the 41st note
    // of a full bank clears it, and a bank short of room takes it from the other one's end
    std::array<int, memorySize> s1{}, s2{};
    int l1 = len1.load(std::memory_order_relaxed), l2 = len2.load(std::memory_order_relaxed);
    for (int i = 0; i < l1; ++i) s1[static_cast<std::size_t>(i)] = mem[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
    for (int i = 0; i < l2; ++i) s2[static_cast<std::size_t>(i)] = mem[static_cast<std::size_t>(l1 + i)].load(std::memory_order_relaxed);
    std::array<int, memorySize>& mine = bank == 0 ? s1 : s2;
    int& lm = bank == 0 ? l1 : l2;
    int& lo = bank == 0 ? l2 : l1;
    if (lm == 0 && note == rest) return;   // a sequence cannot start with a rest
    if (lm >= memorySize) { lm = 0; lo = 0; }
    if (lm + lo >= memorySize && lo > 0) --lo;
    mine[static_cast<std::size_t>(lm++)] = note;
    for (int i = 0; i < l1; ++i) mem[static_cast<std::size_t>(i)].store(s1[static_cast<std::size_t>(i)], std::memory_order_relaxed);
    for (int i = 0; i < l2; ++i) mem[static_cast<std::size_t>(l1 + i)].store(s2[static_cast<std::size_t>(i)], std::memory_order_relaxed);
    len1.store(l1, std::memory_order_relaxed);
    len2.store(l2, std::memory_order_relaxed);
    memVersion.fetch_add(1, std::memory_order_release);
}

void ProOne::keyDown(int note)
{
    for (int i = 0; i < heldCount; ++i)
        if (held[static_cast<std::size_t>(i)] == note) return;
    if (heldCount < static_cast<int>(held.size())) held[static_cast<std::size_t>(heldCount++)] = note;
}

void ProOne::keyUp(int note)
{
    int w = 0;
    for (int i = 0; i < heldCount; ++i)
        if (held[static_cast<std::size_t>(i)] != note) held[static_cast<std::size_t>(w++)] = held[static_cast<std::size_t>(i)];
    heldCount = w;
}

/// @brief In the 8021's place: what the keys, the arpeggiator and the sequencers say, a sample at a time.
struct ProOne::Player final : p1::Keys {
    explicit Player(ProOne& one) : o(one) {}
    Now tick(bool lfoHigh) override
    {
        Now now;
        // --- the clock: the LFO's square, or the transport ---
        bool step;
        if (tempo) {
            o.clockPhase += clockStep;
            step = o.clockPhase >= 1.0;
            if (step) o.clockPhase -= 1.0;
            high = o.clockPhase < 0.5;
        } else {
            step = lfoHigh && !o.clockWas;
            high = lfoHigh;
        }
        o.clockWas = lfoHigh;
        if (arpOn && arpCount > 0 && !o.arpRunning) {   // the arpeggiator's first key starts the clock afresh, and sounds
            o.arpRunning = true;
            if (!tempo && !sqDriving) now.restart = o.clockWas = step = high = true;
        }
        if (step && !sqDriving) advance();   // the step sequencer playing the voice has it to itself
        if (o.seq.sample(at++) && sqDriving) retrigger = true;

        // --- the gate and the pitch ---
        float note = static_cast<float>(o.keyNote);
        if (sqDriving) {
            now.gate = o.seq.gate();
            if (sqFirst) note = sqNote;
        } else if (arpOn || seqPlay) {
            now.gate = o.stepGate && high;
            if (o.stepNote >= 0) note = static_cast<float>(o.stepNote);
        } else {
            now.gate = repeatOn ? high : o.keyGate;
        }
        now.gate = (now.gate || droneOn) && powered;
        now.trigger = now.gate && (retrigger || !o.gateWas);
        retrigger = false;
        o.gateWas = now.gate;
        now.a = volts(note);
        now.b = sqSecond ? volts(sqNote2) : now.a;
        return now;
    }
    void advance()
    {
        if (arpOn) {
            o.stepGate = arpCount > 0;
            if (arpCount == 0) return;
            if (arp == 0) o.arpIndex = (o.arpIndex + 1) % arpCount;
            else if (arpCount == 1) o.arpIndex = 0;
            else {
                o.arpIndex += o.arpDir;
                if (o.arpIndex >= arpCount) { o.arpIndex = arpCount - 2; o.arpDir = -1; }
                if (o.arpIndex < 0) { o.arpIndex = 1; o.arpDir = 1; }
            }
            o.arpIndex = std::clamp(o.arpIndex, 0, arpCount - 1);
            o.stepNote = arpNotes[o.arpIndex];
            retrigger = true;
        } else if (seqPlay) {
            o.stepGate = false;
            if (seqLen <= 0) return;
            o.seqIndex = (o.seqIndex + 1) % seqLen;
            const int n = o.mem[static_cast<std::size_t>(seqStart + o.seqIndex)].load(std::memory_order_relaxed);
            o.stepGate = n != rest;
            if (o.stepGate) { o.stepNote = std::clamp(n + o.transpose, 0, 127); retrigger = true; }
        } else if (repeatOn && !droneOn) {
            retrigger = true;
        }
    }
    static float volts(float note) { return (note - static_cast<float>(p1::Micro::midiOfCode0)) / 12.0f; }

    ProOne& o;
    bool powered = false, tempo = false, arpOn = false, seqPlay = false, repeatOn = false, droneOn = false, retrigger = false;
    bool sqDriving = false, sqFirst = false, sqSecond = false, high = false;
    int arp = 1, arpCount = 0, seqStart = 0, seqLen = 0;
    const int* arpNotes = nullptr;
    double clockStep = 0.0;
    float sqNote = 0.0f, sqNote2 = 0.0f;
    unsigned at = 0;
};

bool ProOne::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    if (!powered && fade < 1e-4f) {
        if (fade > 0.0f) board.hush();
        fade = 0.0f;
        gateLed.store(false, std::memory_order_relaxed);
        return false;
    }
    const auto sw = [this](int c) { return static_cast<int>(std::lround(get(c))); };

    // --- what the switches say this block --------------------------------------------------
    const int arp = sw(arpMode), bank = sw(seqBank);
    const bool recording = sw(seqRecord) == 1;
    const bool arpOn = arp != 1;
    const bool seqRec = !arpOn && bank != 1 && recording;
    const bool seqPlay = !arpOn && bank != 1 && !recording;
    const int bankIndex = bank == 0 ? 0 : 1;
    const bool retrigMode = sw(retrig) == 1;
    const bool repeatOn = sw(repeat) == 1, droneOn = sw(drone) == 1;

    // RECORD and its rests: back to RECORD soon after PLAY is a rest, else a new take
    if (seqRec && !wasRecording) {
        if (bank == lastBank && sinceToPlay < 1.0f && recordedThisTake > 0) record(bankIndex, rest);
        else {
            // a new take of this bank: it starts empty
            std::array<int, memorySize> notes{};
            int l1 = 0, l2 = 0;
            memory(notes, l1, l2);
            std::array<int, memorySize> moved{};
            int n = 0;
            if (bankIndex == 0) { for (int i = 0; i < l2; ++i) moved[static_cast<std::size_t>(n++)] = notes[static_cast<std::size_t>(l1 + i)]; setMemory(moved, 0, l2); }
            else { for (int i = 0; i < l1; ++i) moved[static_cast<std::size_t>(n++)] = notes[static_cast<std::size_t>(i)]; setMemory(moved, l1, 0); }
            memVersion.fetch_add(1, std::memory_order_release);
            recordedThisTake = 0;
        }
    }
    if (!seqRec && wasRecording) sinceToPlay = 0.0f;
    sinceToPlay += static_cast<float>(frames) / rate;
    wasRecording = seqRec;
    lastBank = bank;

    // the arpeggiator's latch: RECORD while it runs keeps the keys held then
    if (arpOn && recording && !latching) {
        latching = true;
        latchedCount = heldCount;
        for (int i = 0; i < heldCount; ++i) latched[static_cast<std::size_t>(i)] = held[static_cast<std::size_t>(i)];
    }
    if (!(arpOn && recording)) { latching = false; latchedCount = 0; }

    // --- the step sequencer: its switches and buttons, and what its pages add to the knobs -------
    // the keys that go down and up in this block, first: recorded, it lets them have the voice
    for (unsigned h = qHead.load(std::memory_order_relaxed); h != qTail.load(std::memory_order_acquire); ++h) seq.key(queue[h % queue.size()].on, queue[h % queue.size()].note);
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], rate);
    const bool sqDriving = seq.driving();
    modOff.fill(0.0f);
    seq.addTo(modOff.data(), destKnobs());
    const bool sqFirst = seq.drivesFirst(), sqSecond = seq.drivesSecond();
    const float sqNote = static_cast<float>(keyC1) + seq.semis(), sqNote2 = static_cast<float>(keyC1) + seq.semis2();

    // --- the keys ------------------------------------------------------------------------------
    if (panic.exchange(false, std::memory_order_relaxed)) { seq.keysUp(); heldCount = 0; keyGate = false; latchedCount = 0; }
    bool retrigger = false;
    for (unsigned h = qHead.load(std::memory_order_relaxed); h != qTail.load(std::memory_order_acquire); ++h) {
        const Event e = queue[h % queue.size()];
        qHead.store(h + 1, std::memory_order_release);
        const int note = e.note;
        if (e.on) {
            if (sqDriving) { seq.keyShift(std::clamp(note - keyC1, -36, 36)); continue; }   // a key transposes the step sequencer
            if (seqPlay) { transpose = std::clamp(note - keyC1, -36, 36); continue; }   // a key transposes the sequence
            keyDown(note);
            if (seqRec) { record(bankIndex, note); ++recordedThisTake; }
            if (arpOn) continue;
            if (retrigMode || heldCount == 1) retrigger = true;   // NORMAL: one trigger until all keys are up
            keyGate = true;
        } else {
            keyUp(note);
            if (heldCount == 0) keyGate = false;
        }
    }
    // the key that sounds: NORMAL the lowest held, RETRIG the last
    if (heldCount > 0 && !arpOn && !seqPlay) {
        int pick = held[static_cast<std::size_t>(heldCount - 1)];
        if (!retrigMode)
            for (int i = 0; i < heldCount; ++i) pick = std::min(pick, held[static_cast<std::size_t>(i)]);
        keyNote = pick;
    }
    // the arpeggiator's notes: the latched and the held, low to high, once each
    std::array<int, 32> arpNotes{};
    int arpCount = 0;
    if (arpOn) {
        const auto add = [&](int n) {
            for (int i = 0; i < arpCount; ++i) if (arpNotes[static_cast<std::size_t>(i)] == n) return;
            if (arpCount < static_cast<int>(arpNotes.size())) arpNotes[static_cast<std::size_t>(arpCount++)] = n;
        };
        for (int i = 0; i < latchedCount; ++i) add(latched[static_cast<std::size_t>(i)]);
        for (int i = 0; i < heldCount; ++i) add(held[static_cast<std::size_t>(i)]);
        std::sort(arpNotes.begin(), arpNotes.begin() + arpCount);
    } else {
        arpIndex = -1;
        arpDir = 1;
    }
    if (!seqPlay) { seqIndex = -1; transpose = seqRec ? transpose : 0; }
    const int seqStart = bankIndex == 0 ? 0 : len1.load(std::memory_order_relaxed);
    const int seqLen = bankIndex == 0 ? len1.load(std::memory_order_relaxed) : len2.load(std::memory_order_relaxed);

    // --- the panel (the knobs with what the step sequencer's pages add) ----------------------------
    const auto kn = [this](int c) { return clamp01(get(c) + modOff[static_cast<std::size_t>(c)]); };
    p1::Panel p;
    p.centred = p.rest = true;
    p.modEnv = kn(modEnvAmount), p.modOscB = kn(modOscBAmount), p.modLfo = kn(modLfoAmount);
    const auto route = [&](int c) { return sw(c) == 1 ? p1::Panel::wheel : p1::Panel::direct; };
    p.routeEnv = route(modEnvRoute), p.routeOscB = route(modOscBRoute), p.routeLfo = route(modLfoRoute);
    p.destAFreq = sw(destAFreq), p.destAPw = sw(destAPw), p.destBFreq = sw(destBFreq), p.destBPw = sw(destBPw);
    p.destFilter = sw(destFilter), p.destRes = sw(destRes);
    p.aFreq = kn(aFreq), p.aOctave = sw(aOctave), p.aSaw = sw(aSaw) == 1, p.aPulse = sw(aPulse) == 1;
    p.aPw = kn(aPw), p.aSync = sw(aSync) == 1, p.aTri = kn(aTriMix);
    p.bFreq = kn(bFreq), p.bOctave = sw(bOctave), p.bSaw = sw(bSaw) == 1, p.bTri = sw(bTri) == 1, p.bPulse = sw(bPulse) == 1;
    p.bPw = kn(bPw), p.bLoFreq = sw(bLoFreq) == 1, p.bKybd = sw(bKybd) == 1;
    p.lfoFreq = kn(lfoFreq), p.lfoSaw = sw(lfoSaw) == 1, p.lfoTri = sw(lfoTri) == 1, p.lfoPulse = sw(lfoPulse) == 1;
    p.lfoSource = sw(lfoSource), p.noise = sw(noiseColour);
    p.mixA = kn(mixA), p.mixB = kn(mixB), p.mixNoise = kn(mixNoise);
    p.glide = kn(glideRate), p.glideAuto = sw(glideAuto) == 1;
    p.cutoff = kn(cutoff), p.resonance = kn(resonance), p.filterEnv = kn(filterEnv), p.filterKybd = kn(filterKybd);
    p.envInvert = sw(envInvert) == 1;
    p.fAttack = kn(fAttack), p.fDecay = kn(fDecay), p.fSustain = kn(fSustain), p.fRelease = kn(fRelease);
    p.aAttack = kn(aAttack), p.aDecay = kn(aDecay), p.aSustain = kn(aSustain), p.aRelease = kn(aRelease);
    p.masterTune = kn(masterTune), p.volume = kn(volume);
    p.pitchWheel = bend.load(std::memory_order_relaxed), p.modWheel = kn(modWheel);
    board.set(p);

    // --- the board plays, asking Player for the keys sample by sample ---------------------------------
    Player player(*this);
    player.powered = powered;
    player.tempo = sw(clockSync) == 1 && transportRunning.load(std::memory_order_relaxed);
    player.clockStep = static_cast<double>(transportTempo.load(std::memory_order_relaxed)) / 60.0 * 4.0 / static_cast<double>(rate);
    player.arp = arp, player.arpOn = arpOn, player.arpNotes = arpNotes.data(), player.arpCount = arpCount;
    player.seqPlay = seqPlay, player.seqStart = seqStart, player.seqLen = seqLen;
    player.repeatOn = repeatOn, player.droneOn = droneOn, player.retrigger = retrigger;
    player.sqDriving = sqDriving, player.sqFirst = sqFirst, player.sqSecond = sqSecond, player.sqNote = sqNote, player.sqNote2 = sqNote2;
    if (!arpOn || arpCount == 0) arpRunning = false;
    board.process(nullptr, left, frames, &player);
    for (unsigned int i = 0; i < frames; ++i) {
        fade += ((powered ? 1.0f : 0.0f) - fade) * 0.002f;
        left[i] = right[i] = std::clamp(left[i] * fade * outGain, -1.0f, 1.0f);
    }
    gateLed.store(gateWas, std::memory_order_relaxed);
    noteLed.store(static_cast<int>(std::lround(board.noteNow())), std::memory_order_relaxed);
    stepLed.store(arpOn ? arpIndex : (seqPlay ? seqIndex : -1), std::memory_order_relaxed);
    seq.end();
    lfoLed.store(std::fabs(board.lfoNow() - 0.5f) * 2.0f, std::memory_order_relaxed);
    return true;
}
