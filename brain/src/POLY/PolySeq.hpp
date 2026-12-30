#pragma once

#include "NOTES/NoteRecorder.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <array>
#include <bitset>
#include <cstdint>
#include <string>
#include <vector>

/// @file PolySeq.hpp
/// @brief The step sequencer every synth of the POLY page, every chip of the CHIP page and every clip of notes has: four
///        notes at once, up to 64 steps, each as long as it likes.

/// @brief Four lanes of 64 steps. A note is on a lane from its step for its length; two notes of one lane never overlap, so
///        four sound at once at most. It knows nothing of the synth: it is played on a poly target, whichever is loaded.
///
/// The App pumps it every frame, as it does the keyboards' arpeggiators (KeyArp): what falls due in the next stretch of the
/// audio clock goes out with the frame it is for. The steps are counted on the transport, so a pattern stays on the bar
/// wherever it is switched on; with @ref always it runs on by itself, at the tempo, while the transport stands.
/// UI thread only.
class PolySeq {
public:
    static constexpr int lanes = 4, maxSteps = 64;   ///< notes at once, and the longest pattern
    /// @brief What starts at a step of a lane.
    struct Note {
        int pitch = -1;       ///< -1: none starts here
        int length = 1;       ///< in steps
        int velocity = 100;   ///< MIDI, 1..127
        bool operator==(const Note& o) const { return pitch == o.pitch && length == o.length && velocity == o.velocity; }   ///< the same pitch, length and velocity
    };
    using Grid = std::array<std::array<Note, maxSteps>, lanes>;   ///< by lane, then by step
    /// @brief The way through the pattern. Ping-pong plays both ends twice; random is the same each time the transport is there.
    enum Direction : int { forward, back, pingPong, random, directions };
    static const char* directionName(int d);   ///< "PINGPONG", for the screen and the session

    /// @brief Where its notes go. @c index: its own (@ref target has whose it is).
    struct Out {
        virtual ~Out() = default;
        virtual void on(int index, int note, int velocity, std::uint64_t frame) = 0;   ///< as it is to sound, transposed; frame 0: now
        virtual void off(int index, int note, std::uint64_t frame) = 0;   ///< frame 0: now
    };

    explicit PolySeq(int index) : index(index) {}   ///< a pattern on its own; the synths' are had from @ref of
    static constexpr int polys = 4, chips = 8, count = polys + chips;   ///< the devices' own: the POLY synths', then the CHIP slots'
    /// @brief The one of device @p index (from 0: a POLY synth's, from @ref polys on a CHIP slot's), kept for the program's life.
    static PolySeq& of(int index);
    static int target(int index);           ///< what device @p index is as a Seq1601::Target
    static std::string owner(int index);    ///< @brief "poly.1", "chip.3": its parameters', and the recorder's name for it.
    std::string settings() const;                 ///< all of it in one line without a newline
    void apply(const std::string& fields);        ///< @brief @ref settings back; what is not said is as new.
    static std::string capture();       ///< @brief A "polyseq" (or "chipseq") record for each one not at its defaults, for the session.
    static void resetAll();             ///< every one's pattern and settings as new, before a session's records
    static void restore(const std::string& record, bool chip = false);   ///< @brief What follows "polyseq ", or "chipseq ".
    void reset();   ///< no notes, the settings at their defaults

    // --- the settings ------------------------------------------------------------------------------
    bool run = false, always = false;   ///< run: SEQ is on; always: also while the transport stands
    /// @brief A step's length (KeyArp::divisionName), the pattern's in steps (1..64), a @ref Direction, semitones (-48..48).
    int division = 14 /* 1/16, KeyArp's */, length = 16, direction = forward, transpose = 0;
    float gate = 0.9f;                  ///< how much of a note's last step it sounds; 1: up to the next

    // --- the notes -----------------------------------------------------------------------------------
    const Grid& notes() const { return grid; }   ///< what is written, past the length too
    void setNotes(const Grid& g) { grid = g; }   ///< all of it at once (UNDO); it is taken as it is
    bool empty() const;   ///< no note anywhere, past the length neither
    /// @brief The step where the note on @p lane that covers @p step starts, -1 none.
    int covering(int lane, int step) const;
    /// @brief The lane of the note @p pitch starting at @p step, -1 none.
    int find(int step, int pitch) const;
    std::vector<int> pitchesAt(int step) const;    ///< @brief What starts at @p step, low to high.
    /// @brief A note on a lane with room for it; where there is none, one held into this step ends there. @return its lane, -1
    ///        when four start here already.
    int put(int step, int pitch, int length, int velocity);
    void erase(int lane, int step) { grid[static_cast<std::size_t>(lane)][static_cast<std::size_t>(step)] = {}; }   ///< the note that starts there
    void clearStep(int step);                      ///< @brief What starts here goes, what is held into it ends.
    /// @brief As long as @p length, on another lane when the next note on its own is in the way, else up to it. @return its lane.
    int setLength(int lane, int step, int length);
    /// @brief To another step and lane; what it lands on makes room. @return whether it could.
    bool move(int lane, int step, int toLane, int toStep);
    void shiftPitch(int from, int to, int semitones);   ///< @brief Steps from..to; not at all if one would leave the keys.
    void twice();                                  ///< @brief The pattern again behind itself, up to 64 steps.
    /// @brief Steps @p from to @p to copied out, and into @p at (as much as fits; its own notes there go).
    std::vector<std::pair<int, Note>> copy(int from, int to) const;   ///< (step from @p from, note)
    void paste(const std::vector<std::pair<int, Note>>& what, int steps, int at);   ///< @p steps: how many are cleared for it

    // --- playing -----------------------------------------------------------------------------------------
    int position(std::int64_t n) const;            ///< @brief The pattern's step at the @p n th step of time.
    /// @brief Play what falls due up to frame @p horizon (the audio clock at @p now), on @p line while it runs. Every frame.
    void pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line);
    /// @brief Everything it has on let go of at @p frame (0: now); it starts afresh at the next @ref pump.
    void silence(Out& out, std::uint64_t frame = 0);
    /// @brief The step heard now with how far into it, -1 when it stands.
    double heard() const { return playing; }
    double stepSeconds() const { return secondsPerStep; }   ///< a step's length when it was last played
    std::bitset<128> sounding() const;   ///< the notes it has on, transposed, to light on the keys

private:
    struct Sounding {
        int lane, step, pitch, sent;   ///< sent: the note that went out, transposed
        double from;                   ///< the tick it started on
    };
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
    /// @brief Writes into @p seq (not owned).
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
