#pragma once

#include "CORE/Few.hpp"
#include "SEQ1601/Seq1601.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

/// @file KeyTrigger.hpp
/// @brief A note sequencer (a 1601, a Schaltwerk, a HIVE, a Dark Time) started, stopped and
///        transposed from a MIDI keyboard, in time with the transport.

/// @brief Which keys start what, and what is started.
///
/// A sequencer has **lanes** (a 1601's and a Dark Time's rows, a Schaltwerk's tracks, a HIVE's
/// octagons). With KEYS on it plays only what a key has started: all its lanes together (ALL), or
/// each lane with a key of its own, from FIRST up (EACH). A start waits for the next boundary of
/// QUANTIZE; a key struck a little after one still starts on it, and what it missed is caught up.
/// GATE plays while the key is held, LATCH until it is struck again, ONCE one time through. RESTART
/// starts from the first step, RUN ON comes in where the sequencer would be by now. With TRANSPOSE
/// the key moves the notes by its distance from ZERO: in ALL the key that plays, in EACH the keys
/// that are no lane's.
///
/// It is plain memory: it goes to the sequencer's cell and back inside the sequencer.
class KeyTrigger {
public:
    static constexpr int maxLanes = 8;   ///< the most lanes a sequencer can have
    /// @brief What a key does: nothing, play while it is held, play until it is struck again, play once through.
    enum Mode : int { off, gate, latch, once, modeCount };
    static constexpr int quantizeCount = 7;   ///< OFF, 1/16 to 1/2, 1 BAR, 2 BARS
    static const char* modeName(int mode);   ///< "LATCH"
    static const char* quantizeName(int quantize);   ///< "1/16"
    static int quantizeTicks(int quantize);   ///< the boundary's spacing in transport ticks, 0: at once

    // --- the settings -------------------------------------------------------------------------
    int mode = off;   ///< a @ref Mode
    int quantize = 1;          ///< its place in the list, 1: 1/16
    bool runOn = false;        ///< RUN ON, else RESTART
    bool each = false;         ///< a key for each lane, else one key for all
    bool transpose = true;     ///< a key moves the notes, by its distance from @ref zero
    int zero = 60;             ///< the key that does not transpose
    int first = 36;            ///< EACH: lane 1's key, the others' after it
    int channel = 0;           ///< 1-16 (0: any)
    bool always = false;       ///< it hears the keyboard on every page, else on its own only
    std::string save() const;             ///< @brief The settings in one line of numbers.
    void load(const std::string& line);   ///< @brief Back again; what is not there stays.

    // --- the keyboard ---------------------------------------------------------------------------
    /// @brief A key, struck or let go at tick @p at (now); @p next is the next tick to be played,
    ///        @p lanes how many the sequencer has now. Without a mode it does nothing.
    void key(bool on, int note, double at, std::int64_t next, int lanes);
    void letGo();              ///< @brief Nothing started, nothing held.

    // --- the sequencer --------------------------------------------------------------------------
    bool active() const { return mode != off; }   ///< the keys are used: without one started it plays nothing
    /// @brief The transport stands: what is latched or held starts with it again.
    void rewind();
    /// @brief The transport starts at tick @p tick.
    void ready(std::int64_t tick);
    /// @brief Which lanes stop and start at a tick.
    struct Change {
        std::uint32_t started = 0, stopped = 0;   ///< bit per lane; one started again is in both
        std::array<std::int64_t, maxLanes> origin{};   ///< the tick a started lane starts from: this one, or one just gone
    };
    /// @brief What changes at tick @p tick.
    Change at(std::int64_t tick);
    /// @brief ONCE: lane @p lane stops at tick @p tick.
    void endAt(int lane, std::int64_t tick) { lane_[static_cast<std::size_t>(lane)].stop = tick; }
    std::uint32_t playing() const { return on; }   ///< bit per lane: started and not stopped, as of the last tick asked for
    bool pending(int lane) const { return lane_[static_cast<std::size_t>(lane)].start != never; }   ///< a start is waiting for its boundary, or for the transport
    int semitones() const { return active() && transpose ? shift : 0; }   ///< what the notes are moved by now

private:
    static constexpr std::int64_t never = INT64_MAX;
    static constexpr std::int64_t withTransport = -1;   ///< starts when it does
    struct Lane {
        std::int64_t start = never, stop = never;
        int key = -1;          ///< the key that started it
    };
    std::int64_t boundary(double at, std::int64_t next) const;
    std::uint32_t laneBit(int k) const { return std::uint32_t{1} << k; }
    void strike(std::uint32_t lanes, int note, double at, std::int64_t next);
    void lift(std::uint32_t lanes, std::int64_t next);

