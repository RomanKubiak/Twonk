#pragma once

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "ROLL/SynthPattern.hpp"

class Parameter;

/// @file NoteRecorder.hpp
/// @brief Notes from a MIDI controller recorded into the sequencer on screen, in realtime or step
///        by step, one voice or two.
///
/// One sequencer records at a time: the one whose page armed it. The App hands every note the
/// controllers play to @ref rec::Recorder::push; the page, while it is drawn, calls
/// @ref rec::Recorder::run with its @ref rec::Target, which writes them. A page left stops recording.
namespace rec {

enum Mode { off, step, live };

/// @brief A sequencer as the recorder sees it: lanes of steps a note can be put on.
class Target {
public:
    virtual ~Target() = default;
    virtual int steps() const = 0;
    /// @brief How many lanes there are: two or more can be recorded with two voices.
    virtual int lanes() const { return 1; }
    virtual std::string laneName(int lane) const { return std::string(1, static_cast<char>('A' + lane)); }
    /// @brief The step heard now, -1 when it does not run. With @ref exact, how far into it as well.
    virtual double heard() const = 0;
    virtual bool exact() const { return false; }
    virtual double stepSeconds() const { return 0.0; }   ///< a step's length, for one that is exact
    virtual int after(int step) const { return (step + 1) % std::max(1, steps()); }
    /// @brief Recording starts (or changes): ready @p lane, and the one after it with @p duo.
    virtual void prepare(Mode mode, int lane, bool duo) { (void)mode; (void)lane; (void)duo; }
    /// @brief How many notes a step takes when it is recorded polyphonic (0: it is not).
    virtual int chords() const { return 0; }
    /// @brief Recorded polyphonic: what is there stays, and a note goes with it. Told every frame.
    virtual void setPoly(bool on) { (void)on; }
    /// @brief What keeps @p lane from being heard, in capitals for the strip; empty when nothing does.
    virtual std::string mute(int lane) const { (void)lane; return {}; }
    virtual void write(int lane, int step, int note, int velocity) = 0;
    virtual void rest(int lane, int step) = 0;
    /// @brief One gate for all its lanes: a step with one voice plays it on both.
    virtual bool sharedGate() const { return false; }
    /// @brief The note on @p lane written at @p step lasts @p length steps (for one whose notes have lengths).
    virtual bool lengths() const { return false; }
    virtual void setLength(int lane, int step, int length) { (void)lane; (void)step; (void)length; }
    virtual void clear(int lane, bool duo) = 0;   ///< @brief CLEAR: every step of the lanes a rest.
};

/// @brief A note from a controller; @p at on the steady clock, in seconds.
struct Event {
    bool on = false;
    int note = 60, velocity = 100;
    double at = 0.0;
};

/// @brief The recorder. Everything on the UI thread.
class Recorder {
public:
    static Recorder& get();   ///< @brief The app's one.
    static double now();      ///< @brief The steady clock, in seconds.

    /// @brief @p owner ("wasp.1") records in @p mode; off lets go.
    void arm(const std::string& owner, Mode mode);
    Mode mode(const std::string& owner) const { return owner == armed ? how : off; }
    bool active() const { return how != off; }
    bool keyboard = true;   ///< a MIDI controller is listened to (else the strip says there is none)
    const std::string& owner() const { return armed; }
    /// @brief The step the next note goes on, in step mode, for the owner's page to mark; -1 none.
    int cursor(const std::string& owner) const { return mode(owner) == step ? at : -1; }

    static constexpr int most = 10;   ///< voices: fingers
    enum { one = 1, two, poly };
    int count() const { return wanted; }
    void setCount(int voices) { wanted = std::clamp(voices, 1, 3); ready = false; }   ///< @brief @ref one, @ref two or @ref poly.
    bool duo() const { return wanted >= two; }   ///< @brief Two lanes (or more notes, where there can be).
    void setDuo(bool on) { setCount(on ? two : one); }
    /// @brief REALTIME with the transport standing: called by the first key, to start it. The key is
    ///        written where it starts.
    std::function<void()> start;
    int lane() const { return first; }
    void setLane(int lane) { first = lane; ready = false; }

    void push(const Event& e);
    /// @brief The owner's page, every frame it is drawn: the notes since, written.
    void run(const std::string& owner, Target& target, double now);
    /// @brief The App, every frame: a page not drawn for a while records no more.
    void idle(double now);

