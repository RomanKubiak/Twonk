#include "Seq1601.hpp"

#include <algorithm>

namespace {

/// The lowest note a pitch row plays, with the slider adding up to two octaves on top.
constexpr int baseNote = 36;          // C2
constexpr int pitchRangeSemitones = 24;

/// Walking more stages than this after a stall is pointless - just resync.
constexpr std::int64_t maxCatchUp = 16;

}  // namespace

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
    // Each slider has its own gates. In 16/1 the run is A then B, so the position is
    // already the slider; in 8/2 the rows run side by side and row B's are the upper eight.
    if (runMode == Mode::single) return std::clamp(position, 0, allStages - 1);
    return std::clamp(row * rowStages + position, 0, allStages - 1);
}

float Seq1601::cvAt(int row, int position) const
{
    if (runMode == Mode::single) {
        const int at = std::clamp(position, 0, allStages - 1);
        return rowData[static_cast<std::size_t>(at / rowStages)]
                   .cv[static_cast<std::size_t>(at % rowStages)];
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
        // a plain xorshift: nothing here needs a better random than that
        std::uint32_t s = randomSeed;
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return static_cast<int>(s % static_cast<std::uint32_t>(steps));
    }
    int next = (from + 1) % steps;
    if (bus3Mode != Bus3::skip) return next;
    // Step over any stage the third bus marks, but never loop for ever doing it.
    for (int guard = 0; guard < steps; ++guard) {
        if (!gate(2, gateIndex(0, next))) return next;
        next = (next + 1) % steps;
    }
    return from;                    // every stage is skipped: stay put
}

Seq1601::Row& Seq1601::row(int index)
{
    return rowData[static_cast<std::size_t>(std::clamp(index, 0, rows - 1))];
}

const Seq1601::Row& Seq1601::row(int index) const
{
    return rowData[static_cast<std::size_t>(std::clamp(index, 0, rows - 1))];
}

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

void Seq1601::setNoteGateBus(int bus) { gateBus = std::clamp(bus, 0, gateBuses - 1); }

void Seq1601::setVoice(int index) { targetVoice = std::clamp(index, 0, SynthPatches::voiceCount - 1); }

int Seq1601::noteFor(int row, int column) const
{
    if (row < 0 || row >= rows || column < 0 || column >= rowStages) return -1;
    const float cv = rowData[static_cast<std::size_t>(row)].cv[static_cast<std::size_t>(column)];
    const int semis = static_cast<int>(cv * static_cast<float>(pitchRangeSemitones) + 0.5f);
    return std::clamp(baseNote + semis + transpose, 0, 127);
}

void Seq1601::sendRow(int index, OdysseyLink& link, const SynthPatches& patches)
{
    const Row& r = rowData[static_cast<std::size_t>(index)];
    if (r.dest != Dest::param) return;
    if (r.param < 0 || r.param >= static_cast<int>(odyssey::paramInfoCount)) return;

    // The row offsets what the patch holds rather than replacing it, so the panel stays
    // the sound and this stays a modulation. The stored patch is untouched: only what the
    // board is told changes.
    const odyssey::Param id = odyssey::paramInfoTable[static_cast<std::size_t>(r.param)].id;
    const float base = static_cast<float>(patches.raw(targetVoice, id)) / 65535.0f;
    const float cv = cvAt(index, std::max(0, stage));
    const float out = std::clamp(base + (cv - 0.5f) * 2.0f * r.amount, 0.0f, 1.0f);
    link.setParam(targetVoice, id, static_cast<std::uint16_t>(out * 65535.0f));
}

void Seq1601::restoreRow(int index, OdysseyLink& link, const SynthPatches& patches)
{
    const Row& r = rowData[static_cast<std::size_t>(index)];
    if (r.dest != Dest::param) return;
    if (r.param < 0 || r.param >= static_cast<int>(odyssey::paramInfoCount)) return;
    const odyssey::Param id = odyssey::paramInfoTable[static_cast<std::size_t>(r.param)].id;
    link.setParam(targetVoice, id, patches.raw(targetVoice, id));
}

void Seq1601::enter(int newStage, OdysseyLink& link, const SynthPatches& patches)
{
    stage = newStage;

    for (int i = 0; i < rows; ++i) sendRow(i, link, patches);

    if (!notesFromSeq) return;
    // Whichever row is set to pitch provides the note, and its own gate decides it.
    const int pitchRow = rowData[0].dest == Dest::pitch ? 0
                       : (rowData[1].dest == Dest::pitch ? 1 : -1);
    const bool wantNote = pitchRow >= 0 && gate(gateBus, gateIndex(pitchRow, stage));

    // Release what is sounding first: a stage is a new note even at the same pitch,
    // which is how a step sequencer articulates.
    if (soundingNote >= 0) {
        link.noteOff(targetVoice, soundingNote);
        soundingNote = -1;
    }
    if (!wantNote) return;
    const float cv = cvAt(pitchRow, stage);
    const int semis = static_cast<int>(cv * static_cast<float>(pitchRangeSemitones) + 0.5f);
    const int note = std::clamp(baseNote + semis + transpose, 0, 127);
    link.noteOn(targetVoice, note, 100);
    soundingNote = note;
}

void Seq1601::update(std::int64_t tick, bool running, OdysseyLink& link, const SynthPatches& patches)
{
    if (!running) {
        if (wasRunning) stop(link, patches);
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
    if (nowStep == thenStep) return;

    const std::int64_t from = std::max(thenStep + 1, nowStep - maxCatchUp);
    for (std::int64_t s = from; s <= nowStep; ++s) {
        randomSeed = randomSeed * 1664525u + 1013904223u;
        int next = stage < 0 ? 0 : advance(stage);
        // A stage marked on the third bus can send the run back to the first instead.
        if (bus3Mode == Bus3::reset && stage >= 0 && gate(2, gateIndex(0, stage))) next = 0;
        enter(next, link, patches);
    }
}

void Seq1601::stop(OdysseyLink& link, const SynthPatches& patches)
{
    if (soundingNote >= 0) {
        link.noteOff(targetVoice, soundingNote);
        soundingNote = -1;
    }
    for (int i = 0; i < rows; ++i) restoreRow(i, link, patches);
}
