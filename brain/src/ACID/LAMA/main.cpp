#include "Lama.hpp"
#include "runtime/Instrument.hpp"

/// @file lama/main.cpp
/// @brief The LAMA cell: the ACID page's singing monk (Lama.hpp) in a process of its own.

namespace {

class Synth final : public cell::InstrumentProcessor<Lama> {
    void fromCore(const cell::Io& io, bool) override
    {
        synth.midiBend.store(io.controls[cell::ctlBend].load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
    void toCore(const cell::Io& io) override   // what its picture moves by (LamaPanel.cpp)
    {
        const auto state = [&io](int s, float v) { io.states[s].store(v, std::memory_order_relaxed); };
        state(cell::stLfo, synth.vowelShown());
        state(cell::stNote, synth.pitchShown());
        state(cell::stStep, static_cast<float>(synth.glitchShown()));
        state(cell::stMemory, synth.levelShown());
    }
};

void describe(cell::Descriptor& d) { cell::describeInstrument<Lama>(d, "lama"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
