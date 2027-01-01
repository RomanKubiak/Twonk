#include "Vcs3.hpp"
#include "runtime/Instrument.hpp"

/// @file VCS3/main.cpp
/// @brief The VCS3 cell: EMS's VCS3 (Vcs3.hpp) in a process of its own.

namespace {

class Synth final : public cell::InstrumentProcessor<Vcs3> {
    void fromCore(const cell::Io& io, bool) override
    {
        synth.midiBend.store(io.controls[cell::ctlBend].load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
    void toCore(const cell::Io& io) override   // the lights along its board, its meter (Vcs3Panel.cpp)
    {
        static_assert(cell::stMemory + Vcs3::lights <= cell::stCount, "the lights fit where the Pro-One has its memory");
        for (int l = 0; l < Vcs3::lights; ++l) io.states[cell::stMemory + l].store(synth.light(l), std::memory_order_relaxed);
    }
};

void describe(cell::Descriptor& d) { cell::describeInstrument<Vcs3>(d, "vcs3"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
