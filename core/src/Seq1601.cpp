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
    gates[0].fill(true);              // bus A on throughout, which is the useful default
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
    if (bus < 0 || bus >= gateBuses || stageIndex < 0 || stageIndex >= stages) return false;
    return gates[static_cast<std::size_t>(bus)][static_cast<std::size_t>(stageIndex)];
}

void Seq1601::setGate(int bus, int stageIndex, bool on)
{
    if (bus < 0 || bus >= gateBuses || stageIndex < 0 || stageIndex >= stages) return;
    gates[static_cast<std::size_t>(bus)][static_cast<std::size_t>(stageIndex)] = on;
}

void Seq1601::setLength(int value) { steps = std::clamp(value, 1, stages); }

void Seq1601::setDivision(int index)
{
    divisionIndex = std::clamp(index, 0, static_cast<int>(SynthPattern::divisions.size()) - 1);
}

void Seq1601::setNoteGateBus(int bus) { gateBus = std::clamp(bus, 0, gateBuses - 1); }

void Seq1601::setVoice(int index) { targetVoice = std::clamp(index, 0, SynthPatches::voiceCount - 1); }

int Seq1601::noteFor(int stageIndex) const
{
    if (stageIndex < 0 || stageIndex >= stages) return -1;
    const float cv = rowData[0].cv[static_cast<std::size_t>(stageIndex)];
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
    const float cv = r.cv[static_cast<std::size_t>(std::max(0, stage))];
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
    const bool wantNote = rowData[0].dest == Dest::pitch && gate(gateBus, stage);

    // Release what is sounding first: a stage is a new note even at the same pitch,
    // which is how a step sequencer articulates.
    if (soundingNote >= 0) {
        link.noteOff(targetVoice, soundingNote);
        soundingNote = -1;
    }
    if (!wantNote) return;
    const int note = noteFor(stage);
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
    for (std::int64_t s = from; s <= nowStep; ++s)
        enter(static_cast<int>(s % steps), link, patches);
}

void Seq1601::stop(OdysseyLink& link, const SynthPatches& patches)
{
    if (soundingNote >= 0) {
        link.noteOff(targetVoice, soundingNote);
        soundingNote = -1;
    }
    for (int i = 0; i < rows; ++i) restoreRow(i, link, patches);
}
