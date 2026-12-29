#pragma once

#include "DARKTIME/DarkTime.hpp"
#include "NoteRecorder.hpp"
#include "SCHALTWERK/Schaltwerk.hpp"
#include "SEQ1601/Seq1601.hpp"

/// @file SeqRecord.hpp
/// @brief The note sequencers as the recorder writes them (NoteRecorder.hpp).
namespace rec {

/// @brief A 1601: its rows are the lanes; 16/1, both are one lane of sixteen. Two voices put it on 8/2.
///        A slider reaches a note its row's range does not by the range growing, octave by octave.
class Seq1601Target final : public Target {
public:
    /// @brief Writes into @p seq (not owned).
    explicit Seq1601Target(Seq1601& seq) : seq(seq) {}
    std::string mute(int lane) const override;
    int steps() const override { return seq.length(); }
    int lanes() const override { return 2; }
    std::string laneName(int lane) const override { return seq.mode() == Seq1601::Mode::single ? "1 - 16" : lane == 0 ? "ROW A" : "ROW B"; }
    double heard() const override { return static_cast<double>(seq.currentStage()); }
    void prepare(Mode mode, int lane, bool duo) override;
    void write(int lane, int step, int note, int velocity) override;
    void rest(int lane, int step) override;
    void clear(int lane, bool duo) override;

private:
    void gate(int lane, int step, bool on);
    Seq1601& seq;
};

/// @brief A Schaltwerk: its tracks are the lanes. A step's note is its offset from the track's.
class SchaltwerkTarget final : public Target {
public:
    /// @param sw what is written into (not owned).
    /// @param lane the track that says which step is heard.
    SchaltwerkTarget(Schaltwerk& sw, int lane) : sw(sw), first(lane) {}
    int steps() const override { return Schaltwerk::stepCount; }
    int lanes() const override { return Schaltwerk::trackCount; }
    std::string laneName(int lane) const override { return "TRACK " + std::to_string(lane + 1); }
    double heard() const override { return static_cast<double>(sw.playingStep(first)); }
    int after(int step) const override;
    void prepare(Mode mode, int lane, bool duo) override;
    std::string mute(int lane) const override;
    void write(int lane, int step, int note, int velocity) override { sw.recordStep(lane, step, note, velocity); }
    void rest(int lane, int step) override { sw.recordRest(lane, step); }
    void clear(int lane, bool duo) override;

private:
    Schaltwerk& sw;
    int first;
};

/// @brief A Dark Time, through its parameters: its rows are the lanes; linked 1-16, one lane.
///        Recording puts it on 5V without QUANTIZE, so that a knob reaches five octaves of
///        semitones; what the other steps played, they still do.
class DarkTimeTarget final : public Target {
public:
    /// @brief @p unit says what it plays, @p settings are its parameters, which are written (neither owned); @p lane is the row
    ///        that says which step is heard.
    DarkTimeTarget(const DarkTime& unit, const DarkTime::Settings& settings, int lane) : unit(unit), at(settings), first(lane) {}
    std::string mute(int lane) const override;
    int steps() const override { return unit.linked() == DarkTime::sixteen ? DarkTime::steps : DarkTime::rowSteps; }
    int lanes() const override { return 2; }
    std::string laneName(int lane) const override { return unit.linked() == DarkTime::sixteen ? "1 - 16" : lane == 0 ? "ROW 1-8" : "ROW 9-16"; }
    double heard() const override;
    void prepare(Mode mode, int lane, bool duo) override;
    void write(int lane, int step, int note, int velocity) override;
    void rest(int lane, int step) override;
    void clear(int lane, bool duo) override;

private:
    int stepOf(int lane, int step) const;
    DarkTime now() const;            ///< @brief As the parameters have it this moment.
    void set(int setting, float value);
    void widen(int row, int note);   ///< @brief 5V, no QUANTIZE, and row @p row's root where @p note is in reach.
    const DarkTime& unit;
    const DarkTime::Settings& at;
    int first;
};

}  // namespace rec
