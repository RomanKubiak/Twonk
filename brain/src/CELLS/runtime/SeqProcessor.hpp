#pragma once

#include "Cell.hpp"
#include "cell/Sequencer.hpp"

#include <cstdio>
#include <cstring>
#include <memory>

/// @file src/CELLS/runtime/SeqProcessor.hpp
/// @brief A note sequencer (the 1601, the Schaltwerk, the HIVE, the Dark Time) as a cell: no audio,
///        a stretch of the transport in, what it plays out (cell/Sequencer.hpp).

namespace cell {

/// @brief Sequencer @p S as the runtime's Processor: a copy of the core's, played a stretch at a time.
template <class S> class SequencerProcessor final : public Processor {
public:
    static_assert(std::is_trivially_copyable_v<S>, "a sequencer goes to its cell and back as bytes");
    void prepare(float) override {}
    void reset() override {}
    void setParams(const float*, int) override {}
    /// @brief Plays the stretch the core asks for, once; does nothing when there is no new one or @p S is of another size.
    void process(const Io& io) override
    {
        SeqPort* port = static_cast<SeqPort*>(io.extra);
        if (!port || port->stateBytes != sizeof(S)) return;
        const std::uint32_t asked = port->asked.load(std::memory_order_acquire);
        if (asked == port->done.load(std::memory_order_relaxed) || port->from > sizeof(S)) return;
        unsigned char* const here = reinterpret_cast<unsigned char*>(&sequencer);
        std::memcpy(here + port->from, port->state + port->from, sizeof(S) - port->from);
        const SeqWindow window = port->window;
        SeqEvents events(port->events, maxSeqEvents);
        playWindow(sequencer, window, events);
        port->eventCount = static_cast<std::uint32_t>(events.count);
        port->dropped = static_cast<std::uint32_t>(events.dropped);
        const std::size_t hot = hotOffset(sequencer);
        std::memcpy(port->state + hot, here + hot, sizeof(S) - hot);
        port->done.store(asked, std::memory_order_release);
    }

private:
    S sequencer;
};

/// @brief The description of a sequencer's cell called @p name: no audio, no values, notes in and out.
inline void describeSequencer(Descriptor& d, const char* name)
{
    std::snprintf(d.name, sizeof d.name, "%s", name);
    d.instances = 1;
    setCategory(d, "note sequencer");
    setAudio(d, 0, 0, 0, 0);
    setMidi(d, midiNote, midiNote);
}

}  // namespace cell

/// @brief A sequencer cell's whole program.
#define TWONK_SEQUENCER_CELL(TYPE, NAME)                                                                                   \
    namespace {                                                                                                            \
    void describe(cell::Descriptor& d) { cell::describeSequencer(d, NAME); }                                               \
    std::unique_ptr<cell::Processor> make(int) { return std::make_unique<cell::SequencerProcessor<Keyed<TYPE>>>(); }       \
    }                                                                                                                      \
    int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
