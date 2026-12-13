#include "DarkTime.hpp"

#include "Clock.hpp"
#include "Parameters.hpp"
#include "StepSeq.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

/// @file DarkTime.cpp
/// @brief The Dark Time: its parameters, its clock and its notes.

namespace {
const std::vector<std::string> padNames = {"SKIP", "OFF", "ON"};
const std::vector<std::string> flowNames = {"STOP", "CONT", "JUMP"};
const std::vector<std::string> transposeNames = {"+1", "0", "-1"};
const std::vector<std::string> rangeNames = {"1V", "2V", "5V"};
const std::vector<std::string> quantizeNames = {"OFF", "SCALE", "ON"};
const std::vector<std::string> directionNames = {"UP", "RANDOM", "DOWN"};
const std::vector<std::string> linkNames = {"2x(1-8)", "1-16"};
const std::vector<std::string> syncNames = {"INTERNAL", "TRANSPORT"};
constexpr int octaves[3] = {1, 2, 5};
constexpr int major[7] = {0, 2, 4, 5, 7, 9, 11};
constexpr int pentatonic[5] = {0, 3, 5, 7, 10};

/// @brief @p semis on to the nearest note of a scale @p count long.
int onScale(float semis, const int* scale, int count)
{
    const int octave = static_cast<int>(std::floor(semis / 12.0f));
    const float within = semis - static_cast<float>(octave) * 12.0f;
    int best = scale[0];
    float bestGap = 99.0f;
    for (int k = 0; k <= count; ++k) {
        const int s = k < count ? scale[k] : 12;
        if (const float gap = std::fabs(within - static_cast<float>(s)); gap < bestGap) bestGap = gap, best = s;
    }
    return octave * 12 + best;
}
}  // namespace

std::string DarkTime::key(int unit, const std::string& what) { return "darktime." + std::to_string(unit + 1) + "." + what; }

void DarkTime::registerParameters(Parameters& params)
{
    std::vector<std::string> targetNames;
    for (int k = 0; k < Seq1601::targetCount; ++k) targetNames.push_back(Seq1601::targetName(k));
    const auto role = ParamRole::none;
    for (int u = 0; u < units; ++u) {
        const auto add = [&](const std::string& what, const char* label, ParamKind kind, float lo, float hi, float step, float def,
                             const std::vector<std::string>& options = {}) {
            Parameter& p = params.add(key(u, what), label, kind, lo, hi, step, def, role, -1, options);
            p.setGroup("NOTES/DARK TIME " + std::to_string(u + 1));
        };
        for (int s = 0; s < steps; ++s) {
            const std::string n = std::to_string(s + 1);
            add("k" + n, ("Step " + n).c_str(), ParamKind::real, 0, 1, 0.01f, 0.3f + 0.05f * static_cast<float>(s % 8));
            add("pad" + n, ("Step " + n + " on").c_str(), ParamKind::option, 0, 2, 1, padOn, padNames);
            add("flow" + n, ("Step " + n + " flow").c_str(), ParamKind::option, 0, 2, 1, flowCont, flowNames);
        }
        add("transa", "Transpose 1-8", ParamKind::option, 0, 2, 1, 1, transposeNames);
        add("transb", "Transpose 9-16", ParamKind::option, 0, 2, 1, 1, transposeNames);
        add("range", "Range", ParamKind::option, 0, 2, 1, 0, rangeNames);
        add("quant", "Quantize", ParamKind::option, 0, 2, 1, 0, quantizeNames);
        add("dira", "Direction 1-8", ParamKind::option, 0, 2, 1, 0, directionNames);
        add("dirb", "Direction 9-16", ParamKind::option, 0, 2, 1, 0, directionNames);
        add("link", "Link", ParamKind::option, 0, 1, 1, twoRows, linkNames);
        add("sync", "Sync", ParamKind::option, 0, 1, 1, transport, syncNames);
        add("clock", "Clock", ParamKind::real, 0, 1, 0.01f, 5.0f / 7.0f);   // synced: 1/16
        add("width", "Pulse width", ParamKind::real, 0.05f, 1, 0.01f, 0.5f);
        add("run", "Run", ParamKind::boolean, 0, 1, 1, 1);
        add("targeta", "1-8 plays", ParamKind::option, 0, static_cast<float>(Seq1601::targetCount - 1), 1, Seq1601::off, targetNames);
        add("targetb", "9-16 plays", ParamKind::option, 0, static_cast<float>(Seq1601::targetCount - 1), 1, Seq1601::off, targetNames);
        add("roota", "1-8 root", ParamKind::integer, 12, 96, 1, 36);
        add("rootb", "9-16 root", ParamKind::integer, 12, 96, 1, 48);
        add("vel", "Velocity", ParamKind::integer, 1, 127, 1, 100);
    }
}

