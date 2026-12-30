#pragma once

#include <cstddef>
#include <cstdio>
#include <initializer_list>
#include <memory>

#include "cell/Abi.hpp"

/// @file Cell.hpp
/// @brief What a cell program is made of: a @ref cell::Processor per instance, a description,
///        and @ref cell::run, which does the rest (the shared memory, the realtime threads, the
///        heartbeat, leaving with the core).

namespace cell {

/// @brief A block's audio and MIDI, as a @ref Processor sees it.
struct Io {
    const float* in[maxChannels];   ///< The core's channels: 0-1 the slot's pair, 2-3 the sidechain. Valid during the call.
    float* out[maxChannelsOut];   ///< To be filled, @c frames each. Valid during the call.
    unsigned int frames;   ///< Up to @ref maxFrames; a parameter lock cuts a block into shorter pieces.
    const MidiEvent* midi;     ///< What the core sent since the last block, in order.
    unsigned int midiCount;   ///< How many of @c midi there are.
    MidiRing* midiOut;         ///< To the core: midiOut->push(event).
    Transport transport;       ///< When this block is heard (see cell::Transport).
    RawPort* rawIn;            ///< The raw devices asked for (Descriptor::rawMidiIn of them): ring.read()
    RawPort* rawOut;           ///< ... and out: ring.write(), then ringBell(port)
    const DeviceList* devices; ///< The core's list (Descriptor::wantsDevices): read with copyDevices
    const std::atomic<float>* controls;   ///< An instrument's controls (cell::Panel), as of this block
    std::atomic<float>* states;           ///< ... and what it shows: written here
    Trace* traces = nullptr;              ///< maxTraces waveforms for the panel (trace.get): written here
    void* extra;                          ///< the memory after cell::Shared (Shared::extraBytes of it), null without any
};

/// @brief Ask for the device whose name holds @p name (any case) on raw port @p p; "" closes it.
///        Not realtime work: from setParams or prepare, say.
void wantDevice(RawPort& p, const char* name);
/// @brief Tell the core an output port has bytes (after ring.write).
void ringBell(RawPort& p);
/// @brief A consistent copy of the core's device list; false if the core kept rewriting it.
bool copyDevices(const DeviceList& from, DeviceList& to);

/// @brief One instance of the cell's effect or instrument. Each runs on a realtime thread of its
///        own; nothing here may block, allocate or take a lock in @ref process.
class Processor {
public:
    virtual ~Processor() = default;
    /// The waveforms for the panel, the same as @ref Io::traces: there from before the first block, for a picture that
    /// does not wait for sound (written in @ref idle, say).
    Trace* traces = nullptr;
    /// @brief Before the first block, and whenever the core's rate changes. Clears the state.
    virtual void prepare(float sampleRate) = 0;
    /// @brief Clear the state (delay lines, envelopes), the rate unchanged.
    virtual void reset() = 0;
    /// @brief All parameter values (the descriptor's order), whenever any of them moved.
    virtual void setParams(const float* values, int count) = 0;
    /// @brief The values as set, just before a @ref setParams that has them moved by the core's modulation: for a
    ///        cell that has to know how far each was moved.
    virtual void setBase(const float* /*values*/, int /*count*/) {}
    /// @brief Make the block: read @p io's inputs and messages, write its outputs. The instance's realtime thread.
    virtual void process(const Io& io) = 0;
    /// @brief Called when a block's sound is on its way to the core: a cell that is heavy, and uneven from block to
    ///        block, can make its next block here instead of in @ref process. A block that takes long then borrows
    ///        from the next, for a block more of delay.
    virtual void after() {}
    /// @brief The meters since the last call (the descriptor's order), then back to rest.
    virtual void readMeters(float* /*values*/, int /*count*/) {}
    /// @brief Parameter @p index's value as the cell shows it ("104.00 Hz"). @p out comes holding
    ///        the default, which this one leaves: an option's name, or the value with two decimals.
    virtual void paramText(int index, float value, char* out, std::size_t size) const;
    /// @brief Where a value set to @p value stands: itself, unless it follows the cell's program
    ///        (@ref addFollowing) and is at its minimum - then what the program has. Modulation
    ///        starts from it, and the panel's param.at() reads it.
    virtual float stands(int /*index*/, float value) const { return value; }
    /// @brief Which values' words hang together, 0 to maxParams - 1: when one moves, the words and @ref stands of all
    ///        with its number are written again. As it is: all of the cell's.
    virtual int wordsWith(int /*index*/) const { return 0; }
    /// @brief True once after the texts and @ref stands have changed with no value moved (a
    ///        program has loaded): the runtime then writes them again. Asked after every block.
    virtual bool changed() { return false; }
    /// @brief While no blocks come (a silent track rests, the core is stopped): a millisecond or three
    ///        of work that does not wait for sound, a program to load, say. True while there is more:
    ///        it is then called again at once, else with the next value or in 100 ms.
    virtual bool idle() { return false; }
};

/// @brief What @ref run needs: the description, and one processor per instance.
struct Spec {
    void (*describe)(Descriptor& d);   ///< Fills in what the cell is.
    std::unique_ptr<Processor> (*make)(int instance);   ///< Makes instance @c instance, from 0.
};

/// @brief The cell's main: call it from main() and return what it returns. Arguments, as the
///        core passes them: the shared memory's fd (3) and the processing threads' SCHED_FIFO
///        priority.
int run(int argc, char** argv, const Spec& spec);

/// @brief A cell that takes long to make (its Processor's constructor, prepare and first setParams) says so every
///        second or so: the core gives up on one that is not ready 5 s after it was started, or after the last of these.
void alive();

/// @brief Describe a parameter that takes any value in [@p min, @p max].
void addParam(Descriptor& d, const char* id, const char* label, const char* group, float min, float max, float def,
              Widget widget = knob);
/// @brief Describe a whole-numbered value of the cell's program, [0, @p max]: it starts at -1, which
///        means "as the program has it" (see Processor::stands).
void addFollowing(Descriptor& d, const char* id, const char* label, const char* group, int max, Widget widget = knob);
/// @brief Describe a parameter that is a choice among @p names; @p def is an index. @p widget
///        is how the core draws it: a list, a row of radio buttons, a momentary button or a
///        switch of as many positions as there are names (no names: OFF and ON).
void addOption(Descriptor& d, const char* id, const char* label, const char* group, std::initializer_list<const char*> names, int def,
               Widget widget = list);
/// @brief Describe a meter.
void addMeter(Descriptor& d, const char* id, MeterKind kind);

/// @brief What the cell is, for the list of cells ("distortion", "reverb", "vocoder"...). Without
///        one the core deduces it from the rest (cell::deducedCategory).
void setCategory(Descriptor& d, const char* category);
/// @brief Its audio: @p in channels taken, @p out made, and how many of each are stereo pairs.
void setAudio(Descriptor& d, unsigned in, unsigned out, unsigned pairsIn, unsigned pairsOut);
/// @brief The MIDI it takes and makes through the rings (cell::MidiKind bits).
void setMidi(Descriptor& d, std::uint32_t in, std::uint32_t out);
/// @brief Raw MIDI devices it wants streamed, each way (it names them with wantDevice).
void requestRawMidi(Descriptor& d, unsigned in, unsigned out);
/// @brief It wants the core's list of MIDI devices kept in Io::devices.
void wantDevices(Descriptor& d);

/// @brief The descriptor as JSON, as `<cell> --describe` prints it (the core's list of cells).
void printDescriptor(const Descriptor& d, std::FILE* to);

}  // namespace cell
