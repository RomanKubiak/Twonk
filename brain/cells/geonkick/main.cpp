#include "Geonkick.hpp"
#include "Instrument.hpp"

/// @file geonkick/main.cpp
/// @brief The GEONKICK cell: geonkick's percussion synthesis (GPL-3.0, see LICENSE and README.md in
///        this folder) in a process of its own.

namespace {

class Synth final : public cell::InstrumentProcessor<Geonkick> {};

void describe(cell::Descriptor& d) { cell::describeInstrument<Geonkick>(d, "geonkick"); }
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Synth>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
