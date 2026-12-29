#include "Laika.hpp"
#include "runtime/Instrument.hpp"

/// @file laika/main.cpp
/// @brief The LAIKA cell: the Laika (Laika.hpp) in a process of its own.

namespace {

class Synth final : public cell::InstrumentProcessor<Laika> {
    void fromCore(const cell::Io& io, bool) override
    {
        synth.midiBend.store(io.controls[cell::ctlBend].load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
    void toCore(const cell::Io& io) override { io.states[cell::stLfo].store(synth.lfoShown(), std::memory_order_relaxed); }
};

void describe(cell::Descriptor& d) { cell::describeInstrument<Laika>(d, "laika"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
