#pragma once

#include <cstddef>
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
    const float* in[maxChannels];
    float* out[maxChannels];
    unsigned int frames;
    const MidiEvent* midi;     ///< What the core sent since the last block, in order.
    unsigned int midiCount;
    MidiRing* midiOut;         ///< To the core: midiOut->push(event).
};

/// @brief One instance of the cell's effect or instrument. Each runs on a realtime thread of its
///        own; nothing here may block, allocate or take a lock in @ref process.
class Processor {
public:
    virtual ~Processor() = default;
    /// @brief Before the first block, and whenever the core's rate changes. Clears the state.
    virtual void prepare(float sampleRate) = 0;
    /// @brief Clear the state (delay lines, envelopes), the rate unchanged.
    virtual void reset() = 0;
    /// @brief All parameter values (the descriptor's order), whenever any of them moved.
    virtual void setParams(const float* values, int count) = 0;
    virtual void process(const Io& io) = 0;
    /// @brief The meters since the last call (the descriptor's order), then back to rest.
    virtual void readMeters(float* /*values*/, int /*count*/) {}
    /// @brief Parameter @p index's value as the cell shows it ("104.00 Hz").
    virtual void paramText(int index, float value, char* out, std::size_t size) const;
};

/// @brief What @ref run needs: the description, and one processor per instance.
struct Spec {
    void (*describe)(Descriptor& d);
    std::unique_ptr<Processor> (*make)(int instance);
};

/// @brief The cell's main: call it from main() and return what it returns. Arguments, as the
///        core passes them: the shared memory's fd (3) and the processing threads' SCHED_FIFO
///        priority.
int run(int argc, char** argv, const Spec& spec);

/// @brief Describe a parameter that takes any value in [@p min, @p max].
void addParam(Descriptor& d, const char* id, const char* label, const char* group, float min, float max, float def,
              Widget widget = knob);
/// @brief Describe a parameter that is a choice among @p names; @p def is an index. @p widget
///        is how the core draws it: a list, a row of radio buttons, a momentary button or a
///        switch of as many positions as there are names (no names: OFF and ON).
void addOption(Descriptor& d, const char* id, const char* label, const char* group, std::initializer_list<const char*> names, int def,
               Widget widget = list);
/// @brief Describe a meter.
void addMeter(Descriptor& d, const char* id, MeterKind kind);

}  // namespace cell
