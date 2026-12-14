#include "Seq1601.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr int baseNote = 36;                 // C2: a slider at the bottom
constexpr int pitchRangeSemitones = 24;      // two octaves over its travel
constexpr std::int64_t maxCatchUp = 16;      // stages a long frame may skip through at most

}  // namespace

std::string Seq1601::targetName(int target)
{
    switch (target) {
        case oddy1: case oddy2: case oddy3: return "ODDY V" + std::to_string(target - oddy1 + 1);
        case evoA: case evoB: case evoC: case evoD: return std::string("EVO ") + static_cast<char>('A' + target - evoA);
        case tb1: case tb2: case tb3: case tb4: return "303-" + std::to_string(target - tb1 + 1);
        case chip1: case chip2: case chip3: case chip4: case chip5: case chip6: case chip7: case chip8:
            return "CHIP " + std::to_string(target - chip1 + 1);
        case vacmod1: case vacmod2: case vacmod3: case vacmod4: return "VACMOD " + std::to_string(target - vacmod1 + 1);
        case drone1: return "DRONE"; case drone2: return "SWARM";
        case proOne1: return "PRO-ONE";
        case proOne2: return "PRO-ONE (OLD 2)";   // one Pro-One now: kept for old sessions, it plays the one
        case mc202: return "MC-202";
        case partials: return "PARTIALS";
        case wasp: return "WASP";
        case pif: return "PIF";
        case laika: return "LAIKA";
        default: return "OFF";
    }
}

Seq1601::Seq1601()
{
    for (Row& r : rowData) r.cv.fill(0.5f);
    gates[0].fill(true);              // bus 1 on throughout, which is the useful default
}

void Seq1601::setMode(Mode m)
{
    runMode = m;
    steps = std::clamp(steps, 1, maxLength());
}

int Seq1601::gateIndex(int row, int position) const
{
    if (runMode == Mode::single) return std::clamp(position, 0, allStages - 1);
    return std::clamp(row * rowStages + position, 0, allStages - 1);
}

float Seq1601::cvAt(int row, int position) const
{
    if (runMode == Mode::single) {   // one run of sixteen: both outputs read the same slider
        const int at = std::clamp(position, 0, allStages - 1);
        return rowData[static_cast<std::size_t>(at / rowStages)].cv[static_cast<std::size_t>(at % rowStages)];
    }
    return rowData[static_cast<std::size_t>(std::clamp(row, 0, rows - 1))]
        .cv[static_cast<std::size_t>(std::clamp(position, 0, rowStages - 1))];
}

bool Seq1601::stagePlaying(int row, int column) const
{
    if (stage < 0) return false;
    if (runMode == Mode::single) return row * rowStages + column == stage;
    return column == stage;         // the rows run side by side, so both light
}

int Seq1601::advance(int from) const
{
    if (runOrder == Order::random) {
        std::uint32_t s = randomSeed;
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return static_cast<int>(s % static_cast<std::uint32_t>(steps));
    }
    int next = (from + 1) % steps;
    if (bus3Mode != Bus3::skip) return next;
    for (int guard = 0; guard < steps; ++guard) {
        if (!gate(2, gateIndex(0, next))) return next;
        next = (next + 1) % steps;
    }
    return from;                    // every stage is skipped: stay put
}

Seq1601::Row& Seq1601::row(int index) { return rowData[static_cast<std::size_t>(std::clamp(index, 0, rows - 1))]; }

const Seq1601::Row& Seq1601::row(int index) const { return rowData[static_cast<std::size_t>(std::clamp(index, 0, rows - 1))]; }

bool Seq1601::gate(int bus, int stageIndex) const
{
    if (bus < 0 || bus >= gateBuses || stageIndex < 0 || stageIndex >= allStages) return false;
    return gates[static_cast<std::size_t>(bus)][static_cast<std::size_t>(stageIndex)];
}

void Seq1601::setGate(int bus, int stageIndex, bool on)
{
    if (bus < 0 || bus >= gateBuses || stageIndex < 0 || stageIndex >= allStages) return;
    gates[static_cast<std::size_t>(bus)][static_cast<std::size_t>(stageIndex)] = on;
}

void Seq1601::setLength(int value) { steps = std::clamp(value, 1, maxLength()); }

void Seq1601::setDivision(int index)
{
    divisionIndex = std::clamp(index, 0, static_cast<int>(SynthPattern::divisions.size()) - 1);
}

int Seq1601::quantise(float cv) const
{
    const int semis = static_cast<int>(cv * static_cast<float>(pitchRangeSemitones) + 0.5f);
    return std::clamp(baseNote + semis, 0, 127);
}

int Seq1601::noteFor(int row, int column) const
{
    if (row < 0 || row >= rows || column < 0 || column >= rowStages) return -1;
    return quantise(rowData[static_cast<std::size_t>(row)].cv[static_cast<std::size_t>(column)]);
}

float Seq1601::output(int row) const { return cvAt(row, shownStage >= 0 ? shownStage : shownLast); }