    std::array<Lane, maxLanes> lane_{};
    std::uint32_t on = 0;
    int shift = 0;
    bool standing = true;      ///< the transport does
    Few<int, 16> held;         ///< ALL: the keys down, the last struck last
};

/// @brief A note a lane has on.
struct SoundingNote {
    int target = 0, note = 0, sent = 0, lane = 0;   ///< note: as the sequencer asked for it; sent: as it went out, transposed
};
using SoundingNotes = Few<SoundingNote, 64>;   ///< in the order they were struck

/// @brief What a sequencer plays through: its lanes muted and transposed as the keys say, and the
///        notes they hold known, so that a lane can be let go of.
class LaneSink final : public Seq1601::NoteSink {
public:
    /// @brief Passes on to @p to and keeps what is on in @p sounding (neither owned; both outlive it).
    LaneSink(Seq1601::NoteSink& to, SoundingNotes& sounding) : to(to), sounding(sounding) {}
    std::uint32_t muted = 0;   ///< bit per lane: no new notes
    int shift = 0;             ///< semitones on every note

    /// @brief Which lane the calls after it are for.
    void lane(int l) override { current = l; }
    void noteOn(int target, int note, int velocity) override { noteOnAt(target, note, velocity, 0); }
    void noteOff(int target, int note) override { noteOffAt(target, note, 0); }
    /// @brief Passed on transposed, unless its lane is muted.
    void noteOnAt(int target, int note, int velocity, std::uint64_t frame) override;
    /// @brief Passed on as the note that went out for it, muted or not. One that is not on is left out.
    void noteOffAt(int target, int note, std::uint64_t frame) override;
    /// @brief Passed on unless its lane is muted; no transposing.
    void shortAt(int target, int status, int data1, int data2, std::uint64_t frame) override;
    /// @brief Passed on transposed, unless its lane is muted. A hit ends by itself, so it is not kept.
    void hit(const Hit& h) override;
    void release(std::uint32_t lanes, std::uint64_t frame);   ///< @brief Every note those lanes hold, off at @p frame (0: now).

private:
    bool silent() const { return (muted >> current) & 1u; }
    Seq1601::NoteSink& to;
    SoundingNotes& sounding;
    int current = 0;
};

/// @brief A stretch of the transport a sequencer plays: from the frame being heard to the horizon.
struct SeqWindow {
    /// @brief A key struck or let go, and the transport tick (fractional) it came at.
    struct Key { bool on = false; int note = 0; double tick = 0.0; };
    TransportLine::Snapshot line;        ///< the transport as it is for all of the window
    std::int64_t now = 0, horizon = 0;   ///< frames
    bool atOnce = false;                 ///< no audio clock: what is played sounds when it is handed over
    Few<Key, 32> keys;                   ///< the keyboard's since the window before
};

/// @brief What every note sequencer has besides itself: its place on the transport, its keys.
struct SeqPlace {
    std::int64_t nextTick = 0;   ///< the first transport tick not yet played
    bool scheduling = false;     ///< it was running with the transport at the last window
    KeyTrigger keys;         ///< how the keyboard plays it
    SoundingNotes holding;   ///< the notes it has on
};

/// @brief A note sequencer with its place and its keys: what goes to a cell, as bytes.
template <class T> struct Keyed : T, SeqPlace {
    using T::T;
    /// @brief The sequencer without the rest.
    using Sequencer = T;
};

