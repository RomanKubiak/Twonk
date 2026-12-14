#include "Params.hpp"

#include "ProgramSpec.hpp"

namespace evolver {

ParamRange rangeOf(Param id) {
    // the manual's table (v3.2a), kept once in ProgramSpec.hpp for the firmware and the core alike
    const int n = static_cast<int>(id);
    if (n < 0 || n >= spec::paramCount) return {0, 100};
    return {spec::params[n].min, spec::params[n].max};
}

float unitOf(Param id, std::uint8_t value) {
    const ParamRange r = rangeOf(id);
    if (value <= r.min) return 0.0f;
    if (value >= r.max) return 1.0f;
    const float span = static_cast<float>(r.max - r.min);
    return span > 0.0f ? static_cast<float>(value - r.min) / span : 0.0f;
}

}  // namespace evolver
