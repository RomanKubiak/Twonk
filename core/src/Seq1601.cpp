#include "Seq1601.hpp"

#include <algorithm>
#include <cmath>

namespace {

/// The lowest note a pitch row plays, with the slider adding up to two octaves on top.
constexpr int baseNote = 36;          // C2
constexpr int pitchRangeSemitones = 24;

/// Walking more stages than this after a stall is pointless - just resync.
constexpr std::int64_t maxCatchUp = 16;

/// Entries ahead of the parameters in the destination list.
constexpr int fixedDestinations = 4;

/// The panel module a parameter belongs to, as a prefix for its label. Empty where the
/// label already says it ("AR ATK", "S&H SRC", "CH RATE", "MASTER").
const char* moduleOf(odyssey::Param id)
{
    using odyssey::Param;
    switch (id) {
        case Param::vco1Tune: case Param::vco1Oct: case Param::vco1Wave:
        case Param::vco1Mix: case Param::vco1Pw:
            return "VCO1";
        case Param::vco2Tune: case Param::vco2Oct: case Param::vco2Wave: case Param::vco2Mix:
        case Param::vco2Pw: case Param::vco2Sync: case Param::vco2Lfo:
            return "VCO2";
        case Param::mixVco1: case Param::mixVco2: case Param::subLevel: case Param::ring:
            return "MIX";
        case Param::noise: case Param::noisePink:
            return "NOISE";
        case Param::cutoff: case Param::reso: case Param::kbdTrack: case Param::hpf:
            return "VCF";
        case Param::adsrA: case Param::adsrD: case Param::adsrS: case Param::adsrR:
            return "ADSR";
        case Param::lfoRate: case Param::lfoSync: case Param::lfoDiv: case Param::lfoWave:
            return "LFO";
        case Param::shLag:
            return "S&H";
        case Param::driveModel: case Param::driveAmt: case Param::driveTone: case Param::driveLevel:
            return "DRIVE";
        case Param::outRoute: case Param::outLevel: case Param::outPan:
            return "OUT";
        case Param::sendChorus: case Param::sendDelay:
            return "SEND";
        default:
            return "";
    }
}

}  // namespace

int Seq1601::destinationCount()
{
    return fixedDestinations + static_cast<int>(odyssey::paramInfoCount);
}

std::string Seq1601::destinationName(int index)
{
    switch (index) {
        case 0: return "OFF";
        case 1: return "PITCH";
        case 2: return "VCO1 PITCH";
        case 3: return "VCO2 PITCH";
        default: break;
    }
    const int at = std::clamp(index - fixedDestinations, 0, static_cast<int>(odyssey::paramInfoCount) - 1);
    const odyssey::ParamInfo& info = odyssey::paramInfoTable[static_cast<std::size_t>(at)];
    const std::string module = moduleOf(info.id);
    const std::string label = info.label;
    if (module.empty() || label.rfind(module, 0) == 0) return label;   // "DRIVE", "VCF TYPE"
    return module + " " + label;
}

int Seq1601::destinationOf(const Row& row)
{
    switch (row.dest) {
        case Dest::off: return 0;
        case Dest::pitch: return 1;
        case Dest::vco1Pitch: return 2;
        case Dest::vco2Pitch: return 3;
        case Dest::param: break;
    }
    return fixedDestinations + std::clamp(row.param, 0, static_cast<int>(odyssey::paramInfoCount) - 1);
}

