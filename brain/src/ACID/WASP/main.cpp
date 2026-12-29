#include "Wasp.hpp"
#include "runtime/Instrument.hpp"

/// @file wasp/main.cpp
/// @brief The WASP cell: the EDP Wasp (Wasp.hpp) in a process of its own.

namespace {

class Synth final : public cell::InstrumentProcessor<Wasp> {
    void fromCore(const cell::Io& io, bool) override
    {
        synth.midiBend.store(io.controls[cell::ctlBend].load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
    void toCore(const cell::Io& io) override { io.states[cell::stLfo].store(synth.lfoShown(), std::memory_order_relaxed); }
};

void describe(cell::Descriptor& d) { cell::describeInstrument<Wasp>(d, "wasp"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