bool Seq1601::gateOpen(int bus) const
{
    if (shownStage < 0) return false;
    return gate(bus, gateIndex(0, shownStage));
}

void Seq1601::showUpTo(std::uint64_t frame)
{
    int kept = 0;
    for (int i = 0; i < shownCount; ++i) {
        const auto& [at, st] = shownQueue[static_cast<std::size_t>(i)];
        if (at <= frame) {
            shownStage = st;
            if (st >= 0) shownLast = st;
        } else {
            shownQueue[static_cast<std::size_t>(kept++)] = shownQueue[static_cast<std::size_t>(i)];
        }
    }
    shownCount = kept;
}

int Seq1601::ticksPerStep() const { return SynthPattern::divisions[static_cast<std::size_t>(divisionIndex)].ticksPerStep; }

void Seq1601::run(bool transportRunning, NoteSink& notes)
{
    const bool on = transportRunning && runEnabled;   // its own START / STOP, under the transport's
    if (!on) {
        stepPending = false;
        if (wasRunning) stop(notes);
        wasRunning = false;
        lastTick = -1;
        stage = -1;
        return;
    }
    wasRunning = true;
    if (stepPending) {   // STEP: one stage on, now, whatever the clock says
        stepPending = false;
        noteFrame = 0;
        enter(stage < 0 ? 0 : advance(stage), notes);
    }
}

void Seq1601::stepAt(std::uint64_t frame, NoteSink& notes)
{
    if (!wasRunning) return;
    if (resetPending) {
        resetPending = false;
        stage = -1;   // this step enters the first stage
    }
    randomSeed = randomSeed * 1664525u + 1013904223u;
    int next = stage < 0 ? 0 : advance(stage);
    // A stage marked on the third bus can send the run back to the first instead.
    if (bus3Mode == Bus3::reset && stage >= 0 && gate(2, gateIndex(0, stage))) next = 0;
    noteFrame = frame;
    enter(next, notes);
    noteFrame = 0;
}

void Seq1601::enter(int newStage, NoteSink& notes)
{
    stage = newStage;
    lastStage = newStage;
    // what is shown follows what is heard: now, or when its frame comes
    if (noteFrame == 0) {
        shownStage = newStage;
        shownLast = newStage;
    } else if (shownCount < static_cast<int>(shownQueue.size())) {
        shownQueue[static_cast<std::size_t>(shownCount++)] = {noteFrame, newStage};
    }
    // Each output with an engine: its note, if its bus is set on this stage. A gated stage
    // strikes its note afresh, as a gate that falls between stages does; an open one lets go.
    for (int r = 0; r < rows; ++r) {
        const Row& out = rowData[static_cast<std::size_t>(r)];
        int& held = sounding[static_cast<std::size_t>(r)];
        int& heldOn = soundingTarget[static_cast<std::size_t>(r)];
        if (held >= 0) {
            notes.noteOffAt(heldOn, held, noteFrame);
            held = -1;
        }
        if (out.target == off || !gate(out.gateBus, gateIndex(r, stage)))
            continue;
        held = quantise(cvAt(r, stage));
        heldOn = out.target;
        notes.noteOnAt(heldOn, held, 100, noteFrame);
    }
}

void Seq1601::update(std::int64_t tick, bool running, NoteSink& notes)
{
    running = running && runEnabled;   // its own START / STOP, under the transport's
    if (resetPending) {
        resetPending = false;
        stage = -1;                     // the next step enters the first stage
    }
    if (!running) {
        stepPending = false;
        if (wasRunning) stop(notes);
        wasRunning = false;
        lastTick = -1;
        stage = -1;
        return;
    }
    if (!wasRunning) {
        wasRunning = true;
        lastTick = tick - 1;
    }

    const int perStep = SynthPattern::divisions[static_cast<std::size_t>(divisionIndex)].ticksPerStep;
    const std::int64_t nowStep = tick / perStep;
    const std::int64_t thenStep = lastTick < 0 ? nowStep - 1 : lastTick / perStep;
    lastTick = tick;
    if (stepPending) {                  // STEP: one stage on, now, whatever the clock says
        stepPending = false;
        enter(stage < 0 ? 0 : advance(stage), notes);
    }
    if (nowStep == thenStep) return;

    const std::int64_t from = std::max(thenStep + 1, nowStep - maxCatchUp);
    for (std::int64_t s = from; s <= nowStep; ++s) {
        randomSeed = randomSeed * 1664525u + 1013904223u;
        int next = stage < 0 ? 0 : advance(stage);
        // A stage marked on the third bus can send the run back to the first instead.
        if (bus3Mode == Bus3::reset && stage >= 0 && gate(2, gateIndex(0, stage))) next = 0;
        enter(next, notes);
    }
}

void Seq1601::stop(NoteSink& notes)
{
    shownStage = -1;
    shownCount = 0;
    for (int r = 0; r < rows; ++r) {
        int& held = sounding[static_cast<std::size_t>(r)];
        if (held >= 0) notes.noteOff(soundingTarget[static_cast<std::size_t>(r)], held);
        held = -1;
    }
}
