#pragma once

#include "NOTES/NoteRecorder.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <array>
#include <bitset>
#include <cstdint>
#include <string>
#include <vector>

/// @file PolySeq.hpp
/// @brief The step sequencer every synth of the POLY page has: four notes at once, up to 64 steps, each as long as it likes.

/// @brief Four lanes of 64 steps. A note is on a lane from its step for its length; two notes of one lane never overlap, so
///        four sound at once at most. It knows nothing of the synth: it is played on a poly target, whichever is loaded.
///
/// The App pumps it every frame, as it does the keyboards' arpeggiators (KeyArp): what falls due in the next stretch of the
/// audio clock goes out with the frame it is for. The steps are counted on the transport, so a pattern stays on the bar
/// wherever it is switched on; with @ref always it runs on by itself, at the tempo, while the transport stands.
/// UI thread only.
class PolySeq {
public:
    static constexpr int lanes = 4, maxSteps = 64;
    struct Note {
        int pitch = -1;       ///< -1: none starts here
        int length = 1;       ///< in steps
        int velocity = 100;
        bool operator==(const Note& o) const { return pitch == o.pitch && length == o.length && velocity == o.velocity; }
    };
    using Grid = std::array<std::array<Note, maxSteps>, lanes>;
    enum Direction : int { forward, back, pingPong, random, directions };
    static const char* directionName(int d);

    struct Out {
        virtual ~Out() = default;
        virtual void on(int index, int note, int velocity, std::uint64_t frame) = 0;
        virtual void off(int index, int note, std::uint64_t frame) = 0;   ///< frame 0: now
    };

    explicit PolySeq(int index) : index(index) {}
    /// @brief The one of POLY synth @p index (from 0), kept for the program's life.
    static PolySeq& of(int index);
    static std::string capture();       ///< @brief A "polyseq" record for each one not at its defaults, for the session.
    static void resetAll();
    static void restore(const std::string& record);   ///< @brief What follows "polyseq ".
    void reset();

    // --- the settings ------------------------------------------------------------------------------
    bool run = false, always = false;   ///< always: also while the transport stands
    int division = 14 /* 1/16, KeyArp's */, length = 16, direction = forward, transpose = 0;
    float gate = 0.9f;                  ///< how much of a note's last step it sounds; 1: up to the next

    // --- the notes -----------------------------------------------------------------------------------
    const Grid& notes() const { return grid; }
    void setNotes(const Grid& g) { grid = g; }
    bool empty() const;
    /// @brief The step where the note on @p lane that covers @p step starts, -1 none.
    int covering(int lane, int step) const;
    /// @brief The lane of the note @p pitch starting at @p step, -1 none.
    int find(int step, int pitch) const;
    std::vector<int> pitchesAt(int step) const;    ///< @brief What starts at @p step, low to high.
    /// @brief A note on a lane with room for it; where there is none, one held into this step ends there. @return its lane, -1
    ///        when four start here already.
    int put(int step, int pitch, int length, int velocity);
    void erase(int lane, int step) { grid[static_cast<std::size_t>(lane)][static_cast<std::size_t>(step)] = {}; }
    void clearStep(int step);                      ///< @brief What starts here goes, what is held into it ends.
    /// @brief As long as @p length, on another lane when the next note on its own is in the way, else up to it. @return its lane.
    int setLength(int lane, int step, int length);
    /// @brief To another step and lane; what it lands on makes room. @return whether it could.
    bool move(int lane, int step, int toLane, int toStep);
    void shiftPitch(int from, int to, int semitones);   ///< @brief Steps from..to; not at all if one would leave the keys.
    void twice();                                  ///< @brief The pattern again behind itself, up to 64 steps.
    /// @brief Steps @p from to @p to copied out, and into @p at (as much as fits; its own notes there go).
    std::vector<std::pair<int, Note>> copy(int from, int to) const;   ///< (step from @p from, note)
    void paste(const std::vector<std::pair<int, Note>>& what, int steps, int at);

    // --- playing -----------------------------------------------------------------------------------------
    int position(std::int64_t n) const;            ///< @brief The pattern's step at the @p n th step of time.
    void pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line);
    void silence(Out& out);
    /// @brief The step heard now with how far into it, -1 when it stands.
    double heard() const { return playing; }
    double stepSeconds() const { return secondsPerStep; }
    std::bitset<128> sounding() const;

private:
    struct Sounding {
        int lane, step, pitch, sent;   ///< sent: the note that went out, transposed
        double from;                   ///< the tick it started on
    };
    std::string settings() const;
    void apply(const std::string& fields);
    double endOf(const Sounding& s, double ticksPerStep) const;   ///< @brief Its end's tick now: its length may have been changed.
    int index;
    Grid grid{};
    std::vector<Sounding> on;
    bool going = false, onLine = false;
    double doneTo = 0.0;               ///< the tick up to which everything went out
    double ticksPerStep = 0.0;
    TransportLine::Snapshot free{};    ///< the line of its own while the transport stands
    double playing = -1.0, secondsPerStep = 0.125;
};

/// @brief The recorder's hand on it (NoteRecorder.hpp): chords of up to four, with their lengths.
class PolySeqTarget final : public rec::Target {
public:
    explicit PolySeqTarget(PolySeq& seq) : seq(seq) {}
    int steps() const override { return seq.length; }
    int lanes() const override { return 2; }
    std::string laneName(int) const override { return "ONE VOICE"; }
    int chords() const override { return PolySeq::lanes; }
    void setPoly(bool on) override;
    double heard() const override { return seq.heard(); }
    bool exact() const override { return true; }
    double stepSeconds() const override { return seq.stepSeconds(); }
    void write(int lane, int step, int note, int velocity) override;
    void rest(int lane, int step) override;
    bool lengths() const override { return true; }
    void setLength(int lane, int step, int length) override;
    void clear(int lane, bool duo) override;

private:
    PolySeq& seq;
    bool poly = false;
    struct Kept { int step = -1, pitch = -1; };
    static std::array<Kept, rec::Recorder::most> kept;   ///< each voice's last note, across the frames
};
