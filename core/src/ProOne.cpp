#include "ProOne.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {
constexpr float twoPi = 6.28318530718f;

/// @brief PolyBLEP: the step's correction near a discontinuity, @p t the phase, @p dt the step.
inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

constexpr int keyC1 = 48;   ///< the Pro-One's C1, the sequencer's no-transpose key and OSC B's note with KYBD off
}  // namespace

namespace {
const ProOne::Spec panelSpecs[ProOne::sqKnobs] = {
        {"menv", "FIL ENV AMOUNT", 0, 0.0f},   {"menvr", "FIL ENV ROUTE", 2, 0.0f},
        {"mosc", "OSC B AMOUNT", 0, 0.0f},     {"moscr", "OSC B ROUTE", 2, 0.0f},
        {"mlfo", "LFO AMOUNT", 0, 0.35f},      {"mlfor", "LFO ROUTE", 2, 1.0f},
        {"dafreq", "TO OSC A FREQ", 3, 1.0f},  {"dapw", "TO OSC A PW", 3, 1.0f},
        {"dbfreq", "TO OSC B FREQ", 3, 1.0f},  {"dbpw", "TO OSC B PW", 3, 1.0f},
        {"dfilt", "TO FILTER", 3, 1.0f},
        {"afreq", "OSC A FREQUENCY", 0, 0.5f}, {"aoct", "OSC A OCTAVE", 4, 1.0f},
        {"asaw", "OSC A SAW", 2, 1.0f},        {"apulse", "OSC A PULSE", 2, 0.0f},
        {"apw", "OSC A PULSE WIDTH", 0, 0.5f}, {"async", "OSC A SYNC", 2, 0.0f},
        {"bfreq", "OSC B FREQUENCY", 0, 0.51f}, {"boct", "OSC B OCTAVE", 4, 1.0f},
        {"bsaw", "OSC B SAW", 2, 1.0f},        {"btri", "OSC B TRIANGLE", 2, 0.0f},
        {"bpulse", "OSC B PULSE", 2, 0.0f},    {"bpw", "OSC B PULSE WIDTH", 0, 0.5f},
        {"blo", "OSC B LO FREQ", 2, 0.0f},     {"bkbd", "OSC B KYBD", 2, 1.0f},
        {"lfreq", "LFO FREQUENCY", 0, 0.45f},  {"lsaw", "LFO SAW", 2, 0.0f},
        {"ltri", "LFO TRIANGLE", 2, 1.0f},     {"lpulse", "LFO PULSE", 2, 0.0f},
        {"seq", "SEQUENCER", 3, 1.0f},         {"rec", "RECORD / PLAY", 2, 0.0f},
        {"arp", "ARPEGGIATE", 3, 1.0f},        {"retrig", "RETRIG", 2, 0.0f},
        {"repeat", "REPEAT", 2, 0.0f},         {"drone", "DRONE", 2, 0.0f},
        {"mixa", "MIXER OSC A", 0, 0.75f},     {"mixb", "MIXER OSC B", 0, 0.6f},
        {"mixn", "MIXER NOISE", 0, 0.0f},      {"glide", "GLIDE RATE", 0, 0.0f},
        {"auto", "GLIDE AUTO", 2, 0.0f},
        {"cutoff", "CUTOFF", 0, 0.42f},        {"res", "RESONANCE", 0, 0.2f},
        {"fenv", "ENVELOPE AMOUNT", 0, 0.5f},  {"fkbd", "KEYBOARD AMOUNT", 0, 0.5f},
        {"fa", "FILTER ATTACK", 0, 0.0f},      {"fd", "FILTER DECAY", 0, 0.45f},
        {"fs", "FILTER SUSTAIN", 0, 0.3f},     {"fr", "FILTER RELEASE", 0, 0.35f},
        {"aa", "AMP ATTACK", 0, 0.0f},         {"ad", "AMP DECAY", 0, 0.45f},
        {"as", "AMP SUSTAIN", 0, 0.8f},        {"ar", "AMP RELEASE", 0, 0.3f},
        {"tune", "MASTER TUNE", 0, 0.5f},      {"volume", "VOLUME", 0, 0.7f},
        {"atri", "OSC A TRI MIX", 0, 0.0f},    {"noise", "NOISE COLOUR", 3, 0.0f},
        {"lfosrc", "LFO SOURCE", 3, 0.0f},     {"dres", "TO RESONANCE", 3, 1.0f},
        {"envinv", "FIL ENV INVERT", 2, 0.0f}, {"clock", "CLOCK", 2, 0.0f},
        {"wheel", "MOD WHEEL", 0, 0.0f},
};

/// The CLOCK's note values in TEMPO, slowest first, and their beats.
constexpr const char* divisionNames[8] = {"1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
constexpr double divisionBeats[8] = {4.0, 2.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
int divisionOf(float k) { return std::clamp(static_cast<int>(std::lround(clamp01(k) * 7.0f)), 0, 7); }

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

int ProOne::sqDestCount() { return 2 + static_cast<int>(destKnobs().size()); }
int ProOne::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    const std::size_t k = static_cast<std::size_t>(d - 2);
    return k < destKnobs().size() ? destKnobs()[k] : -1;
}
float ProOne::sqHz(float k) { return 0.25f * std::pow(160.0f, clamp01(k)); }   // 0.25 .. 40 Hz
double ProOne::sqBeats(float k) { return divisionBeats[divisionOf(k)]; }
const char* ProOne::sqDivisionName(float k) { return divisionNames[divisionOf(k)]; }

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
            static constexpr const char* pages = "abc";
            for (int pg = 0; pg < sqPages; ++pg)
                for (int st = 0; st < sqSteps; ++st)
                    put(sqKnob(pg, st), std::string("sq") + pages[pg] + std::to_string(st + 1),
                        std::string("STEP ") + static_cast<char>('A' + pg) + std::to_string(st + 1), 0, 0.5f);
            for (int st = 0; st < sqSteps; ++st) {
                put(sqGate(st), "sqg" + std::to_string(st + 1), "STEP " + std::to_string(st + 1) + " GATE", 3, 2.0f);
                put(sqFlow(st), "sqf" + std::to_string(st + 1), "STEP " + std::to_string(st + 1) + " FLOW", 3, 1.0f);
            }
            put(sqRun, "sqrun", "SEQ RUN", 2, 0.0f);
            put(sqSync, "sqsync", "SEQ SYNC", 2, 1.0f);
            put(sqClock, "sqclock", "SEQ CLOCK", 0, 5.0f / 7.0f);   // 1/16 in TEMPO
            put(sqWidth, "sqpw", "SEQ PULSE WIDTH", 0, 0.5f);
            put(sqDir, "sqdir", "SEQ DIRECTION", 4, 0.0f);
            put(sqLength, "sqlen", "SEQ LENGTH", sqSteps, static_cast<float>(sqSteps - 1));
            put(sqTranspose, "sqtrn", "SEQ TRANSPOSE", 3, 1.0f);
            put(sqRange, "sqrange", "SEQ RANGE", 3, 1.0f);
            put(sqQuant, "sqquant", "SEQ QUANTIZE", 3, 1.0f);
            const int cutoffAt = static_cast<int>(std::find(destKnobs().begin(), destKnobs().end(), static_cast<int>(cutoff)) - destKnobs().begin()) + 2;
            const float destDef[sqPages] = {1.0f, static_cast<float>(cutoffAt), 0.0f};   // PITCH, CUTOFF, OFF
            const float amountDef[sqPages] = {1.0f, 0.75f, 0.75f};                      // +100 %, +50 %, +50 %
            for (int pg = 0; pg < sqPages; ++pg) {
                put(sqDest + pg, std::string("sqdest") + pages[pg], std::string("SEQ PAGE ") + static_cast<char>('A' + pg) + " TO", sqDestCount(), destDef[pg]);
                put(sqAmount + pg, std::string("sqamt") + pages[pg], std::string("SEQ PAGE ") + static_cast<char>('A' + pg) + " AMOUNT", 0, amountDef[pg]);
            }
            put(sqPage, "sqpage", "SEQ PAGE", sqPages, 0.0f);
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
    case sqRun: return position ? "RUN" : "STOP";
    case sqSync: return position ? "TEMPO" : "FREE";
    case sqDir: { static const char* n[4] = {"UP", "DOWN", "PENDULUM", "RANDOM"}; return n[std::clamp(position, 0, 3)]; }
    case sqTranspose: { static const char* n[3] = {"+1 OCT", "0", "-1 OCT"}; return n[std::clamp(position, 0, 2)]; }
    case sqRange: { static const char* n[3] = {"1 OCT", "2 OCT", "5 OCT"}; return n[std::clamp(position, 0, 2)]; }
    case sqQuant: { static const char* n[3] = {"OFF", "SEMI", "SCALE"}; return n[std::clamp(position, 0, 2)]; }
    case sqPage: { static const char* n[3] = {"A", "B", "C"}; return n[std::clamp(position, 0, 2)]; }
    case sqLength: { static char n[4][8]; static int k = 0; k = (k + 1) & 3; std::snprintf(n[k], sizeof n[k], "%d", position + 1); return n[k]; }
    default:
        if (c >= sqGates && c < sqGates + sqSteps) { static const char* n[3] = {"SKIP", "OFF", "ON"}; return n[std::clamp(position, 0, 2)]; }
        if (c >= sqFlows && c < sqFlows + sqSteps) { static const char* n[3] = {"STOP", "CONT", "JUMP"}; return n[std::clamp(position, 0, 2)]; }
        if (c >= sqDest && c < sqDest + sqPages) {
            const int d = sqDestControl(position);
            return d == -1 ? "OFF" : d == -2 ? "PITCH" : spec(d).name;
        } return position ? "ON" : "OFF";
    }
}

