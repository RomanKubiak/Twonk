#include "Mangler.hpp"
#include "runtime/Instrument.hpp"

/// @file MANGLER/main.cpp
/// @brief The MANGLER cell: bytebeat (Mangler.hpp) in a process of its own.

namespace {

class Synth final : public cell::InstrumentProcessor<Mangler> {
    void fromCore(const cell::Io& io, bool) override
    {
        synth.midiBend.store(io.controls[cell::ctlBend].load(std::memory_order_relaxed), std::memory_order_relaxed);
        synth.view = static_cast<Mangler::View*>(io.extra);   // all zeros is an empty one
    }
    void toCore(const cell::Io& io) override   // what its panel shows (ManglerPanel.cpp)
    {
        static_assert(cell::stMemory + Mangler::lights <= cell::stCount, "the lights fit where the Pro-One has its memory");
        for (int l = 0; l < Mangler::lights; ++l) io.states[cell::stMemory + l].store(synth.light(l), std::memory_order_relaxed);
    }
};

void describe(cell::Descriptor& d) { cell::describeInstrument<Mangler>(d, "mangler"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
