/// @file
/// @brief A recording stand-in for OdysseyLink, so the roll can be played with no board.
///
/// Same header as the real one, so SynthPlayer is tested exactly as it is built.
#include "CTRLR/OdysseyLink.hpp"

#include "link_stub.hpp"

std::vector<StubEvent> stubEvents;
std::vector<StubParam> stubParams;

struct OdysseyLink::Impl {
    Telemetry tel;
    std::string port;
};

OdysseyLink::OdysseyLink() : impl(std::make_unique<Impl>()) {}
OdysseyLink::~OdysseyLink() = default;

bool OdysseyLink::open() { return false; }
void OdysseyLink::close() {}
bool OdysseyLink::isOpen() const { return false; }
const std::string& OdysseyLink::portName() const { return impl->port; }
void OdysseyLink::poll(double) {}
const OdysseyLink::Telemetry& OdysseyLink::telemetry() const { return impl->tel; }

void OdysseyLink::noteOn(int voice, int note, int velocity)
{
    stubEvents.push_back({true, voice, note, velocity});
}

void OdysseyLink::noteOff(int voice, int note)
{
    stubEvents.push_back({false, voice, note, 0});
}

void OdysseyLink::allNotesOff() {}
void OdysseyLink::setParam(int voice, odyssey::Param param, std::uint16_t raw)
{
    stubParams.push_back({voice, param, raw});
}
void OdysseyLink::setParamValue(int, odyssey::Param, float) {}
void OdysseyLink::sendPatch(int, const std::uint16_t*, std::size_t) {}
