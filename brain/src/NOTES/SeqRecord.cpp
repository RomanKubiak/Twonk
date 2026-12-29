#include "SeqRecord.hpp"

#include "CORE/Parameters.hpp"

#include <algorithm>
#include <array>

/// @file SeqRecord.cpp
/// @brief Notes written into the 1601, the Schaltwerk and the Dark Time.
namespace rec {

// ---------------------------------------------------------------- the 1601

void Seq1601Target::gate(int lane, int step, bool on)
{
    if (seq.mode() == Seq1601::Mode::single) {   // one run of sixteen for both outputs: the gates of both
        for (int r = 0; r < Seq1601::rows; ++r) seq.setGate(seq.row(r).gateBus, step, on);
        return;
    }
    lane = std::clamp(lane, 0, Seq1601::rows - 1);
    seq.setGate(seq.row(lane).gateBus, lane * Seq1601::rowStages + step, on);
}

std::string Seq1601Target::mute(int lane) const
{
    if (!seq.enabled()) return "RUN IS OFF";
    if (seq.mode() == Seq1601::Mode::single) return seq.row(0).target == Seq1601::off && seq.row(1).target == Seq1601::off ? "BOTH OUTPUTS ARE OFF" : "";
    return seq.row(lane).target == Seq1601::off ? (lane == 0 ? "OUTPUT A IS OFF" : "OUTPUT B IS OFF") : "";
}

void Seq1601Target::prepare(Mode mode, int, bool duo)
{
    if (mode == live) seq.setEnabled(true);   // in time with it: it has to run
    if (duo && seq.mode() == Seq1601::Mode::single) {
        seq.setMode(Seq1601::Mode::split);
        seq.setLength(Seq1601::rowStages);
    }
}

void Seq1601Target::write(int lane, int step, int note, int)
{
    if (step < 0 || step >= seq.maxLength()) return;
    if (seq.mode() == Seq1601::Mode::single) {
        // both outputs read all sixteen sliders, each in its own range: made the same
        for (int r = 0; r < Seq1601::rows; ++r) seq.reach(r, note);
        const int low = std::min(seq.row(0).low, seq.row(1).low);
        const int top = std::max(seq.row(0).low + seq.row(0).span, seq.row(1).low + seq.row(1).span);
        for (int r = 0; r < Seq1601::rows; ++r)
            if (seq.row(r).low != low || seq.row(r).span != top - low) seq.setRange(r, low, top - low);
        seq.setNote(step / Seq1601::rowStages, step % Seq1601::rowStages, note);
    } else {
        seq.setNote(std::clamp(lane, 0, Seq1601::rows - 1), step, note);
    }
    gate(lane, step, true);
}

void Seq1601Target::rest(int lane, int step) { gate(lane, step, false); }

void Seq1601Target::clear(int lane, bool duo)
{
    for (int s = 0; s < seq.maxLength(); ++s) {
        gate(lane, s, false);
        if (duo) gate(1 - lane, s, false);
    }
}

// ---------------------------------------------------------------- the Schaltwerk

int SchaltwerkTarget::after(int step) const
{
    const Schaltwerk::Track& t = sw.editView().track[static_cast<std::size_t>(std::clamp(first, 0, Schaltwerk::trackCount - 1))];
    return step + 1 > t.end - 1 || step + 1 < t.start - 1 ? t.start - 1 : step + 1;
}

void SchaltwerkTarget::prepare(Mode mode, int, bool)
{
    if (mode == live && !sw.running()) sw.pressStart();
}

std::string SchaltwerkTarget::mute(int lane) const
{
    const Schaltwerk::Track& t = sw.editView().track[static_cast<std::size_t>(std::clamp(lane, 0, Schaltwerk::trackCount - 1))];
    const std::string track = "TRACK " + std::to_string(lane + 1);
    return t.target == Seq1601::off ? track + " PLAYS NOTHING: Chn Event" : !t.on ? track + " IS NOT ON" : !sw.running() ? "STOPPED: Start" : "";
}

void SchaltwerkTarget::clear(int lane, bool duo)
{
    for (int s = 0; s < Schaltwerk::stepCount; ++s) {
        sw.recordRest(lane, s);
        if (duo) sw.recordRest(lane + 1, s);
    }
}

// ---------------------------------------------------------------- the Dark Time

double DarkTimeTarget::heard() const
{
    const bool linked = unit.linked() == DarkTime::sixteen;
    const int s = unit.shownStep(linked ? 0 : std::clamp(first, 0, 1));
    return s < 0 ? -1.0 : static_cast<double>(linked ? s : s % DarkTime::rowSteps);
}

int DarkTimeTarget::stepOf(int lane, int step) const
{
    return std::clamp(now().linked() == DarkTime::sixteen ? step : std::clamp(lane, 0, 1) * DarkTime::rowSteps + step, 0, DarkTime::steps - 1);
}

DarkTime DarkTimeTarget::now() const
{
    DarkTime d;
    d.read(at);
    return d;
}

void DarkTimeTarget::set(int setting, float value)
{
    if (Parameter* q = at[static_cast<std::size_t>(setting)]) q->set(value);
}

std::string DarkTimeTarget::mute(int lane) const
{
    if (!unit.running()) return "STOPPED: Start/Stop";
    const int row = unit.linked() == DarkTime::sixteen ? 0 : lane;
    return unit.target(row) == Seq1601::off ? (row == 0 ? "1-8 PLAYS OFF" : "9-16 PLAYS OFF") : "";
}

void DarkTimeTarget::prepare(Mode mode, int, bool duo)
{
    if (mode == live) set(DarkTime::sRun, 1.0f);
    if (duo) set(DarkTime::sLink, static_cast<float>(DarkTime::twoRows));
    const DarkTime was = now();
    for (int row = 0; row < DarkTime::rows; ++row) widen(row, was.rootOf(row));
}

void DarkTimeTarget::widen(int row, int note)
{
    constexpr int travel = 60;   // 5V
    const DarkTime was = now();
    const bool linked = was.linked() == DarkTime::sixteen;
    std::array<int, DarkTime::steps> notes{};
    for (int s = 0; s < DarkTime::steps; ++s) notes[static_cast<std::size_t>(s)] = was.noteOf(s);
    // each row's root as low as its notes ask for, by octaves
    std::array<int, DarkTime::rows> root{};
    for (int r = 0; r < DarkTime::rows; ++r) {
        const Parameter* q = at[static_cast<std::size_t>(DarkTime::sRootA + r)];
        root[static_cast<std::size_t>(r)] = q ? q->intValue() : 36;
    }
    const auto under = [](int& to, int lowest) {
        while (to > lowest && to > 0) to = std::max(0, to - 12);
    };
    for (int s = 0; s < DarkTime::steps; ++s) under(root[static_cast<std::size_t>(linked ? 0 : s / DarkTime::rowSteps)], notes[static_cast<std::size_t>(s)]);
    int& mine = root[static_cast<std::size_t>(linked ? 0 : row)];
    under(mine, note);
    while (note > mine + travel) mine += 12;   // out of reach above: the row goes up, its lowest steps by octaves with it
    set(DarkTime::sRange, 2.0f);
    set(DarkTime::sQuant, 0.0f);
    set(DarkTime::sTransA, 1.0f);
    set(DarkTime::sTransB, 1.0f);
    for (int r = 0; r < (linked ? 1 : DarkTime::rows); ++r) set(DarkTime::sRootA + r, static_cast<float>(root[static_cast<std::size_t>(r)]));
    for (int s = 0; s < DarkTime::steps; ++s) {
        const int base = root[static_cast<std::size_t>(linked ? 0 : s / DarkTime::rowSteps)];
        int n = notes[static_cast<std::size_t>(s)];
        while (n < base) n += 12;
        while (n > base + travel) n -= 12;
        set(DarkTime::sKnob + s, static_cast<float>(n - base) / static_cast<float>(travel));
    }
}

void DarkTimeTarget::write(int lane, int step, int note, int)
{
    const int s = stepOf(lane, step), row = s / DarkTime::rowSteps;
    int base = now().rootOf(row);
    if (note < base || note > base + 60) {
        widen(row, note);
        base = now().rootOf(row);
    }
    set(DarkTime::sKnob + s, static_cast<float>(std::clamp(note - base, 0, 60)) / 60.0f);
    set(DarkTime::sPad + s, static_cast<float>(DarkTime::padOn));
}

void DarkTimeTarget::rest(int lane, int step) { set(DarkTime::sPad + stepOf(lane, step), static_cast<float>(DarkTime::padOff)); }

void DarkTimeTarget::clear(int lane, bool duo)
{
    for (int s = 0; s < steps(); ++s) {
        rest(lane, s);
        if (duo) rest(1 - lane, s);
    }
}

}  // namespace rec
