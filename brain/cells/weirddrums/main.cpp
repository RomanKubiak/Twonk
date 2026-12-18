#include "WeirdDrums.hpp"
#include "Instrument.hpp"

/// @file weirddrums/main.cpp
/// @brief The WEIRDDRUMS cell: WeirdDrums' drum voice (MIT, see LICENSE) in a process of its own.

namespace {

class Synth final : public cell::InstrumentProcessor<WeirdDrums> {};

void describe(cell::Descriptor& d) { cell::describeInstrument<WeirdDrums>(d, "weirddrums"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
