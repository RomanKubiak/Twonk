#include "Link.hpp"

#include <cstring>

#include "Engine.hpp"
#include "Proto.hpp"
#include "tusb.h"

namespace odyssey {

void Link::task() {
    while (tud_vendor_available()) {
        std::uint32_t n = tud_vendor_read(acc + have, sizeof(acc) - have);
        have += n;
        while (have >= sizeof(LinkSet)) {
            LinkSet f;
            std::memcpy(&f, acc, sizeof f);
            engine->setParam(f.voice, f.param, f.value);
            have -= sizeof(LinkSet);
            std::memmove(acc, acc + sizeof(LinkSet), have);
        }
        if (n == 0) break;
    }
}

void Link::sendTelemetry(std::uint32_t loadPercent, std::uint32_t activeVoices) {
    if (!tud_vendor_mounted()) return;
    // TODO: define a richer telemetry frame (scope samples, meters, CPU).
    std::uint16_t msg[2] = {static_cast<std::uint16_t>(loadPercent),
                            static_cast<std::uint16_t>(activeVoices)};
    tud_vendor_write(msg, sizeof msg);
    tud_vendor_flush();
}

}  // namespace odyssey
