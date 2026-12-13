#pragma once

#include <atomic>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <ctime>

#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>

/// @file Abi.hpp
/// @brief What the core and a cell share: one block of memory (a memfd the core makes and hands
///        the cell as fd 3), laid out as @ref cell::Shared, and the futex calls that wake each side.
///
/// A cell is a plugin that runs as a process of its own: one effect in one insert slot. The core
/// starts one for each slot that has one, and stops it when the slot's effect changes (CellRack).
/// It cannot take the core down with it: when it crashes, hangs or runs late, the core passes the
/// signal through dry and starts the cell again (CellHost). The memory outlives the process, so a
/// restarted cell finds the parameter values where it left them.
///
/// The layout keeps an array of instances, so a later cell could serve several voices; every cell
/// so far has one (@ref maxInstances). Per instance:
/// - parameters: the core writes values, marks them in @c paramSet, then writes the generation;
///   the cell takes all of them when the generation has moved: before its next block, or at
///   once when the core wakes it with none (a value the core has never set: the descriptor's
///   default). The last value wins; nothing queues.
/// - value texts: the cell writes each parameter's text as it shows it ("104.00 Hz"), under a
///   sequence count the core reads around its copy.
/// - meters: the cell keeps each one's reading since the core last took them (a level: the
///   highest; a gain: the lowest); the core reads them, then bumps @c meterTake, and the cell
///   starts again from rest.
/// - MIDI: a ring each way, one writer and one reader each.
/// - the lane: a pipeline of @ref pipelineDepth blocks, and the core never waits on it. Each
///   block, the core takes the cell's output for the block before (if the cell has finished
///   it; if not, that block's own input, dry, so the timing stays the same), then writes the new
///   input into the next slot, publishes it with @c request and wakes the cell. A cell insert
///   therefore delays its signal by exactly one block, always. The cell takes the newest
///   request, processes it and stamps the slot's @c doneSeq; a cell that falls behind skips
///   to the newest block rather than catching up, since the old ones' time has passed. A
///   cell that crashes, hangs or runs late costs dry blocks, never a stalled core.
///
/// Made for arm64 (the Pi 4's Cortex-A72; the A76/A55 of an RK3588) on PREEMPT_RT:
/// - every word has one writer, so nothing needs a read-modify-write: the A72 (ARMv8.0) has no
///   LSE atomics, and each fetch_add or compare-exchange would be an LDXR/STXR retry loop. A
///   single writer stores, its reader loads: STLR and LDAR with release and acquire, plain LDR
///   and STR with relaxed, and no DMB barriers (nothing here is seq_cst).
/// - what the core writes and what the cell writes sit on separate 64-byte cache lines (the
///   line of both chips), so the two sides never bounce a line between cores (false sharing),
///   and the audio a lane carries starts on a line of its own.
/// - the core only wakes (FUTEX_WAKE); it never sleeps on a cell. Only the cell sleeps, on
///   @c request, and the supervisor (a normal thread) watches the rest.
/// - the futexes are the shared kind (no FUTEX_PRIVATE_FLAG): two processes, one mapping each.
namespace cell {

constexpr std::uint32_t magic = 0x4C4C4543;   ///< "CELL"
constexpr std::uint32_t abiVersion = 6;       ///< Bumped when this layout changes.

constexpr std::size_t cacheLine = 64;   ///< Cortex-A72, A76 and A55 alike.

constexpr int maxInstances = 1;   ///< One effect per process; the core starts as many processes as slots use cells.
constexpr int maxParams = 64;
constexpr int maxMeters = 16;
constexpr int maxChannels = 2;
constexpr int maxFrames = 2048;   ///< The longest block a slot carries; longer blocks pass dry.
constexpr int pipelineDepth = 3;  ///< Slots per lane: the one the cell may still be on, the one the core reads, the one it writes.
constexpr int maxOptions = 8;
constexpr int midiSlots = 256;    ///< A power of two.
constexpr int textSize = 16;
constexpr int nameSize = 32;

/// @brief A parameter's kind. Values travel as floats: a @c real one within [min, max], an
///        @c option one as its index.
enum ParamKind : std::uint32_t { real = 0, option = 1 };
/// @brief A meter's kind: how readings fold together and where it rests.
enum MeterKind : std::uint32_t { level = 0, gain = 1 };   ///< level: highest, rests at 0; gain: lowest, rests at 1.
/// @brief How the core draws a parameter on a panel it makes itself (a cell with no panel of its
///        own, see cells.md), and the widget a panel's control gets when it names none.
enum Widget : std::uint32_t {
    knob = 0,     ///< A rotary knob: a real value (the default for one).
    slider = 1,   ///< A straight fader: a real value.
    list = 2,     ///< A "- name +" list of the options (the default for an option).
    radio = 3,    ///< A row of buttons, one per option, one lit.
    button = 4,   ///< Momentary: 1 (its last option) while held, 0 when let go.
    toggle = 5,   ///< A switch: each tap moves to the next of its positions (its options, two when it has none).
};
constexpr std::uint32_t widgetCount = 6;

struct ParamInfo {
    char id[nameSize];      ///< Stable key, e.g. "bass.freq"; the core binds by it, never by position.
    char label[nameSize];   ///< Short name for the screen, e.g. "FREQ".
    char group[nameSize];   ///< Section, e.g. "BASS ENHANCER".
    std::uint32_t kind;     ///< @ref ParamKind
    std::uint32_t options;  ///< An option parameter's choice count.
    std::uint32_t widget;   ///< @ref Widget
    float min, max, def;
    char optionNames[maxOptions][textSize];
};

struct MeterInfo {
    char id[textSize];
    std::uint32_t kind;     ///< @ref MeterKind
};

/// @brief What the cell is: written by the cell before it says it is ready, read by the core.
struct Descriptor {
    char name[nameSize];
    std::uint32_t instances;
    std::uint32_t channelsIn, channelsOut;   ///< Up to @ref maxChannels each.
    std::uint32_t paramCount, meterCount;
    ParamInfo params[maxParams];
    MeterInfo meters[maxMeters];
};

/// @brief A short MIDI message and where in its block it falls.
struct MidiEvent {
    std::uint32_t frame;
    std::uint8_t bytes[4];   ///< Status first; unused bytes 0.
};

/// @brief One writer, one reader. The writer owns @c head, the reader @c tail, each on its own line.
struct MidiRing {
    alignas(cacheLine) std::atomic<std::uint32_t> head;
    alignas(cacheLine) std::atomic<std::uint32_t> tail;
    alignas(cacheLine) MidiEvent events[midiSlots];

