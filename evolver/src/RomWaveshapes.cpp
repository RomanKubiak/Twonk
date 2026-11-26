// Placeholder until a dump exists: no shapes present, so the bank keeps its harmonic series.
// Regenerate with tools/dump_waveshapes.sh (see include/RomWaveshapes.hpp).
#include "RomWaveshapes.hpp"

namespace evolver {

const std::uint8_t romWaveshapePresent[romWaveshapeCount] PROGMEM = {};
const std::int16_t romWaveshapes[romWaveshapeCount][romWaveshapeLength] PROGMEM = {};

}  // namespace evolver
