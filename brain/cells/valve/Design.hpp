#pragma once

/// @file Design.hpp
/// @brief The parts around a tube, worked out from the tube: what MATCHED puts in, and what would be soldered.
#include "Stages.hpp"

namespace valve {

/// @brief The grids' volts that turn a pair of @p t wholly over at its current.
inline double turnOver(const Tube& t, const Parts& p)
{
    const double v = (p.load * p.current < 0.2 * p.supply ? 0.85 : 0.6) * p.supply, vs = p.screen;
    return std::max(0.05, 0.5 * (t.bias(1.6 * p.current, v, vs) - t.bias(0.1 * p.current, v, vs)));
}
/// @brief Two tubes on one tail. Little is left over the plates' resistors (a tenth of the supply), the op-amp after
///        them makes up for it: over large ones a triode's gain hardly minds its current, and that is all the VCA
///        and the ring modulator have.
inline Parts pairParts(const Tube& t)
{
    Parts p;
    p.supply = t.supply;
    p.screen = t.triode() ? -1.0 : t.screen;
    p.current = std::min(t.current, 0.5 * t.maxWatts / (0.9 * t.supply));
    p.load = e12(0.1 * p.supply / p.current);
    p.swing = turnOver(t, p);
    return p;
}
/// @brief The filter's followers: the capacitor that puts the highest cutoff at 20 kHz or a little over.
inline Parts ladderParts(const Tube& t)
{
    Parts p;
    p.supply = t.supply;
    p.current = std::min(t.current, 0.8 * t.maxWatts / t.supply);
    p.cap = e12(Followers::conductance(t, p, p.current) / (4.0 * ms::pi * 20000.0));
    p.swing = turnOver(t, p);
    return p;
}
/// @brief One tube with a resistor.
inline Parts stageParts(const Tube& t)
{
    Parts p;
    p.supply = t.supply;
    p.screen = t.triode() ? -1.0 : t.screen;
    p.current = std::min(t.current, 0.8 * t.maxWatts / (0.6 * t.supply));
    p.load = e12(0.4 * p.supply / (0.5 * p.current));
    p.swing = turnOver(t, p);
    return p;
}

}  // namespace valve