    /// @brief Writer side. False when the ring is full (the event is dropped).
    bool push(const MidiEvent& e)
    {
        const std::uint32_t h = head.load(std::memory_order_relaxed);
        if (h - tail.load(std::memory_order_acquire) >= static_cast<std::uint32_t>(midiSlots))
            return false;
        events[h & (midiSlots - 1)] = e;
        head.store(h + 1, std::memory_order_release);
        return true;
    }
    /// @brief Reader side. False when there is nothing.
    bool pop(MidiEvent& e)
    {
        const std::uint32_t t = tail.load(std::memory_order_relaxed);
        if (t == head.load(std::memory_order_acquire))
            return false;
        e = events[t & (midiSlots - 1)];
        tail.store(t + 1, std::memory_order_release);
        return true;
    }
};

/// @brief One slot of a lane's pipeline.
struct Block {
    // the cell's line
    alignas(cacheLine) std::atomic<std::uint32_t> doneSeq;   ///< The block whose output @c out holds.
    // the core's line, written before the block is published
    alignas(cacheLine) std::uint32_t seq;
    std::uint32_t frames;
    std::uint32_t flags;   ///< @ref laneReset
    alignas(cacheLine) float in[maxChannels][maxFrames];
    alignas(cacheLine) float out[maxChannels][maxFrames];
};

/// @brief An instance's audio: see the file's description.
struct Lane {
    alignas(cacheLine) std::atomic<std::uint32_t> request;   ///< futex, the core's: the newest block published (from 1).
    alignas(cacheLine) std::atomic<std::uint32_t> busy;      ///< The cell's: the block it is on, 0 between blocks.
    Block block[pipelineDepth];                              ///< Block n is in slot n % pipelineDepth.
};
constexpr std::uint32_t laneReset = 1;   ///< Clear the instance's state (delay lines, envelopes) before this block.

struct Instance {
    // written by the core
    alignas(cacheLine) std::atomic<std::uint32_t> paramGen;
    std::atomic<std::uint64_t> paramSet;   ///< Bit i: the core has set param[i].
    std::atomic<float> param[maxParams];
    alignas(cacheLine) std::atomic<std::uint32_t> meterTake;
    // written by the cell
    alignas(cacheLine) std::atomic<std::uint32_t> textSeq;   ///< Odd while the cell rewrites @c text.
    char text[maxParams][textSize];
    alignas(cacheLine) std::atomic<float> meter[maxMeters];
    MidiRing midiIn;    ///< Core to cell, taken before the next block.
    MidiRing midiOut;   ///< Cell to core.
    Lane lane;
};

struct Shared {
    // written by the core (before the cell starts, apart from sampleRate and stop)
    alignas(cacheLine) std::uint32_t magic;
    std::uint32_t abi;
    std::uint32_t size;                      ///< sizeof(Shared) as the core built it.
    std::uint32_t parent;                    ///< The core's pid: the cell leaves when it is gone.
    std::atomic<std::uint32_t> sampleRate;   ///< The core's; the cell prepares again when it moves.
    std::atomic<std::uint32_t> stop;         ///< The core asks the cell to leave.
    // written by the cell
    alignas(cacheLine) std::atomic<std::uint32_t> ready;   ///< futex: the cell's pid once it serves.
    std::atomic<std::uint32_t> heartbeat;                  ///< Bumped about ten times a second.
    alignas(cacheLine) Descriptor desc;
    Instance instance[maxInstances];
};

static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "the futex words must be plain memory");
static_assert(std::atomic<float>::is_always_lock_free, "values are shared between processes");
static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "one 64-bit load and store on arm64");
static_assert(maxParams <= 64, "paramSet has a bit per parameter");
static_assert(alignof(Shared) == cacheLine, "a mapping is page-aligned, so every line falls where it is meant to");

/// @brief Sleep while @p word holds @p expected, at most @p timeout from now (null: until woken).
///        Returns at once if it does not hold it. Only cells sleep.
inline void futexWait(std::atomic<std::uint32_t>& word, std::uint32_t expected, const timespec* timeout)
{
    syscall(SYS_futex, reinterpret_cast<std::uint32_t*>(&word), FUTEX_WAIT, expected, timeout, nullptr, 0);
}
/// @brief Wake whoever sleeps on @p word.
inline void futexWake(std::atomic<std::uint32_t>& word)
{
    syscall(SYS_futex, reinterpret_cast<std::uint32_t*>(&word), FUTEX_WAKE, INT_MAX, nullptr, nullptr, 0);
}

}  // namespace cell
