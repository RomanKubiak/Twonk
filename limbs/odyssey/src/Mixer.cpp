#include "Mixer.hpp"

namespace odyssey {

Mixer::Gains Mixer::gainsFor(const OutPatch& o) {
    Gains g;
    switch (o.route) {
        case OutRoute::left:
            g.left = o.level;
            break;
        case OutRoute::right:
            g.right = o.level;
            break;
        case OutRoute::stereo: {
            const float p = (o.pan + 1.0f) * 0.5f;      // -1..1 -> 0..1
            g.left = o.level * (1.0f - p);
            g.right = o.level * p;
            break;
        }
    }
    g.chorus = o.level * o.chorusSend;
    g.delay = o.level * o.delaySend;
    return g;
}

}  // namespace odyssey
