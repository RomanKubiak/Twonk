#include "Shelf.hpp"
#include "runtime/Instrument.hpp"

/// @file AVR/main.cpp
/// @brief The AVR cell: a microcontroller that plays (Avr.hpp) in a process of its own, with the user's programs from a folder.

namespace {

class Synth final : public cell::InstrumentProcessor<Avr> {
public:
    ~Synth() override { delete synth.setOwns(nullptr); }

private:
    void fromCore(const cell::Io& io, bool) override
    {
        synth.midiBend.store(io.controls[cell::ctlBend].load(std::memory_order_relaxed), std::memory_order_relaxed);
        synth.view = static_cast<Avr::View*>(io.extra);   // all zeros is an empty one
        if (const Avr::Owns* fresh = librarian.take()) {
            librarian.giveBack(synth.setOwns(fresh));
            if (synth.view) {   // their names, for the panel
                for (std::size_t k = 0; k < fresh->size(); ++k) {
                    std::snprintf(synth.view->names[k], Avr::View::nameLength, "%s", (*fresh)[k].name.c_str());
                    std::snprintf(synth.view->troubles[k], Avr::View::troubleLength, "%s", (*fresh)[k].trouble.c_str());
                }
                synth.view->list.fetch_add(1, std::memory_order_release);
            }
        }
    }
    void toCore(const cell::Io& io) override   // what its panel shows (AvrPanel.cpp)
    {
        static_assert(cell::stMemory + Avr::lights <= cell::stCount, "the lights fit where the Pro-One has its memory");
        for (int l = 0; l < Avr::lights; ++l) io.states[cell::stMemory + l].store(synth.light(l), std::memory_order_relaxed);
    }
    avrs::Librarian librarian;
};

void describe(cell::Descriptor& d) { cell::describeInstrument<Avr>(d, "avr"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
