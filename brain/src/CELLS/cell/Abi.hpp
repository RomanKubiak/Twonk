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
/// so far has one (@ref cell::maxInstances). Per instance:
/// - parameters: the core writes values, marks them in @c paramSet, then writes the generation;
///   the cell takes all of them when the generation has moved: before its next block, or at
///   once when the core wakes it with none (a value the core has never set: the descriptor's
///   default). The last value wins; nothing queues.
/// - value texts: the cell writes each parameter's text as it shows it ("104.00 Hz"), under a
///   sequence count the core reads around its copy.
/// - where they stand (ABI 13): the cell writes each value as it is in force beside its text; the same
///   as set, but for one that follows the cell's program (@c ParamInfo::follows).
/// - meters: the cell keeps each one's reading since the core last took them (a level: the
///   highest; a gain: the lowest); the core reads them, then bumps @c meterTake, and the cell
///   starts again from rest.
/// - MIDI: a ring each way, one writer and one reader each (the kinds the cell says it takes
///   and makes, @ref cell::MidiKind); and, for a cell that asks for them, raw MIDI devices as byte
///   streams (@ref cell::RawPort): the core opens the device the cell names and pumps its bytes.
/// - the transport: each block carries the time it is heard at (@ref Transport).
/// - modulation: each block carries the core's offsets for the values its LFOs and envelopes
///   move (@c Block::mod, in units of each value's range); the cell adds them to the values
///   as set for that block only (the texts stay the set values).
/// - the lane: a pipeline of @ref cell::pipelineDepth blocks, and the core never waits on it. Each
///   block, the core takes the cell's output for the block before (if the cell has finished
///   it; if not, that block's own input, dry, so the timing stays the same), then writes the new
///   input into the next slot, publishes it with @c request and wakes the cell. A cell insert
///   therefore delays its signal by exactly one block, always. The cell takes the newest
///   request, processes it and stamps the slot's @c doneSeq; a cell that falls behind skips
///   to the newest block rather than catching up, since the old ones' time has passed. A
///   cell that crashes, hangs or runs late costs dry blocks, never a stalled core.
///   Synchronous (CellHost::setSynchronous): the core waits for the same block's output, up
///   to a deadline, sleeping on its @c doneSeq (the cell wakes it); the cell then adds no
///   delay, and a block that misses the deadline goes out dry.
///
/// Made for arm64 (the Pi 4's Cortex-A72; the A76/A55 of an RK3588) on PREEMPT_RT:
/// - every word has one writer, so nothing needs a read-modify-write: the A72 (ARMv8.0) has no
///   LSE atomics, and each fetch_add or compare-exchange would be an LDXR/STXR retry loop. A
///   single writer stores, its reader loads: STLR and LDAR with release and acquire, plain LDR
///   and STR with relaxed, and no DMB barriers (nothing here is seq_cst).
/// - what the core writes and what the cell writes sit on separate 64-byte cache lines (the
///   line of both chips), so the two sides never bounce a line between cores (false sharing),
///   and the audio a lane carries starts on a line of its own.
/// - pipelined, the core only wakes (FUTEX_WAKE) and never sleeps on a cell; synchronous, it
///   sleeps on @c doneSeq until a deadline at most. The cell sleeps on @c request, and the
///   supervisor (a normal thread) watches the rest.
/// - the futexes are the shared kind (no FUTEX_PRIVATE_FLAG): two processes, one mapping each.
namespace cell {

constexpr std::uint32_t magic = 0x4C4C4543;   ///< "CELL"
constexpr std::uint32_t abiVersion = 22;      ///< Bumped when this layout changes.

constexpr std::size_t cacheLine = 64;   ///< Cortex-A72, A76 and A55 alike.

constexpr int maxInstances = 1;   ///< One effect per process; the core starts as many processes as slots use cells.
constexpr int maxParams = 1536;   ///< (ABI 21: 1536, ABI 20 1024, before 512: the modular rack's knobs, jacks and places.)
constexpr int modParams = 64;     ///< How many of them, the first, the core can modulate (Block::modMask).
constexpr int setWords = (maxParams + 63) / 64;   ///< Words of @c paramSet.
constexpr int maxMeters = 640;   ///< (ABI 21: 640, ABI 20 512, ABI 19 256, before 192, before ABI 17 128. The modular rack has one for each output jack.)
constexpr int maxChannels = 4;      ///< In: the slot's pair (0-1), and a sidechain pair (2-3) for a cell that asks for one.
constexpr int maxChannelsOut = 12;  ///< Out: the slot's pair (0-1), and (ABI 15) a drum machine's single outputs.
constexpr int maxFrames = 2048;   ///< The longest block a slot carries; longer blocks pass dry.
constexpr int pipelineDepth = 3;  ///< Slots per lane: the one the cell may still be on, the one the core reads, the one it writes.
constexpr int maxTraces = 6;       ///< (ABI 22: 6, ABI 18 4) Waveforms a cell can show its panel (@ref Trace).
constexpr int tracePoints = 512;   ///< Numbers in one.
constexpr int maxOptions = 8;   ///< Names an option parameter can have.
constexpr int midiSlots = 256;    ///< A power of two.
constexpr int textSize = 24;   ///< Bytes of a value's text, an option's name or a meter's id, the ending 0 included.
constexpr int nameSize = 32;   ///< Bytes of a name, an id, a label or a category, the ending 0 included.
constexpr int maxRawMidi = 4;       ///< Raw MIDI devices a cell may ask for, each way.
constexpr int rawBytes = 4096;      ///< A raw port's ring, in bytes; a power of two.
constexpr int maxDevices = 32;      ///< MIDI devices the core lists, each way.
constexpr int deviceNameSize = 64;   ///< Bytes of a device's name, the ending 0 included; a longer one is cut.

constexpr int maxControls = 256;    ///< An instrument's controls (@ref Panel).
constexpr int maxStates = 64;       ///< ... and what it shows.

/// @brief A parameter's kind. Values travel as floats: a @c real one within [min, max], an
///        @c option one as its index.
enum ParamKind : std::uint32_t { real = 0, option = 1 };
/// @brief A meter's kind: how readings fold together and where it rests.
enum MeterKind : std::uint32_t { level = 0, gain = 1, latest = 2 };   ///< level: highest, rests at 0; gain: lowest, rests at 1; latest (ABI 16): the last, either sign.
/// @brief How the core draws a parameter on a panel it makes itself (a cell with no panel of its
///        own, see cells.md), and the widget a panel's control gets when it names none.
enum Widget : std::uint32_t {
    knob = 0,     ///< A rotary knob: a real value (the default for one).
    slider = 1,   ///< A straight fader: a real value.
    list = 2,     ///< A "- name +" list of the options (the default for an option).
    radio = 3,    ///< A row of buttons, one per option, one lit.
    button = 4,   ///< Momentary: 1 (its last option) while held, 0 when let go.
    toggle = 5,   ///< A switch: each tap moves to the next of its positions (its options, two when it has none).
    combo = 6,    ///< A combo box: the option's name; a tap drops all of them down under it (ABI 9).
};
constexpr std::uint32_t widgetCount = 7;   ///< How many of @ref Widget there are; a number from this one on is a newer cell's.

/// @brief The kinds of MIDI message a cell takes (Descriptor::midiIn) or makes (midiOut), as bits.
enum MidiKind : std::uint32_t {
    midiNote = 1u << 0,           ///< note on and off
    midiPolyPressure = 1u << 1,
    midiControl = 1u << 2,        ///< control change
    midiProgram = 1u << 3,
    midiChannelPressure = 1u << 4,
    midiPitchBend = 1u << 5,
    midiClock = 1u << 6,          ///< clock, start, stop, continue, song position
    midiSysex = 1u << 7,          ///< only through a raw port: the rings carry short messages
    midiAll = 0xFFu,
    midiKnobs = 1u << 8,          ///< not a kind the rings carry: control changes on an insert's MIDI line turn its values (@ref knobOf), the core doing it
};

/// @brief The controllers that turn an insert's values (@ref knobOf): the first ...
constexpr int firstKnob = 20, lastKnob = 95;   ///< ... and the last.
/// @brief The value (its index) a controller turns in an insert that says midiKnobs: 20 the first, 21 the second...
///        95 the last. -1: none. It goes over the value's whole range, and the knob on the screen with it.
constexpr int knobOf(int controller) { return controller >= firstKnob && controller <= lastKnob ? controller - firstKnob : -1; }

/// @brief The time a block is heard at: the core's transport moved on by the block the cell is
///        late (its output comes out one block after its input went in), so what a cell syncs
///        to its output lines up with everything else the core plays.
struct Transport {
    double beat;              ///< quarter notes since the transport's start, at the block's first frame
    double beatsPerFrame;     ///< the pace, from the tempo and the sample rate
    double tempo;             ///< BPM
    std::uint64_t frame;      ///< the core's frame count at the block's first frame
    /// Beats in a bar (4 until the core keeps another time signature) ...
    std::uint32_t beatsPerBar, beatUnit;   ///< ... and the note a beat is: 4, a quarter.
    std::uint32_t flags;      ///< @ref transportRunning, @ref transportMoved
    std::uint32_t pad;   ///< Unused: keeps the size a multiple of 8.
};
constexpr std::uint32_t transportRunning = 1;   ///< It plays (stopped, beat still counts on at the tempo).
constexpr std::uint32_t transportMoved = 2;     ///< beat jumped since the block before (located, looped, started).

/// @brief One parameter, as the cell describes it.
struct ParamInfo {
    char id[nameSize];      ///< Stable key, e.g. "bass.freq"; the core binds by it, never by position.
    char label[nameSize];   ///< Short name for the screen, e.g. "FREQ".
    char group[nameSize];   ///< Section, e.g. "BASS ENHANCER".
    std::uint32_t kind;     ///< @ref ParamKind
    std::uint32_t options;  ///< An option parameter's choice count.
    std::uint32_t widget;   ///< @ref Widget
    std::uint32_t follows;  ///< 1 (ABI 13): min means "as the loaded program has it"; its own range starts at min + 1.
    float min, max, def;   ///< Its range, and the value it has until the core sets one (an option's: indices).
    char optionNames[maxOptions][textSize];   ///< An option's choices by index, the first @c options of them used.
};

/// @brief One meter, as the cell describes it.
struct MeterInfo {
    char id[textSize];   ///< Stable key the panel finds it by.
    std::uint32_t kind;     ///< @ref MeterKind
};

/// @brief What the cell is: written by the cell before it says it is ready, read by the core.
struct Descriptor {
    char name[nameSize];   ///< The cell's name, e.g. "stardust_lpd".
    std::uint32_t instances;   ///< How many of Shared::instance it serves, 1 to @ref maxInstances.
    /// Channels it takes, up to @ref maxChannels (2-3: the sidechain, see Block::in) ...
    std::uint32_t channelsIn, channelsOut;   ///< ... and makes, up to @ref maxChannelsOut.
    /// How many of @c params ...
    std::uint32_t paramCount, meterCount;   ///< ... and of @c meters are filled.
    ParamInfo params[maxParams];   ///< The first @c paramCount are the cell's; the order is the index used everywhere else.
    MeterInfo meters[maxMeters];   ///< The first @c meterCount are the cell's; the order is the index used everywhere else.
    // what it is and what it needs (ABI 7)
    char category[nameSize];   ///< "distortion", "reverb", "vocoder"...; empty: the core deduces one
    /// Of channelsIn, how many stereo pairs (channels 0-1, 2-3...) ...
    std::uint32_t pairsIn, pairsOut;    ///< ... and of channelsOut.
    /// @ref MidiKind bits it takes from the ring, and @ref midiKnobs ...
    std::uint32_t midiIn, midiOut;      ///< ... and those it gives to its own.
    /// Raw MIDI devices it wants streamed in ...
    std::uint32_t rawMidiIn, rawMidiOut;   ///< ... and out, up to @ref maxRawMidi each.
    std::uint32_t wantsDevices;         ///< 1: the core keeps @ref Shared::devices filled
    std::uint32_t controls;             ///< an instrument's own controls in @ref Panel (ABI 10); 0: it has none
};

/// @brief A short MIDI message and where in its block it falls.
struct MidiEvent {
    std::uint32_t frame;   ///< Frame of its block, from 0.
    std::uint8_t bytes[4];   ///< Status first; unused bytes 0. The last: see @ref addressed.