void DarkTime::read(Parameters& params)
{
    const auto get = [&](const std::string& what) {
        const Parameter* p = params.find(key(what));
        return p ? p->value() : 0.0f;
    };
    const auto geti = [&](const std::string& what) { return static_cast<int>(std::lround(get(what))); };
    for (int s = 0; s < steps; ++s) {
        const std::string n = std::to_string(s + 1);
        const std::size_t k = static_cast<std::size_t>(s);
        knob[k] = get("k" + n);
        pad[k] = geti("pad" + n);
        flow[k] = geti("flow" + n);
        if (readOnce && flow[k] == flowJump && flowWas[k] != flowJump) jumpTo[static_cast<std::size_t>(link == sixteen ? 0 : s / rowSteps)] = s;
        flowWas[k] = flow[k];
    }
    transpose = {geti("transa"), geti("transb")};
    direction = {geti("dira"), geti("dirb")};
    targets = {geti("targeta"), geti("targetb")};
    root = {geti("roota"), geti("rootb")};
    range = geti("range");
    quantize = geti("quant");
    link = geti("link");
    sync = geti("sync");
    clock = get("clock");
    width = std::clamp(get("width"), 0.05f, 1.0f);
    runOn = get("run") >= 0.5f;
    velocity = std::clamp(geti("vel"), 1, 127);
    readOnce = true;
}

void DarkTime::startStop(Parameters& params)
{
    if (Parameter* p = params.find(key("run"))) p->set(p->boolValue() ? 0.0f : 1.0f);
}

int DarkTime::noteOf(int s) const
{
    const std::size_t k = static_cast<std::size_t>(std::clamp(s, 0, steps - 1));
    const int row = s / rowSteps;
    const float semis = knob[k] * static_cast<float>(octaves[std::clamp(range, 0, 2)] * 12);
    int n = quantize == 2 ? onScale(semis, major, 7) : quantize == 1 ? onScale(semis, pentatonic, 5) : static_cast<int>(std::lround(semis));
    n += root[static_cast<std::size_t>(link == sixteen ? 0 : row)] + (1 - transpose[static_cast<std::size_t>(row)]) * 12;
    return std::clamp(n, 0, 127);
}

std::string DarkTime::clockText() const
{
    if (sync == transport) return StepSeq::divisionName(clock);
    char t[16];
    std::snprintf(t, sizeof t, "%.1f Hz", static_cast<double>(StepSeq::hz(clock)));
    return t;
}

int DarkTime::ticksPerStep() const { return std::max(1, static_cast<int>(std::lround(StepSeq::beats(clock) * Clock::ppqn))); }

float DarkTime::random01()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed & 0xFFFFFF) / 16777216.0f;
}

int DarkTime::nextStep(int row)
{
    const std::size_t r = static_cast<std::size_t>(row);
    const int first = link == sixteen ? 0 : row * rowSteps, count = link == sixteen ? steps : rowSteps;
    const auto playable = [&](int s) { return pad[static_cast<std::size_t>(s)] != padSkip; };
    if (jumpTo[r] >= first && jumpTo[r] < first + count) {
        const int s = jumpTo[r];
        jumpTo[r] = -1;
        return s;
    }
    jumpTo[r] = -1;
    const int dir = direction[r];
    if (dir == 1) {   // random: any step not skipped, not this one if there is another
        int choices[steps], n = 0;
        for (int s = first; s < first + count; ++s)
            if (playable(s) && s != pos[r]) choices[n++] = s;
        if (n == 0) return playable(pos[r]) ? pos[r] : -1;
        return choices[std::min(n - 1, static_cast<int>(random01() * static_cast<float>(n)))];
    }
    const int stepBy = dir == 2 ? -1 : 1;
    int s = pos[r] < first ? (stepBy > 0 ? first - 1 : first + count) : pos[r];
    for (int k = 0; k < count; ++k) {
        s += stepBy;
        if (s >= first + count) s = first;
        if (s < first) s = first + count - 1;
        if (playable(s)) return s;
    }
    return -1;   // every step skipped
}

