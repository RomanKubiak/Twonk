#pragma once

#include "NOTES/KeyTrigger.hpp"
#include "cell/Abi.hpp"

#include <cstring>
#include <type_traits>
#include <utility>

/// @file cell/Sequencer.hpp
/// @brief What the core and a note sequencer's cell share, in the memory after cell::Shared.
///
/// The core has the sequencer (its settings, what the panel changes, where it stands) as one block
/// of plain memory. Once a frame it copies it here with the stretch of the transport to play and
/// wakes the cell; the cell plays that stretch (playWindow), writes the events and the sequencer as
/// it then stands, and marks it done; the core takes both. Between two of those the sequencer is
/// the core's alone, so the panel needs no messages. A cell that is late costs nothing: the core
/// still has the sequencer as it was, plays the stretch itself and leaves the cell's answer.
namespace cell {

constexpr int maxSeqEvents = 1024;

/// @brief Something a sequencer played.
struct SeqEvent {
    enum Kind : std::uint32_t { noteOn, noteOff, message, hit };
    std::uint64_t frame;
    double stepSeconds, stepFrames;   ///< a hit's
    float gate;                       ///< a hit's
    std::uint32_t kind;
    std::int32_t target, a, b, status, lane;   ///< a, b: note and velocity, or the message's data
};

struct SeqPort {
    // the core's
    alignas(cacheLine) std::atomic<std::uint32_t> asked;   ///< the stretch to play, from 1
    std::uint32_t stateBytes;   ///< the sequencer's size: another build's is refused
    std::uint32_t from;         ///< it is copied from this byte on, both ways; the rest is as last sent
    SeqWindow window;
    // the cell's
    alignas(cacheLine) std::atomic<std::uint32_t> done;    ///< the stretch last played
    std::uint32_t eventCount, dropped;
    SeqEvent events[maxSeqEvents];
    // whose turn it is
    alignas(cacheLine) unsigned char state[cacheLine];     ///< stateBytes of it
};

template <class S> constexpr std::size_t seqPortBytes() { return offsetof(SeqPort, state) + sizeof(S); }

/// @brief A sink that keeps what is played as events.
class SeqEvents final : public Seq1601::NoteSink {
public:
    SeqEvents(SeqEvent* to, int room) : to(to), room(room) {}
    int count = 0, dropped = 0;
    void lane(int l) override { current = l; }
    void noteOn(int target, int note, int velocity) override { noteOnAt(target, note, velocity, 0); }
    void noteOff(int target, int note) override { noteOffAt(target, note, 0); }
    void noteOnAt(int target, int note, int velocity, std::uint64_t frame) override { put({frame, 0, 0, 0, SeqEvent::noteOn, target, note, velocity, 0, current}); }
    void noteOffAt(int target, int note, std::uint64_t frame) override { put({frame, 0, 0, 0, SeqEvent::noteOff, target, note, 0, 0, current}); }
    void shortAt(int target, int status, int data1, int data2, std::uint64_t frame) override { put({frame, 0, 0, 0, SeqEvent::message, target, data1, data2, status, current}); }
    void hit(const Hit& h) override { put({h.frame, h.stepSeconds, h.stepFrames, h.gate, SeqEvent::hit, h.target, h.note, h.velocity, 0, h.lane}); }

private:
    void put(const SeqEvent& e)
    {
        if (count < room) to[count++] = e;
        else ++dropped;
    }
    SeqEvent* to;
    int room, current = 0;
};

/// @brief Those events into a sink again.
inline void playEvents(const SeqEvent* events, int count, Seq1601::NoteSink& sink)
{
    for (int k = 0; k < count; ++k) {
        const SeqEvent& e = events[k];
        sink.lane(e.lane);
        switch (e.kind) {
        case SeqEvent::noteOn: sink.noteOnAt(e.target, e.a, e.b, e.frame); break;
        case SeqEvent::noteOff: sink.noteOffAt(e.target, e.a, e.frame); break;
        case SeqEvent::message: sink.shortAt(e.target, e.status, e.a, e.b, e.frame); break;
        case SeqEvent::hit: {
            Seq1601::NoteSink::Hit h;
            h.lane = e.lane, h.target = e.target, h.note = e.a, h.velocity = e.b;
            h.gate = e.gate, h.stepSeconds = e.stepSeconds, h.stepFrames = e.stepFrames, h.frame = e.frame;
            sink.hit(h);
            break;
        }
        default: break;
        }
    }
}

template <class S, class = void> struct requires_hot : std::false_type {};
template <class S> struct requires_hot<S, std::void_t<decltype(std::declval<const S&>().hotOffset())>> : std::true_type {};

/// @brief Where the part of @p s that playing changes begins.
template <class S> std::size_t hotOffset(const S& s)
{
    if constexpr (requires_hot<S>::value) return s.hotOffset();
    else return 0;
}

}  // namespace cell