    /// @brief Sent to this cell and no other: its channel says nothing.
    bool addressed() const { return bytes[3] == 1; }
};

/// @brief One writer, one reader. The writer owns @c head, the reader @c tail, each on its own line.
struct MidiRing {
    alignas(cacheLine) std::atomic<std::uint32_t> head;   ///< Events written so far (it wraps at 32 bits).
    alignas(cacheLine) std::atomic<std::uint32_t> tail;   ///< Events read so far (it wraps too).
    alignas(cacheLine) MidiEvent events[midiSlots];   ///< Event n is in slot n % @ref midiSlots.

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
    alignas(cacheLine) std::uint32_t seq;   ///< The number of the block it holds, counted as Lane::request.
    std::uint32_t frames;   ///< Its length, up to @ref maxFrames.
    std::uint32_t flags;   ///< @ref laneReset
    Transport transport;   ///< when the block is heard
    std::uint64_t modMask;   ///< Bit i: @c mod[i] holds an offset for this block (the first @ref modParams values).
    float mod[modParams];    ///< The core's modulation of value i: added to it, in units of its range (max - min; an option's: its count - 1).
    /// The slot's pair (0-1); and (ABI 9) the sidechain (2-3): the track the slot's SIDECHAIN
    /// picks, its mono signal before its fader on both, silence for none. The core fills 2-3
    /// whatever the cell asked for; a cell that takes them says channelsIn 4, pairsIn 2.
    alignas(cacheLine) float in[maxChannels][maxFrames];
    alignas(cacheLine) float out[maxChannelsOut][maxFrames];   ///< The cell's output, the first Descriptor::channelsOut channels.
};

/// @brief An instance's audio: see the file's description.
struct Lane {
    alignas(cacheLine) std::atomic<std::uint32_t> request;   ///< futex, the core's: the newest block published (from 1).
    alignas(cacheLine) std::atomic<std::uint32_t> busy;      ///< The cell's: the block it is on, 0 between blocks.
    Block block[pipelineDepth];                              ///< Block n is in slot n % pipelineDepth.
};
constexpr std::uint32_t laneReset = 1;   ///< Clear the instance's state (delay lines, envelopes) before this block.

/// @brief (ABI 18) A row of numbers for the panel to draw: a scope's sweep. One writer, the cell; a reader that finds it
///        being written keeps what it had.
struct Trace {
    alignas(cacheLine) std::atomic<std::uint32_t> seq;   ///< Odd while it is written; 0: nothing yet.
    std::atomic<std::uint32_t> count;   ///< How many of @c points are filled.
    std::atomic<float> points[tracePoints];   ///< The numbers; what they mean is between the cell and its panel.
    /// (ABI 22) The core's: moves each time the panel asks for the trace. A cell to which its picture is work leaves it
    /// while this stands still: nobody looks.
    alignas(cacheLine) std::atomic<std::uint32_t> asked;

