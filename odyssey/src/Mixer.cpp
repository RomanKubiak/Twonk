#include "Mixer.hpp"

namespace odyssey {

void Mixer::add(float s, const OutPatch& o) {
    float g = s * o.level;
    float gl = 0.0f;
    float gr = 0.0f;
    switch (o.route) {
        case OutRoute::left:
            gl = g;
            break;
        case OutRoute::right:
            gr = g;
            break;
        case OutRoute::stereo: {
            float p = (o.pan + 1.0f) * 0.5f;        // -1..1 -> 0..1
            gl = g * (1.0f - p);
            gr = g * p;
            break;
        }
    }
    leftBus += gl;
    rightBus += gr;
    chorusBus += g * o.chorusSend;
    delayBus += g * o.delaySend;
}

}  // namespace odyssey