void DarkTime::land(int row, int s, std::uint64_t frame, double stepFrames, Seq1601::NoteSink& notes)
{
    const std::size_t r = static_cast<std::size_t>(row), k = static_cast<std::size_t>(s);
    pos[r] = s;
    if (flow[k] == flowStop) held[r] = true;
    const int target = targets[link == sixteen ? 0 : r];
    if (pad[k] != padOn || target == Seq1601::off) return;
    const int note = noteOf(s);
    // full width ties into the next step: its note off a little after that one's on
    const double gate = stepFrames * (width >= 0.98f ? 1.02 : static_cast<double>(width));
    if (sounding[r] >= 0 && sounding[r] != note && width >= 0.98f) notes.noteOffAt(soundingTarget[r], sounding[r], frame + 1);
    notes.noteOnAt(target, note, velocity, frame);
    notes.noteOffAt(target, note, frame + static_cast<std::uint64_t>(std::max(1.0, gate)));
    sounding[r] = note;
    soundingTarget[r] = target;
}

void DarkTime::clockStep(std::uint64_t frame, double stepFrames, Seq1601::NoteSink& notes)
{
    if (resetWanted) {
        pos = {-1, -1};
        held = {false, false};
        resetWanted = false;
    }
    const int rowCount = link == sixteen ? 1 : rows;
    if (link == sixteen) pos[1] = -1;
    for (int row = 0; row < rowCount; ++row) {
        if (held[static_cast<std::size_t>(row)]) continue;
        const int s = nextStep(row);
        if (s >= 0) land(row, s, frame, stepFrames, notes);
    }
    if (queued < static_cast<int>(queue.size())) queue[static_cast<std::size_t>(queued++)] = {frame, pos[0], pos[1]};
}

void DarkTime::run(bool transportRunning, std::uint64_t now, Seq1601::NoteSink& notes)
{
    const bool playing = transportRunning && runOn;
    if (playing != wasPlaying) {
        if (!playing) stop(notes);
        else {
            pos = {-1, -1};
            held = {false, false};
            freeNext = -1.0;
        }
        wasPlaying = playing;
    }
    if (contWanted) {
        held = {false, false};
        contWanted = false;
    }
    if (stepWanted) {   // STEP: one on, now - at the rate it would go
        stepWanted = false;
        held = {false, false};
        clockStep(now, 48000.0 * 0.25, notes);
        shown = {pos[0], pos[1]};
        queued = 0;
    }
    if (!playing && !resetWanted) return;
    if (!playing && resetWanted) {
        pos = {-1, -1};
        shown = {-1, -1};
        resetWanted = false;
    }
}

void DarkTime::tick(std::int64_t tick, std::uint64_t frame, double framesPerTick, Seq1601::NoteSink& notes)
{
    if (!wasPlaying || sync != transport) return;
    const int tps = ticksPerStep();
    if (tick % tps == 0) clockStep(std::max<std::uint64_t>(1, frame), framesPerTick * tps, notes);
}

void DarkTime::runFree(std::int64_t now, std::int64_t horizon, double rate, Seq1601::NoteSink& notes)
{
    if (!wasPlaying || sync != internal) {
        freeNext = -1.0;
        return;
    }
    const double stepFrames = rate / std::max(0.05, static_cast<double>(StepSeq::hz(clock)));
    if (freeNext < 0.0 || freeNext < static_cast<double>(now) - rate) freeNext = static_cast<double>(now);
    while (freeNext <= static_cast<double>(horizon)) {
        clockStep(static_cast<std::uint64_t>(std::max(1.0, std::round(freeNext))), stepFrames, notes);
        freeNext += stepFrames;
    }
}

void DarkTime::stop(Seq1601::NoteSink& notes)
{
    for (std::size_t r = 0; r < rows; ++r) {
        if (sounding[r] >= 0) notes.noteOff(soundingTarget[r], sounding[r]);
        sounding[r] = -1;
    }
    pos = {-1, -1};
    held = {false, false};
    shown = {-1, -1};
    queued = 0;
}

void DarkTime::showUpTo(std::uint64_t frame)
{
    int keep = 0;
    for (int k = 0; k < queued; ++k) {
        const Shown& q = queue[static_cast<std::size_t>(k)];
        if (q.frame <= frame) shown = {q.a, q.b};
        else queue[static_cast<std::size_t>(keep++)] = q;
    }
    queued = keep;
}