    // --- step mode's keys -----------------------------------------------------------------------
    void rest(Target& target);   ///< @brief A step without a note, and on.
    void tie(Target& target);    ///< @brief The last notes for a step more.
    void back(Target& target);   ///< @brief The step before, to play again.
    void clear(Target& target);

private:
    struct Voice {
        int note = -1;       ///< what it wrote last, -1 nothing yet
        int step = -1;
        int velocity = 100;
        bool held = false;
        double from = 0.0;   ///< when it was struck
    };
    int laneOf(const Target& target, int voice) const;
    int voices(const Target& target) const;
    void stepOn(Target& target, const Event& e);
    void stepOff(Target& target, const Event& e);
    void writeTake(Target& target);
    void liveOn(Target& target, const Event& e, double now, int step);
    void liveOff(Target& target, const Event& e, double now);
    /// @brief The step nearest what was heard at @p time; -1 when it does not run.
    int nearest(const Target& target, double time, double now) const;
    double secondsAStep(const Target& target) const;
    /// @brief In realtime, a note meant for a step still to come is written once that step sounds:
    ///        it was heard as it was played, and is not struck a second time.
    void put(Target& target, int lane, int step, int note, int velocity);
    void stretch(Target& target, int lane, int step, int length);
    void flush(Target& target, double now);

    std::string armed;
    Mode how = off;
    int wanted = one;
    bool ready = false;
    std::vector<Event> early;         ///< struck while it stood: for the step it starts on
    double earlyAt = 0.0;
    int first = 0;
    int at = 0;                       ///< the cursor
    std::vector<Event> queue;
    std::vector<Event> take;          ///< step mode: the notes of the step being played
    std::vector<int> down;            ///< the keys held
    int lastStep = -1, lastLength = 1;
    std::vector<Event> lastTake;
    std::array<Voice, most> voice;
    struct Waiting { int lane, step, note, velocity, length; double since; };
    std::vector<Waiting> waiting;
    double seen = 0.0;                ///< when its page last ran it
    // the step heard, timed here for a sequencer that only says which it is on
    int heardStep = -1;
    double heardAt = 0.0, interval = 0.0;
};

/// @brief The step sequencer inside the synths (StepSeq), recorded through its parameters: its
///        pages on PITCH are the lanes, the second voice's a page on PITCH 2.
///
/// Recording sets the pitch pages up to hold any note from an octave under the synth's C: RANGE
/// 5 OCT, TRANSPOSE -1 OCT, QUANTIZE SEMI, AMOUNT +100 %; what they played before is kept.
class StepSeqTarget final : public Target {
public:
    /// @param control the parameter of the sequencer's control (StepSeq::Offset).
    /// @param shown the step it is on, -1 none. @param base the note its knob at 0 plays.
    /// @param second the destination that is the second voice's pitch, -1: it has one voice.
    StepSeqTarget(std::function<Parameter*(int)> control, std::function<int()> shown, int base, int second);

    int steps() const override;
    int lanes() const override { return second > 0 ? 2 : 1; }
    std::string laneName(int lane) const override;
    double heard() const override { return static_cast<double>(shown()); }
    int after(int step) const override;
    void prepare(Mode mode, int lane, bool duo) override;
    void write(int lane, int step, int note, int velocity) override;
    void rest(int lane, int step) override;
    bool sharedGate() const override { return true; }
    void clear(int lane, bool duo) override;
    int noteAt(int page, int step) const;   ///< @brief What page @p page plays at @p step (on a pitch).
    int pageOf(int lane) const;             ///< @brief The page of @p lane's pitch, -1 none.

private:
    int get(int control) const;
    void set(int control, float value);
    int takePage(int lane);

    std::function<Parameter*(int)> control;
    std::function<int()> shown;
    int base, second;
};

/// @brief An odyssey voice's piano roll: its lanes are voices, two at most sounding at once.
class RollTarget final : public Target {
public:
    /// @param position the transport's tick now (fractional), below 0 when it stands.
    /// @param duophonic it plays on the board, which sounds the lowest and the highest of a chord.
    RollTarget(SynthPattern& roll, std::function<double()> position, double secondsPerTick, bool duophonic = false);
    int chords() const override { return Recorder::most; }
    void setPoly(bool on) override { poly = on; }
    std::string mute(int) const override { return poly && duophonic ? "THE MIDDLE OF A CHORD, ON ODDY" : ""; }

    int steps() const override;
    int lanes() const override { return 2; }
    std::string laneName(int) const override { return "ONE VOICE"; }
    double heard() const override;
    bool exact() const override { return true; }
    double stepSeconds() const override;
    void write(int lane, int step, int note, int velocity) override;
    void rest(int lane, int step) override;
    bool lengths() const override { return true; }
    void setLength(int lane, int step, int length) override;
    void clear(int lane, bool duo) override;

private:
    SynthPattern& roll;
    std::function<double()> position;
    double secondsPerTick;
    bool duophonic, poly = false;
    void clearStep(int step, const std::function<bool(const SynthPattern::Note&)>& keep);
    struct Kept { int step = -1, pitch = -1; };
    static std::array<Kept, Recorder::most> kept;   ///< each lane's last note, across the frames
};

}  // namespace rec
