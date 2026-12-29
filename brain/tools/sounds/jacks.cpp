// The number of a modular rack's output ("vf1.lp24"), which a cable is written as in the cell's values; for render.cpp.
#include "99E/MODULAR/Describe.hpp"

int jackCode(const std::string& out)
{
    for (int m = 0; m < rack::modules; ++m) {
        const auto& outs = rack::panelOf(rack::list[m].kind).outs;
        for (std::size_t o = 0; o < outs.size(); ++o)
            if (out == std::string(rack::list[m].id) + "." + outs[o].id) return rack::outCode(m, static_cast<int>(o));
    }
    return -1;
}