float ProOne::stageSeconds(float k) { return 0.002f * std::pow(3000.0f, clamp01(k)); }
float ProOne::lfoHz(float k) { return 0.1f * std::pow(300.0f, clamp01(k)); }

ProOne::ProOne()
{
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
    ladder.fill(0.0f);
    ladderOut = 0.0f;
    fEnv = Env{};
    aEnv = Env{};
}

float ProOne::noise()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed) / 2147483648.0f - 1.0f;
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

float ProOne::Env::tick(float a, float d, float s, float r)
{
    switch (stage) {
    case attack:   // toward a little over the top, as the CEM3310 charges, so it gets there in time
        level += (1.25f - level) * a;
        if (level >= 1.0f) { level = 1.0f; stage = decay; }
        break;
    case decay:
        level += (s - level) * d;
        if (std::fabs(level - s) < 1e-4f) stage = sustain;
        break;
    case sustain:
        level += (s - level) * d;   // the knob moved: follow it
        break;
    case release:
        level -= level * r;
        if (level < 1e-5f) { level = 0.0f; stage = idle; }
        break;
    case idle:
        break;
    }
    return level;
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

int ProOne::sqStepNext(int length)
{
    const auto playable = [&](int st) { return std::lround(get(sqGate(st))) != 0; };   // not SKIP
    bool any = false;
    for (int st = 0; st < length; ++st) any = any || playable(st);
    if (!any) return -1;
    const int mode = static_cast<int>(std::lround(get(sqDir)));
    if (mode == 3) {   // RANDOM: any playable step but, where there is another, the one it is on
        for (int tries = 0; tries < 64; ++tries) {
            const int st = std::clamp(static_cast<int>((noise() * 0.5f + 0.5f) * static_cast<float>(length)), 0, length - 1);
            if (playable(st) && (st != sqPos || tries > 32)) return st;
        }
    }
    int p = std::min(sqPos, length);
    for (int k = 0; k < 2 * length + 2; ++k) {
        if (mode == 1) p = p <= 0 ? length - 1 : p - 1;
        else if (mode == 2 && length > 1) {   // PENDULUM: the ends once each
            if (p < 0) { p = 0; sqDirNow = 1; }
            else {
                p += sqDirNow;
                if (p >= length) { p = length - 2; sqDirNow = -1; }
                else if (p < 0) { p = 1; sqDirNow = 1; }
            }
        } else p = p + 1 >= length ? 0 : p + 1;
        if (playable(p)) return p;
    }
    return -1;
}

void ProOne::sqLand(int step)
{
    sqPos = step;
    sqLanded = true;
    if (step < 0) { sqStepGate = false; return; }
    sqStepGate = std::lround(get(sqGate(step))) == 2;               // ON
    if (std::lround(get(sqFlow(step))) == 0) sqHalted = true;       // STOP: it plays this one, then waits
}

bool ProOne::render(float* left, float* right, unsigned int frames)
{
    if (!on.load(std::memory_order_relaxed)) {
        if (aEnv.stage == Env::idle) {
            gateLed.store(false, std::memory_order_relaxed);
            return false;
        }
    }
    const bool powered = on.load(std::memory_order_relaxed);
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

    // --- the step sequencer: its switches, the buttons, what it drives ------------------------
    const bool sqRunOn = sw(sqRun) == 1, sqTempo = sw(sqSync) == 1;
    const int sqLen = std::clamp(sw(sqLength) + 1, 1, sqSteps);
    bool sqPitch = false;   // a page plays the voice
    for (int pg = 0; pg < sqPages; ++pg) sqPitch = sqPitch || sqDestControl(sw(sqDest + pg)) == -2;
    const bool sqClockOn = sqRunOn && (!sqTempo || tRunning);   // TEMPO: only while the transport plays
    if (sqRunOn && !sqWasRun) { sqPos = -1; sqHalted = false; sqPhase = 1.0; sqDivKnown = false; sqDirNow = 1; }   // from the first step
    if (sqTempo && tRunning && !sqWasTransport) { sqPos = -1; sqHalted = false; sqDivKnown = false; sqDirNow = 1; }
    sqWasRun = sqRunOn;
    sqWasTransport = tRunning;
    if (const unsigned r = sqResetReq.load(std::memory_order_relaxed); r != sqResetSeen) {
        sqResetSeen = r;
        sqPos = -1;
        sqHalted = false;
        sqDirNow = 1;
        sqPhase = 1.0;            // FREE: the first step at once
        sqDivKnown = false;       // TEMPO: at the next sample
        if (!sqClockOn) sqLand(-1);
    }
    bool sqTrigger = false;
    if (const unsigned j = sqJumpReq.load(std::memory_order_acquire); j != sqJumpSeen) {
        sqJumpSeen = j;
        const int to = std::clamp(sqJumpTo.load(std::memory_order_relaxed), 0, sqSteps - 1);
        sqHalted = false;
        sqLand(to);
        sqPhase = 0.0;
        sqTrigger = true;
    }
    for (int st = 0; st < sqSteps; ++st) {   // a JUMP switch thrown (MIDI, a route): the same
        const int f = sw(sqFlow(st));
        if (f == 2 && sqFlowWas[static_cast<std::size_t>(st)] != 2) { sqHalted = false; sqLand(st); sqPhase = 0.0; sqTrigger = true; }
        sqFlowWas[static_cast<std::size_t>(st)] = f;
    }
    if (const unsigned n = sqStepReq.load(std::memory_order_relaxed); n != sqStepSeen) {
        sqStepSeen = n;
        sqHalted = false;
        sqLand(sqStepNext(sqLen));
        sqPhase = 0.0;
        sqTrigger = true;
    }
    const bool sqDriving = sqPitch && sqClockOn;
    // the pages' values on the knobs they go to, for this block
    modOff.fill(0.0f);
    float sqSemis = 0.0f;
    if (sqRunOn && sqPos >= 0) {
        static constexpr float octaves[3] = {1.0f, 2.0f, 5.0f};
        for (int pg = 0; pg < sqPages; ++pg) {
            const int d = sqDestControl(sw(sqDest + pg));
            const float v = get(sqKnob(pg, sqPos)), amt = get(sqAmount + pg) * 2.0f - 1.0f;
            if (d == -2) sqSemis += amt * v * octaves[std::clamp(sw(sqRange), 0, 2)] * 12.0f;
            else if (d >= 0) modOff[static_cast<std::size_t>(d)] += amt * v;
        }
        const int q = sw(sqQuant);
        if (q == 1) sqSemis = std::round(sqSemis);
        else if (q == 2) {   // SCALE: the nearest note of the major scale
            static constexpr float scale[8] = {0, 2, 4, 5, 7, 9, 11, 12};
            const float oct = std::floor(sqSemis / 12.0f), in = sqSemis - oct * 12.0f;
            float best = 0.0f;
            for (float n : scale) if (std::fabs(n - in) < std::fabs(best - in)) best = n;
            sqSemis = oct * 12.0f + best;
        }
    }
    static constexpr float shiftOct[3] = {12.0f, 0.0f, -12.0f};
    const float sqNote = static_cast<float>(keyC1 + sqKeyShift) + shiftOct[std::clamp(sw(sqTranspose), 0, 2)] + sqSemis;
    const float sqHzNow = sqHz(get(sqClock));
    const double sqDivBeats = sqBeats(get(sqClock));
    const float sqPw = std::clamp(get(sqWidth), 0.02f, 1.0f);
    const bool sqTie = sqPw >= 0.98f;   // full width: one step's gate runs into the next

    // --- the keys ------------------------------------------------------------------------------
    if (panic.exchange(false, std::memory_order_relaxed)) { heldCount = 0; keyGate = false; latchedCount = 0; }
    bool retrigger = false;
    for (unsigned h = qHead.load(std::memory_order_relaxed); h != qTail.load(std::memory_order_acquire); ++h) {
        const Event e = queue[h % queue.size()];
        qHead.store(h + 1, std::memory_order_release);
        const int note = e.note;
        if (e.on) {
            if (sqDriving) { sqKeyShift = std::clamp(note - keyC1, -36, 36); continue; }   // a key transposes the step sequencer
            if (seqPlay) { transpose = std::clamp(note - keyC1, -36, 36); continue; }   // a key transposes the sequence
            legato = heldCount > 0;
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

    // --- the controls (the knobs with what the step sequencer's pages add) -----------------------
    const auto kn = [this](int c) { return clamp01(get(c) + modOff[static_cast<std::size_t>(c)]); };
    const float lfoRate = lfoHz(kn(lfoFreq));
    const bool tempoClock = sw(clockSync) == 1 && transportRunning.load(std::memory_order_relaxed);
    const float clockHz = tempoClock ? transportTempo.load(std::memory_order_relaxed) / 60.0f * 4.0f : lfoRate;
    const bool lSaw = sw(lfoSaw) == 1, lTri = sw(lfoTri) == 1, lPulse = sw(lfoPulse) == 1;
    const int lSrc = sw(lfoSource);
    const float aEnvA = 1.0f - std::exp(-1.6f / (stageSeconds(kn(aAttack)) * rate));
    const float aEnvD = 1.0f - std::exp(-2.3f / (stageSeconds(kn(aDecay)) * rate));
    const float aEnvR = 1.0f - std::exp(-2.3f / (stageSeconds(kn(aRelease)) * rate));
    const float fEnvA = 1.0f - std::exp(-1.6f / (stageSeconds(kn(fAttack)) * rate));
    const float fEnvD = 1.0f - std::exp(-2.3f / (stageSeconds(kn(fDecay)) * rate));
    const float fEnvR = 1.0f - std::exp(-2.3f / (stageSeconds(kn(fRelease)) * rate));
    const float aSus = kn(aSustain), fSus = kn(fSustain);
    // the modulation sources' amounts (audio taper) and where each goes
    const float amtEnv = kn(modEnvAmount) * kn(modEnvAmount), amtB = kn(modOscBAmount) * kn(modOscBAmount),
                amtLfo = kn(modLfoAmount) * kn(modLfoAmount);
    const bool envWheel = sw(modEnvRoute) == 1, bWheel = sw(modOscBRoute) == 1, lfoWheel = sw(modLfoRoute) == 1;
    const float wheel = kn(modWheel);
    const int dAF = sw(destAFreq), dAP = sw(destAPw), dBF = sw(destBFreq), dBP = sw(destBPw), dF = sw(destFilter), dR = sw(destRes);
    const bool envInv = sw(envInvert) == 1;
    // the oscillators
    const float tuneSemis = (kn(masterTune) - 0.5f) * 4.0f + bend.load(std::memory_order_relaxed) * 7.0f;
    const float aSemis = (static_cast<float>(sw(aOctave)) - 1.0f) * 12.0f + (kn(aFreq) - 0.5f) * 12.0f + tuneSemis;
    const float bSemis = (static_cast<float>(sw(bOctave)) - 1.0f) * 12.0f + (kn(bFreq) - 0.5f) * 12.0f + tuneSemis -
                         (sw(bLoFreq) == 1 ? 72.0f : 0.0f);
    const bool bTracks = sw(bKybd) == 1;
    const bool aSawOn = sw(aSaw) == 1, aPulseOn = sw(aPulse) == 1, syncOn = sw(aSync) == 1;
    const bool bSawOn = sw(bSaw) == 1, bTriOn = sw(bTri) == 1, bPulseOn = sw(bPulse) == 1;
    const float aPwK = kn(aPw), bPwK = kn(bPw), triMix = kn(aTriMix);
    const int bWaves = (bSawOn ? 1 : 0) + (bTriOn ? 1 : 0) + (bPulseOn ? 1 : 0);
    const float mA = kn(mixA), mB = kn(mixB), mN = kn(mixNoise);
    const int colour = sw(noiseColour);
    // the filter
    const float cutSemis = kn(cutoff) * 120.0f;   // 20 Hz .. 20 kHz
    const float envSemis = kn(filterEnv) * 96.0f * (envInv ? -1.0f : 1.0f);
    const float kbdAmt = kn(filterKybd) * 1.333f;   // about 7.5 tracks the keys
    const float resK = kn(resonance);
    const float vol = kn(volume);
    const float level = powered ? vol * vol : 0.0f;
    // glide
    const float g = kn(glideRate);
    const float glideCoef = g > 0.002f ? std::exp(-1.0f / ((0.002f + g * g * 3.0f) * rate)) : 0.0f;
    const bool autoGlide = sw(glideAuto) == 1;

    float bPrev = 0.0f;
    for (unsigned int i = 0; i < frames; ++i) {
        // --- the LFO, and the clock ----------------------------------------------------------
        lfoPhase += lfoRate / rate;
        bool lfoWrap = false;
        if (lfoPhase >= 1.0) { lfoPhase -= 1.0; lfoWrap = true; }
        if (lfoWrap) lfoSah = noise();
        const float lp = static_cast<float>(lfoPhase);
        float lfo = 0.0f;
        if (lSaw) lfo += 2.0f * lp - 1.0f;
        if (lTri) lfo += lp < 0.5f ? 4.0f * lp - 1.0f : 3.0f - 4.0f * lp;
        if (lPulse) lfo += lp < 0.5f ? 1.0f : -1.0f;
        if (lSrc == 1) lfo = -lfo;
        else if (lSrc == 2) lfo = lfoSah;
        bool tick = false;
        if (tempoClock) {
            clockPhase += clockHz / rate;
            if (clockPhase >= 1.0) { clockPhase -= 1.0; tick = true; }
        } else {
            clockPhase = lfoPhase;
            tick = lfoWrap;
        }
        clockHigh = clockPhase < 0.5;
        if (tick && !sqDriving) {   // the step sequencer playing the voice has it to itself
            if (arpOn) {
                if (arpCount > 0) {
                    if (arp == 0) arpIndex = (arpIndex + 1) % arpCount;
                    else if (arpCount == 1) arpIndex = 0;
                    else {
                        arpIndex += arpDir;
                        if (arpIndex >= arpCount) { arpIndex = arpCount - 2; arpDir = -1; }
                        if (arpIndex < 0) { arpIndex = arpCount > 1 ? 1 : 0; arpDir = 1; }
                    }
                    arpIndex = std::clamp(arpIndex, 0, arpCount - 1);
                    stepNote = arpNotes[static_cast<std::size_t>(arpIndex)];
                    stepGate = true;
                    retrigger = true;
                } else {
                    stepGate = false;
                }
            } else if (seqPlay) {
                if (seqLen > 0) {
                    seqIndex = (seqIndex + 1) % seqLen;
                    const int n = mem[static_cast<std::size_t>(seqStart + seqIndex)].load(std::memory_order_relaxed);
                    stepGate = n != rest;
                    if (stepGate) { stepNote = std::clamp(n + transpose, 0, 127); retrigger = true; }
                } else {
                    stepGate = false;
                }
            }
            if (repeatOn && !droneOn && !arpOn && !seqPlay) retrigger = true;
        }

        // --- the step sequencer's clock: its own rate, or the transport's beat ----------------------
        double sqThrough = sqPhase;   // how far through its step, 0..1
        if (sqClockOn) {
            bool next = false;
            if (sqTempo) {
                const double b = (tBeat + static_cast<double>(i) * tBeatsPerFrame) / sqDivBeats;
                const long long div = static_cast<long long>(std::floor(b));
                if (!sqDivKnown || div != sqLastDiv) { next = true; sqLastDiv = div; sqDivKnown = true; }
                sqThrough = b - std::floor(b);
            } else {
                sqPhase += sqHzNow / rate;
                if (sqPhase >= 1.0) { sqPhase -= std::floor(sqPhase); next = true; }
                sqThrough = sqPhase;
            }
            if (next && !sqHalted) {
                const bool was = sqStepGate;
                sqLand(sqStepNext(sqLen));
                if (sqStepGate && (!sqTie || !was)) sqTrigger = true;
            } else if (next && sqHalted) {
                sqStepGate = false;   // halted by a STOP: its step played, now quiet
            }
        }
        if (sqDriving && sqTrigger) retrigger = true;
        sqTrigger = false;

        // --- the gate ---------------------------------------------------------------------------
        bool gate;
        float target = static_cast<float>(keyNote);
        if (sqDriving) {
            gate = sqStepGate && (sqTie || sqThrough < sqPw);
            target = sqNote;
        } else if (arpOn || seqPlay) {
            gate = stepGate && clockHigh;
            target = static_cast<float>(stepNote >= 0 ? stepNote : keyNote);
        } else if (repeatOn) {
            gate = clockHigh;
        } else {
            gate = keyGate;
        }
        if (droneOn) gate = true;
        gate = gate && powered;
        if (retrigger && gate) { fEnv.gate(true); aEnv.gate(true); }
        else if (gate != gateWas) { fEnv.gate(gate); aEnv.gate(gate); }
        retrigger = false;
        gateWas = gate;

        // --- glide --------------------------------------------------------------------------------
        const bool glideNow = !autoGlide || (legato && heldCount > 1 && !arpOn && !seqPlay && !sqDriving);
        const float t = target;
        glideNote = glideNow && glideCoef > 0.0f ? t + (glideNote - t) * glideCoef : t;

        // --- the envelopes and the modulation buses ---------------------------------------------
        const float fe = fEnv.tick(fEnvA, fEnvD, fSus, fEnvR);
        const float ae = aEnv.tick(aEnvA, aEnvD, aSus, aEnvR);
        const float envSrc = envInv ? -fe : fe;
        float direct = 0.0f, wheelBus = 0.0f;
        (envWheel ? wheelBus : direct) += amtEnv * envSrc;
        (bWheel ? wheelBus : direct) += amtB * bPrev;
        (lfoWheel ? wheelBus : direct) += amtLfo * lfo;
        wheelBus *= wheel;
        const auto bus = [&](int d) { return d == 0 ? wheelBus : (d == 2 ? direct : 0.0f); };

        // --- OSC B (first: it modulates A and syncs it) ---------------------------------------
        const float bNote = (bTracks ? glideNote : static_cast<float>(keyC1)) + bSemis + bus(dBF) * 36.0f;
        const float incB = std::min(0.45f, 440.0f * std::exp2((bNote - 69.0f) / 12.0f) / rate);
        phaseB += incB;
        bool wrapB = false;
        if (phaseB >= 1.0) { phaseB -= 1.0; wrapB = true; }
        const float tb = static_cast<float>(phaseB);
        const float pwB = clamp01(bPwK + bus(dBP) * 0.45f);
        float bOut = 0.0f;
        if (bSawOn) bOut += 2.0f * tb - 1.0f - blep(tb, incB);
        if (bTriOn) bOut += tb < 0.5f ? 4.0f * tb - 1.0f : 3.0f - 4.0f * tb;
        if (bPulseOn) {
            if (pwB <= 0.001f) bOut -= 1.0f;
            else if (pwB >= 0.999f) bOut += 1.0f;
            else {
                float p = tb < pwB ? 1.0f : -1.0f;
                p += blep(tb, incB);
                float tf = tb - pwB;
                if (tf < 0.0f) tf += 1.0f;
                p -= blep(tf, incB);
                bOut += p;
            }
        }
        bPrev = bWaves > 0 ? bOut / static_cast<float>(bWaves) : 0.0f;

        // --- OSC A ---------------------------------------------------------------------------------
        const float aNote = glideNote + aSemis + bus(dAF) * 36.0f;
        const float incA = std::min(0.45f, 440.0f * std::exp2((aNote - 69.0f) / 12.0f) / rate);
        phaseA += incA;
        if (phaseA >= 1.0) phaseA -= 1.0;
        if (syncOn && wrapB) phaseA = static_cast<double>(tb) * static_cast<double>(incA / std::max(incB, 1e-6f));
        const float ta = static_cast<float>(phaseA);
        const float pwA = clamp01(aPwK + bus(dAP) * 0.45f);
        float aOut = 0.0f;
        if (aSawOn) {
            const float saw = 2.0f * ta - 1.0f - blep(ta, incA);
            const float tri = ta < 0.5f ? 4.0f * ta - 1.0f : 3.0f - 4.0f * ta;
            aOut += saw + triMix * (tri - saw);   // the mod: the saw mixed toward a triangle
        }
        if (aPulseOn) {
            if (pwA <= 0.001f) aOut -= 1.0f;
            else if (pwA >= 0.999f) aOut += 1.0f;
            else {
                float p = ta < pwA ? 1.0f : -1.0f;
                p += blep(ta, incA);
                float tf = ta - pwA;
                if (tf < 0.0f) tf += 1.0f;
                p -= blep(tf, incA);
                aOut += p;
            }
        }

        // --- noise (white, or the mod's pink and red) -----------------------------------------
        const float w = noise();
        float n = w;
        if (colour == 1) {
            pink[0] = 0.99765f * pink[0] + w * 0.0990460f;
            pink[1] = 0.96300f * pink[1] + w * 0.2965164f;
            pink[2] = 0.57000f * pink[2] + w * 1.0526913f;
            n = (pink[0] + pink[1] + pink[2] + w * 0.1848f) * 0.25f;
        } else if (colour == 2) {
            red = 0.995f * red + w * 0.1f;
            n = red * 0.9f;
        }

        // --- the mixer into the CEM3320: four poles, the feedback saturated ---------------------
        const float mix = 0.45f * (mA * aOut + mB * bOut + mN * n);
        const float cutNote = cutSemis + envSemis * fe + kbdAmt * (glideNote - static_cast<float>(keyC1)) + bus(dF) * 60.0f;
        const float hz = std::clamp(20.0f * std::exp2(cutNote / 12.0f), 10.0f, rate * 0.45f);
        const float gw = std::tan(3.14159265f * hz / rate);
        const float G = gw / (1.0f + gw);
        const float k = std::clamp(resK + bus(dR) * 0.6f, 0.0f, 1.2f) * 5.7f;   // about 7 on the knob: it sings
        const float x = std::tanh(mix * 1.4f);
        float y = x - std::tanh(ladderOut * k) + 1e-9f * w;
        for (float& z : ladder) {
            const float v = (y - z) * G;
            const float out = v + z;
            z = out + v;
            y = out;
        }
        ladderOut = y;

        // --- the VCA, out through the coupling capacitor ---------------------------------------
        levelSmooth += (level - levelSmooth) * 0.002f;
        const float s = y * (1.0f + k * 0.12f) * ae * levelSmooth * 1.3f;
        const float dc = s - dcIn + 0.9987f * dcOut;   // about 10 Hz
        dcIn = s;
        dcOut = dc;
        const float o = std::tanh(dc);
        left[i] = o;
        right[i] = o;
    }
    gateLed.store(gateWas, std::memory_order_relaxed);
    noteLed.store(static_cast<int>(std::lround(glideNote)), std::memory_order_relaxed);
    stepLed.store(arpOn ? arpIndex : (seqPlay ? seqIndex : -1), std::memory_order_relaxed);
    sqLed.store(sqRunOn || sqLanded ? sqPos : -1, std::memory_order_relaxed);
    sqHaltLed.store(sqHalted, std::memory_order_relaxed);
    lfoLed.store(std::fabs(static_cast<float>(lfoPhase) - 0.5f) * 2.0f, std::memory_order_relaxed);
    return true;
}
