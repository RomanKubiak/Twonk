#include "Pif.hpp"
#include "runtime/Instrument.hpp"

/// @file pif/main.cpp
/// @brief The PIF cell: the PIF (Pif.hpp) in a process of its own; no bend and no LFO light.

namespace {

class Synth final : public cell::InstrumentProcessor<Pif> {

};

void describe(cell::Descriptor& d) { cell::describeInstrument<Pif>(d, "pif"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
