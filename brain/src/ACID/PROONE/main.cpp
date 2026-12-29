#include "ProOne.hpp"
#include "runtime/Instrument.hpp"

/// @file proone/main.cpp
/// @brief The PRO-ONE cell: the Pro-One (ProOne.hpp) in a process of its own, with its memory.

namespace {

class Synth final : public cell::InstrumentProcessor<ProOne> {
    void fromCore(const cell::Io& io, bool start) override
    {
        const auto control = [&io](int i) { return io.controls[i].load(std::memory_order_relaxed); };
        synth.bend.store(control(cell::ctlBend), std::memory_order_relaxed);
        synth.transportRunning.store((io.transport.flags & cell::transportRunning) != 0, std::memory_order_relaxed);
        synth.transportTempo.store(static_cast<float>(io.transport.tempo), std::memory_order_relaxed);
        // the memory: the core keeps a copy of what is recorded here, so a cell that starts again
        // has it; after that only a set from the core (a session) replaces it
        const float sets = io.controls[cell::ctlMemorySets].load(std::memory_order_acquire);
        if (start || sets != memorySets) {
            std::array<int, ProOne::memorySize> notes{};
            for (int k = 0; k < ProOne::memorySize; ++k) notes[static_cast<std::size_t>(k)] = static_cast<int>(control(cell::ctlMemory + k));
            synth.setMemory(notes, static_cast<int>(control(cell::ctlLength1)), static_cast<int>(control(cell::ctlLength2)));
        }
        memorySets = sets;
    }
    void toCore(const cell::Io& io) override
    {
        const auto state = [&io](int i, float v) { io.states[i].store(v, std::memory_order_relaxed); };
        state(cell::stNote, static_cast<float>(synth.noteShown()));
        state(cell::stStep, static_cast<float>(synth.stepShown()));
        state(cell::stLfo, synth.lfoShown());
        std::array<int, ProOne::memorySize> notes{};
        int l1 = 0, l2 = 0;
        synth.memory(notes, l1, l2);
        state(cell::stLength1, static_cast<float>(l1));
        state(cell::stLength2, static_cast<float>(l2));
        for (int k = 0; k < ProOne::memorySize; ++k) state(cell::stMemory + k, static_cast<float>(notes[static_cast<std::size_t>(k)]));
        state(cell::stMemoryVersion, static_cast<float>(synth.memoryVersion() & 0xFFFFFFu));
    }
    float memorySets = 0.0f;
};

void describe(cell::Descriptor& d) { cell::describeInstrument<ProOne>(d, "proone"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