/// @brief Play window @p w of sequencer @p s, a SeqPlace with:
/// - lanes(): how many it has now;
/// - transport(running, now, sink): the transport's state, its own buttons;
/// - playTick(tick, frame, framesPerTick, lanes, sink): transport tick @p tick for those lanes;
/// - playFree(now, horizon, rate, lanes, atOnce, sink): its clocks that are not the transport's;
/// - onTheGrid(): its steps are counted from the transport's tick 0;
/// - startLanes(which, others, origin): from the first step, tick @p origin its step 1; false when
///   the others' playing keeps it where it is;
/// - keyStart(): a key has started some of it, for one with a START of its own;
/// - stopLanes(which, others): they let go of nothing (the sink has) and stand at the start;
/// - cycleTicks(lane): once through, in ticks.
///
/// The sets of lanes are bits, lane 0 the lowest. It runs where the sequencer is: in its cell, or in the core when
/// the cell is late.
template <class S> void playWindow(S& s, const SeqWindow& w, Seq1601::NoteSink& out)
{
    constexpr double keyedSeconds = 0.04;   // keys: not much ahead, so a key is heard soon
    constexpr double lateSeconds = 0.05;
    constexpr std::int64_t mostBehind = 24 * 4 * 16;
    LaneSink sink(out, s.holding);
    KeyTrigger& keys = s.keys;
    const TransportLine::Snapshot& line = w.line;
    const std::uint32_t all = (std::uint32_t{1} << s.lanes()) - 1u;
    sink.shift = keys.semitones();
    if (!line.running) {
        if (s.scheduling) {
            sink.release(~std::uint32_t{0}, 0);
            keys.rewind();
            s.stopLanes(all, 0);
        }
        s.scheduling = false;
        for (const SeqWindow::Key& k : w.keys) keys.key(k.on, k.note, 0.0, 0, s.lanes());
        s.transport(false, w.now, sink);
        return;
    }
    if (!s.scheduling) {
        s.nextTick = static_cast<std::int64_t>(std::ceil(std::max(line.anchorTick, line.tickAt(w.now)) - 1e-9));
        s.scheduling = true;
        keys.ready(s.nextTick);
    }
    sink.muted = keys.active() ? ~keys.playing() : 0u;   // its own STEP button
    s.transport(true, w.now, sink);
    for (const SeqWindow::Key& k : w.keys) keys.key(k.on, k.note, k.tick, s.nextTick, s.lanes());
    sink.shift = keys.semitones();

    const bool keyed = keys.active();
    const std::int64_t horizon = keyed ? std::min(w.horizon, w.now + static_cast<std::int64_t>(keyedSeconds * line.rate)) : w.horizon;
    const std::int64_t last = static_cast<std::int64_t>(std::floor(line.tickAt(horizon)));
    const std::int64_t oldest = static_cast<std::int64_t>(std::ceil(line.tickAt(w.now - static_cast<std::int64_t>(lateSeconds * line.rate))));
    s.nextTick = std::max(s.nextTick, oldest - mostBehind);
    const double framesPerTick = 1.0 / line.ticksPerFrame();
    const auto frameOf = [&](std::int64_t tick) -> std::uint64_t {
        if (w.atOnce) return 0;
        return static_cast<std::uint64_t>(std::max(1.0, std::round(line.frameAt(static_cast<double>(tick)))));
    };
    if (!keyed || keys.runOn) s.onTheGrid();
    if (keyed) sink.release(~keys.playing(), 0);   // what played before the keys took over
    for (; s.nextTick <= last; ++s.nextTick) {
        const std::int64_t tick = s.nextTick;
        const std::uint64_t frame = frameOf(tick);
        const std::uint32_t late = tick < oldest ? all : 0u;   // long gone: it goes by unheard, and is not lost count of
        std::uint32_t lanes = all;
        sink.muted = late;
        if (keyed) {
            const std::uint32_t before = keys.playing();
            const KeyTrigger::Change c = keys.at(tick);
            const std::uint32_t others = before & ~c.stopped & ~c.started;
            if (c.stopped) {
                sink.release(c.stopped, frame);
                if (!keys.runOn) s.stopLanes(c.stopped, others);
            }
            for (int l = 0; l < s.lanes(); ++l) {
                const std::uint32_t bit = std::uint32_t{1} << l;
                if (!(c.started & bit)) continue;
                const std::int64_t origin = c.origin[static_cast<std::size_t>(l)];
                if (keys.mode == KeyTrigger::once) keys.endAt(l, origin + std::max<std::int64_t>(1, s.cycleTicks(l)));
            }
            if (c.started) s.keyStart();
            if (c.started && !keys.runOn) {   // those of one key together, each from its own boundary
                std::uint32_t left = c.started, there = others;
                while (left) {
                    std::uint32_t group = 0;
                    std::int64_t origin = 0;
                    for (int l = 0; l < s.lanes(); ++l) {
                        const std::uint32_t bit = std::uint32_t{1} << l;
                        if (!(left & bit)) continue;
                        if (!group) origin = c.origin[static_cast<std::size_t>(l)];
                        if (c.origin[static_cast<std::size_t>(l)] == origin) group |= bit;
                    }
                    if (s.startLanes(group, there, origin)) {
                        sink.muted = late | ~group;
                        for (std::int64_t t = origin; t < tick; ++t) s.playTick(t, frameOf(t), framesPerTick, group, sink);
                    }
                    left &= ~group;
                    there |= group;
                }
            }
            sink.muted = late | ~keys.playing();
            lanes = keys.runOn ? all : keys.playing();
        }
        if (lanes) s.playTick(tick, frame, framesPerTick, lanes, sink);
    }
    sink.muted = keyed ? ~keys.playing() : 0u;
    s.playFree(w.now, horizon, line.rate, keyed && !keys.runOn ? keys.playing() : all, w.atOnce, sink);
}