    /// @brief The cell's side: @p n numbers from @p from, up to @ref tracePoints. Never waits.
    void write(const float* from, int n)
    {
        const std::uint32_t s = seq.load(std::memory_order_relaxed);
        seq.store(s + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        for (int i = 0; i < n && i < tracePoints; ++i) points[i].store(from[i], std::memory_order_relaxed);
        count.store(static_cast<std::uint32_t>(n < tracePoints ? n : tracePoints), std::memory_order_relaxed);
        seq.store(s + 2, std::memory_order_release);
    }
    /// @brief The latest into @p to: how many, 0 when there is none, -1 while it is written.
    int read(float* to, int capacity) const
    {
        const std::uint32_t s = seq.load(std::memory_order_acquire);
        if (s == 0) return 0;
        if (s & 1u) return -1;
        int n = static_cast<int>(count.load(std::memory_order_relaxed));
        n = n < 0 ? 0 : n < capacity ? n : capacity;
        n = n < tracePoints ? n : tracePoints;
        for (int i = 0; i < n; ++i) to[i] = points[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        return seq.load(std::memory_order_relaxed) == s ? n : -1;
    }
};

/// @brief One instance's part of the memory: its values, meters, MIDI and audio.
struct Instance {
    // written by the core
    alignas(cacheLine) std::atomic<std::uint32_t> paramGen;   ///< Bumped after a change of @c param: the cell reads the values again when it moves.
    std::atomic<std::uint64_t> paramSet[setWords];   ///< Bit i % 64 of word i / 64: the core has set param[i].
    std::atomic<float> param[maxParams];   ///< The values as set, by index; one counts only where @c paramSet has its bit, else it is the default.
    alignas(cacheLine) std::atomic<std::uint32_t> meterTake;   ///< Bumped when the core has read the meters: the cell starts them from rest again.
    // written by the cell
    alignas(cacheLine) std::atomic<std::uint32_t> textSeq;   ///< Odd while the cell rewrites @c text.
    char text[maxParams][textSize];   ///< Each value as the cell shows it.
    std::atomic<float> stands[maxParams];   ///< (ABI 13) Where each value stands: as set, or what the program has for one that follows it.
    alignas(cacheLine) std::atomic<float> meter[maxMeters];   ///< The readings since the last take, by index.
    Trace trace[maxTraces];   ///< Waveforms for the panel, by index.
    MidiRing midiIn;    ///< Core to cell, taken before the next block.
    MidiRing midiOut;   ///< Cell to core.
    Lane lane;   ///< Its audio.
};

/// @brief A byte stream, one writer and one reader: a raw MIDI device's bytes, as they come.
struct ByteRing {
    alignas(cacheLine) std::atomic<std::uint32_t> head;   ///< the writer's
    alignas(cacheLine) std::atomic<std::uint32_t> tail;   ///< the reader's
    alignas(cacheLine) std::uint8_t bytes[rawBytes];   ///< Byte n is at n % @ref rawBytes.

    /// @brief Writer side: as many of @p n bytes as fit; returns how many.
    std::uint32_t write(const std::uint8_t* data, std::uint32_t n)
    {
        const std::uint32_t h = head.load(std::memory_order_relaxed);
        const std::uint32_t room = static_cast<std::uint32_t>(rawBytes) - (h - tail.load(std::memory_order_acquire));
        n = n < room ? n : room;
        for (std::uint32_t i = 0; i < n; ++i) bytes[(h + i) & (rawBytes - 1)] = data[i];
        head.store(h + n, std::memory_order_release);
        return n;
    }
    /// @brief Reader side: up to @p n bytes into @p data; returns how many.
    std::uint32_t read(std::uint8_t* data, std::uint32_t n)
    {
        const std::uint32_t t = tail.load(std::memory_order_relaxed);
        const std::uint32_t have = head.load(std::memory_order_acquire) - t;
        n = n < have ? n : have;
        for (std::uint32_t i = 0; i < n; ++i) data[i] = bytes[(t + i) & (rawBytes - 1)];
        tail.store(t + n, std::memory_order_release);
        return n;
    }
};

/// @brief A raw MIDI device the cell asked for (Descriptor::rawMidiIn / rawMidiOut): it names
///        the device, the core opens it and streams its bytes through @c ring - into the cell for
///        an input, out of it for an output (the cell then rings @c bell).
struct RawPort {
    // the cell's
    alignas(cacheLine) std::atomic<std::uint32_t> wantSeq;   ///< bumped after @c want changes
    char want[deviceNameSize];   ///< part of a device's name, any case ("" for none)
    std::atomic<std::uint32_t> bell;   ///< futex: an output's cell bumps it after writing
    // the core's
    alignas(cacheLine) std::atomic<std::uint32_t> openSeq;   ///< the wantSeq it last acted on
    std::atomic<std::uint32_t> open;   ///< 1 while the device is open
    char device[deviceNameSize];       ///< the device's full name, while open
    ByteRing ring;   ///< The bytes: to the cell for an input, from it for an output.
};

/// @brief The MIDI devices there are, for a cell that asked (Descriptor::wantsDevices). The core
///        rewrites it under @c seq (odd while it does), whenever the devices change.
struct DeviceList {
    alignas(cacheLine) std::atomic<std::uint32_t> seq;   ///< Odd while the core rewrites the list.
    /// How many of @c in ...
    std::uint32_t inCount, outCount;   ///< ... and of @c out are filled.
    char in[maxDevices][deviceNameSize];   ///< The devices the core can receive from, by name.
    char out[maxDevices][deviceNameSize];   ///< The devices it can send to, by name.
};

/// @brief An instrument's front panel (ABI 10): more controls than a slot's cell has parameters
///        (the Laika has some 150), and what its screen shows. The core's audio thread writes
///        every control before each block it publishes, so a cell that starts again has them all
///        with its first block; the cell writes the states before it stamps the block done. Which
///        is which: cell/Instrument.hpp.
struct Panel {
    alignas(cacheLine) std::atomic<float> control[maxControls];   ///< the core's
    alignas(cacheLine) std::atomic<float> state[maxStates];       ///< the cell's
};

/// @brief The whole memory the core and one cell share, mapped by both.
struct Shared {
    // written by the core (before the cell starts, apart from sampleRate and stop)
    alignas(cacheLine) std::uint32_t magic;   ///< @ref magic.
    std::uint32_t abi;   ///< The @ref abiVersion the core was built with; a cell that finds another leaves.
    std::uint32_t size;                      ///< sizeof(Shared) as the core built it.
    std::uint32_t parent;                    ///< The core's pid: the cell leaves when it is gone.
    std::atomic<std::uint32_t> sampleRate;   ///< The core's; the cell prepares again when it moves.
    std::atomic<std::uint32_t> stop;         ///< The core asks the cell to leave.
    std::uint32_t extraBytes;                ///< (ABI 12) Memory of its own after this struct: a note sequencer's, cell/Sequencer.hpp.
    // written by the cell
    alignas(cacheLine) std::atomic<std::uint32_t> ready;   ///< futex: the cell's pid once it serves.
    std::atomic<std::uint32_t> heartbeat;                  ///< Bumped about ten times a second.
    alignas(cacheLine) Descriptor desc;   ///< What the cell is: valid once @c ready is set.
    Instance instance[maxInstances];   ///< The first Descriptor::instances of them are in use.
    RawPort rawIn[maxRawMidi];    ///< Devices into the cell.
    RawPort rawOut[maxRawMidi];   ///< ... and out of it.
    DeviceList devices;           ///< Written by the core.
    Panel panel;                  ///< An instrument's controls and states.
};

static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "the futex words must be plain memory");
static_assert(std::atomic<float>::is_always_lock_free, "values are shared between processes");
static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "one 64-bit load and store on arm64");
static_assert(modParams <= 64 && modParams <= maxParams, "modMask has a bit per value");
static_assert(alignof(Shared) == cacheLine, "a mapping is page-aligned, so every line falls where it is meant to");

/// @brief The category of a cell that names none, from what it does: "audio effect" (audio in
///        and out), "audio synth" (audio out, notes in), "audio generator" (audio out alone),
///        "audio analyser" (audio in alone), "midi controller" (no audio, a raw device), "midi
///        effect" (MIDI in and out), "midi generator" (MIDI out alone), "midi sink" (MIDI in
///        alone), else "utility".
inline const char* deducedCategory(const Descriptor& d)
{
    const bool audioIn = d.channelsIn > 0, audioOut = d.channelsOut > 0;
    const bool midiIn = d.midiIn != 0 || d.rawMidiIn > 0, midiOut = d.midiOut != 0 || d.rawMidiOut > 0;
    if (audioIn && audioOut) return "audio effect";
    if (audioOut) return (d.midiIn & midiNote) || d.rawMidiIn > 0 ? "audio synth" : "audio generator";
    if (audioIn) return "audio analyser";
    if (d.rawMidiIn > 0 || d.rawMidiOut > 0) return "midi controller";
    if (midiIn && midiOut) return "midi effect";
    if (midiOut) return "midi generator";
    if (midiIn) return "midi sink";
    return "utility";
}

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