void Seq1601::setDestination(Row& row, int index)
{
    index = std::clamp(index, 0, destinationCount() - 1);
    switch (index) {
        case 0: row.dest = Dest::off; return;
        case 1: row.dest = Dest::pitch; return;
        case 2: row.dest = Dest::vco1Pitch; return;
        case 3: row.dest = Dest::vco2Pitch; return;
        default: break;
    }
    row.dest = Dest::param;
    row.param = index - fixedDestinations;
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

int Seq1601::semitonesAt(int row) const
{
    const float cv = cvAt(row, std::max(0, stage));
    return static_cast<int>(cv * static_cast<float>(pitchRangeSemitones) + 0.5f);
}

void Seq1601::sendOscillator(bool second, int semitones, OdysseyLink& link, const SynthPatches& patches)
{
    // The board plays note + TUNE + 12 * OCT, so the row's semitones go on top of what
    // the patch has there - its detune included - split back into a whole octave and
    // the rest. Past what the two knobs reach (+-12 and +-2 octaves) it stops.
    const odyssey::Param tuneId = second ? odyssey::Param::vco2Tune : odyssey::Param::vco1Tune;
    const odyssey::Param octId = second ? odyssey::Param::vco2Oct : odyssey::Param::vco1Oct;
    const odyssey::ParamInfo& tuneInfo = *odyssey::paramInfo(tuneId);
    const odyssey::ParamInfo& octInfo = *odyssey::paramInfo(octId);
    const float tune = odyssey::paramToValue(tuneInfo, patches.raw(targetVoice, tuneId));
    const int octave = static_cast<int>(std::lround(odyssey::paramToValue(octInfo, patches.raw(targetVoice, octId))));
    const float total = tune + 12.0f * static_cast<float>(octave) + static_cast<float>(semitones);

    const int newOctave = std::clamp(static_cast<int>(std::lround(total / 12.0f)), -2, 2);
    const float newTune = std::clamp(total - 12.0f * static_cast<float>(newOctave), -12.0f, 12.0f);
    // A quarter octave towards the sign, so a board that truncates the switch rather
    // than rounding it (firmware before the fix) still lands on the right one.
    const float octSent = static_cast<float>(newOctave) +
                          (newOctave > 0 ? 0.25f : (newOctave < 0 ? -0.25f : 0.0f));
    link.setParam(targetVoice, octId, odyssey::paramFromValue(octInfo, octSent));
    link.setParam(targetVoice, tuneId, odyssey::paramFromValue(tuneInfo, newTune));
}

void Seq1601::sendRow(int index, OdysseyLink& link, const SynthPatches& patches)
{
    const Row& r = rowData[static_cast<std::size_t>(index)];
    if (r.dest == Dest::vco1Pitch || r.dest == Dest::vco2Pitch) {
        sendOscillator(r.dest == Dest::vco2Pitch, semitonesAt(index), link, patches);
        return;
    }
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
    if (r.dest == Dest::vco1Pitch || r.dest == Dest::vco2Pitch) {
        const bool second = r.dest == Dest::vco2Pitch;
        for (const odyssey::Param id : {second ? odyssey::Param::vco2Tune : odyssey::Param::vco1Tune,
                                        second ? odyssey::Param::vco2Oct : odyssey::Param::vco1Oct})
            link.setParam(targetVoice, id, patches.raw(targetVoice, id));
        return;
    }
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
    // With none, a row on one oscillator's pitch gates it instead: the note is the
    // base, and the oscillator rows (already sent above) carry the lines.
    const auto rowWith = [this](auto wanted) {
        for (int i = 0; i < rows; ++i)
            if (wanted(rowData[static_cast<std::size_t>(i)].dest)) return i;
        return -1;
    };
    int pitchRow = rowWith([](Dest d) { return d == Dest::pitch; });
    const bool fromOscillators = pitchRow < 0;
    if (fromOscillators)
        pitchRow = rowWith([](Dest d) { return d == Dest::vco1Pitch || d == Dest::vco2Pitch; });
    const bool wantNote = pitchRow >= 0 && gate(gateBus, gateIndex(pitchRow, stage));

    // Release what is sounding first: a stage is a new note even at the same pitch,
    // which is how a step sequencer articulates.
    if (soundingNote >= 0) {
        link.noteOff(targetVoice, soundingNote);
        soundingNote = -1;
    }
    if (!wantNote) return;
    const int semis = fromOscillators ? 0 : semitonesAt(pitchRow);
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
