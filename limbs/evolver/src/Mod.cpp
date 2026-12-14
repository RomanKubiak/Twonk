#include "Mod.hpp"

namespace evolver {

void ModMatrix::clear() {
    for (float& v : sum) v = 0.0f;
}

void ModMatrix::add(ModDest destination, float amount) {
    const int at = static_cast<int>(destination);
    if (at <= 0 || at >= static_cast<int>(ModDest::count)) return;

    // The "all" destinations are not places in their own right: they are a
    // shorthand for hitting the four of something at once, so they are spread
    // here rather than asking every reader to check for them.
    switch (destination) {
        case ModDest::oscAllFreq:
            add(ModDest::osc1Freq, amount); add(ModDest::osc2Freq, amount);
            add(ModDest::osc3Freq, amount); add(ModDest::osc4Freq, amount);
            return;
        case ModDest::oscAllLevel:
            add(ModDest::osc1Level, amount); add(ModDest::osc2Level, amount);
            add(ModDest::osc3Level, amount); add(ModDest::osc4Level, amount);
            return;
        case ModDest::oscAllWidth:
            add(ModDest::osc1Width, amount); add(ModDest::osc2Width, amount);
            return;
        case ModDest::delayAllTime:
            add(ModDest::delay1Time, amount); add(ModDest::delay2Time, amount);
            add(ModDest::delay3Time, amount);
            return;
        case ModDest::delayAllAmount:
            add(ModDest::delay1Amount, amount); add(ModDest::delay2Amount, amount);
            add(ModDest::delay3Amount, amount);
            return;
        case ModDest::lfoAllFreq:
            add(ModDest::lfo1Freq, amount); add(ModDest::lfo2Freq, amount);
            add(ModDest::lfo3Freq, amount); add(ModDest::lfo4Freq, amount);
            return;
        case ModDest::lfoAllAmount:
            add(ModDest::lfo1Amount, amount); add(ModDest::lfo2Amount, amount);
            add(ModDest::lfo3Amount, amount); add(ModDest::lfo4Amount, amount);
            return;
        case ModDest::envAllAmount:
            add(ModDest::env1Amount, amount); add(ModDest::env2Amount, amount);
            add(ModDest::env3Amount, amount);
            return;
        case ModDest::envAllAttack:
            add(ModDest::env1Attack, amount); add(ModDest::env2Attack, amount);
            add(ModDest::env3Attack, amount);
            return;
        case ModDest::envAllDecay:
            add(ModDest::env1Decay, amount); add(ModDest::env2Decay, amount);
            add(ModDest::env3Decay, amount);
            return;
        case ModDest::envAllRelease:
            add(ModDest::env1Release, amount); add(ModDest::env2Release, amount);
            add(ModDest::env3Release, amount);
            return;
        default:
            break;
    }
    sum[at] += amount;
}

void ModMatrix::apply(const ModSlot& slot, const ModValues& values) {
    if (slot.destination == ModDest::none || slot.source == ModSource::none) return;
    if (slot.amount == 0.0f) return;
    add(slot.destination, slot.amount * values.value[static_cast<int>(slot.source)]);
}

void ModMatrix::apply(const FixedRoute& route, ModSource source, const ModValues& values) {
    if (route.destination == ModDest::none || source == ModSource::none) return;
    if (route.amount == 0.0f) return;
    add(route.destination, route.amount * values.value[static_cast<int>(source)]);
}

float ModMatrix::at(ModDest destination) const {
    const int index = static_cast<int>(destination);
    if (index <= 0 || index >= static_cast<int>(ModDest::count)) return 0.0f;
    return sum[index];
}

}  // namespace evolver
