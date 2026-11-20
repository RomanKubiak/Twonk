#include "EvolverLink.hpp"

#include "MidiNames.hpp"
#include "Prefs.hpp"

#include "Params.hpp"
#include "SysEx.hpp"

#include "RtMidi.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

/// @file EvolverLink.cpp
/// @brief Program Parameter SysEx to and from the Evolvers.

namespace {

using Clock = std::chrono::steady_clock;

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// @brief The ports whose names hold "teensy", in name order: the Teensy's USB MIDI ports
///        1 - 4, so the first is instance A's and the second B's.
template <typename Midi>
std::vector<unsigned int> teensyPorts(Midi& midi)
{
    std::vector<std::pair<std::string, unsigned int>> found;
    for (unsigned int i = 0; i < midi.getPortCount(); ++i) {
        const std::string name = midi.getPortName(i);
        if (lower(name).find("teensy") != std::string::npos && lower(name).find("groovecan") == std::string::npos)
            found.emplace_back(name, i);
    }
    std::sort(found.begin(), found.end());
    std::vector<unsigned int> out;
    for (const auto& f : found) out.push_back(f.second);
    return out;
}

/// @brief The port @p unit wants: the chosen one, or (for A and B) the Teensy's by position.
template <typename Midi>
int findPort(Midi& midi, const std::string& chosen, int unit)
{
    if (!chosen.empty()) {
        for (unsigned int i = 0; i < midi.getPortCount(); ++i)
            if (samePort(midi.getPortName(i), chosen))
                return static_cast<int>(i);
        return -1;
    }
    if (!EvolverLink::automatic(unit))
        return -1;
    const std::vector<unsigned int> ports = teensyPorts(midi);
    return unit < static_cast<int>(ports.size()) ? static_cast<int>(ports[static_cast<std::size_t>(unit)]) : -1;
}

}  // namespace

struct EvolverLink::Impl {
    const Prefs& prefs;
    struct Unit {
        std::unique_ptr<RtMidiOut> out;
        std::unique_ptr<RtMidiIn> in;
        std::string outName, inName;
        Clock::time_point nextTry{};
        bool announced = false;   ///< the connected handler has run for this opening
    };
    std::array<Unit, unitCount> units;
    std::vector<unsigned char> message;

    explicit Impl(const Prefs& p) : prefs(p) {}

    void open(int unit);
    void send(int unit, const unsigned char* bytes, std::size_t count);
};

void EvolverLink::Impl::open(int u)
{
    Unit& unit = units[static_cast<std::size_t>(u)];
    const Clock::time_point now = Clock::now();
    const bool outOpen = unit.out && unit.out->isPortOpen();
    const bool inOpen = unit.in && unit.in->isPortOpen();
    if ((outOpen && inOpen) || now < unit.nextTry)
        return;
    unit.nextTry = now + std::chrono::seconds(2);   // a missing Evolver is looked for again, not every frame
    try {
        if (!outOpen) {
            if (!unit.out)
                unit.out = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "groovecan evolver");
            const int port = findPort(*unit.out, prefs.get(outKey(u)), u);
            if (port >= 0) {
                unit.out->openPort(static_cast<unsigned int>(port), std::string("groovecan evo ") + unitName(u));
                unit.outName = unit.out->getPortName(static_cast<unsigned int>(port));
                unit.announced = false;
                std::printf("evolver %s: out %s\n", unitName(u), unit.outName.c_str());
            }
        }
        if (!inOpen) {
            if (!unit.in) {
                unit.in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "groovecan evolver");
                unit.in->ignoreTypes(false, true, true);   // SysEx is the point; drop timing and sensing
            }
            const int port = findPort(*unit.in, prefs.get(inKey(u)), u);
            if (port >= 0) {
                unit.in->openPort(static_cast<unsigned int>(port), std::string("groovecan evo ") + unitName(u));
                unit.inName = unit.in->getPortName(static_cast<unsigned int>(port));
                std::printf("evolver %s: in %s\n", unitName(u), unit.inName.c_str());
            }
        }
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "evolver %s: %s\n", unitName(u), error.getMessage().c_str());
    }
}

void EvolverLink::Impl::send(int u, const unsigned char* bytes, std::size_t count)
{
    if (u < 0 || u >= unitCount)
        return;
    Unit& unit = units[static_cast<std::size_t>(u)];
    if (!unit.out || !unit.out->isPortOpen())
        return;
    try {
        unit.out->sendMessage(bytes, count);
    } catch (const RtMidiError&) {
        unit.out->closePort();   // unplugged: looked for again by poll
        unit.outName.clear();
    }
}

const char* EvolverLink::unitName(int unit)
{
    static constexpr const char* names[unitCount] = {"A", "B", "C", "D"};
    return names[std::clamp(unit, 0, unitCount - 1)];
}

const char* EvolverLink::outKey(int unit)
{
    static constexpr const char* keys[unitCount] = {"evolver.a.out", "evolver.b.out", "evolver.c.out", "evolver.d.out"};
    return keys[std::clamp(unit, 0, unitCount - 1)];
}

const char* EvolverLink::inKey(int unit)
{
    static constexpr const char* keys[unitCount] = {"evolver.a.in", "evolver.b.in", "evolver.c.in", "evolver.d.in"};
    return keys[std::clamp(unit, 0, unitCount - 1)];
}

EvolverLink::EvolverLink(const Prefs& prefs) : impl(std::make_unique<Impl>(prefs)) {}

EvolverLink::~EvolverLink() = default;

void EvolverLink::sendParam(int unit, int number, int value)
{
    std::uint8_t message[evolver::parameterMessageLength];
    const std::size_t n = evolver::buildParameter(number, value, message);
    impl->send(unit, message, n);
}

void EvolverLink::sendProgram(int unit, const std::uint8_t* program)
{
    std::uint8_t message[evolver::editBufferMessageLength];
    const std::size_t n = evolver::buildEditBufferDump(program, message);
    impl->send(unit, message, n);
}

void EvolverLink::requestProgram(int unit)
{
    const unsigned char request[] = {evolver::sysexStart, evolver::dsiId, evolver::evolverId, evolver::fileVersion,
                                     static_cast<unsigned char>(evolver::SysExKind::requestEditBuffer), evolver::sysexEnd};
    impl->send(unit, request, sizeof request);
}

void EvolverLink::sendMain(int unit, int number, int value)
{
    const unsigned char message[] = {evolver::sysexStart, evolver::dsiId, evolver::evolverId, evolver::fileVersion, 0x09,
                                     static_cast<unsigned char>(number & 0x0F), static_cast<unsigned char>(value & 0x0F),
                                     static_cast<unsigned char>((value >> 4) & 0x0F), evolver::sysexEnd};
    impl->send(unit, message, sizeof message);
}

void EvolverLink::sendShort(int unit, int status, int data1, int data2)
{
    const unsigned char message[] = {static_cast<unsigned char>((status & 0xF0) | ((channelOf(unit) - 1) & 0x0F)),
                                     static_cast<unsigned char>(data1 & 0x7F), static_cast<unsigned char>(data2 & 0x7F)};
    impl->send(unit, message, (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 ? 2 : 3);
}

void EvolverLink::poll(const Handlers& handlers)
{
    for (int u = 0; u < unitCount; ++u) {
        impl->open(u);
        Impl::Unit& unit = impl->units[static_cast<std::size_t>(u)];
        if (unit.out && unit.out->isPortOpen() && !unit.announced) {
            unit.announced = true;
            if (handlers.connected)
                handlers.connected(u);
        }
        if (!unit.in || !unit.in->isPortOpen())
            continue;
        for (int guard = 0; guard < 256; ++guard) {   // a burst is read over a few frames, not in one
            try {
                unit.in->getMessage(&impl->message);
            } catch (const RtMidiError&) {
                unit.in->closePort();
                unit.inName.clear();
                break;
            }
            if (impl->message.empty())
                break;
            const std::uint8_t* msg = impl->message.data();
            const std::size_t len = impl->message.size();
            if (msg[0] != evolver::sysexStart)
                continue;
            int number = 0, value = 0;
            const int kind = evolver::parseParameter(msg, len, number, value);
            if (kind == static_cast<int>(evolver::SysExKind::programParameter)) {
                if (handlers.param)
                    handlers.param(u, number, value);
                continue;
            }
            std::uint8_t program[programBytes + 8];
            if (kind == 0 && evolver::parseProgramDump(msg, len, program, nullptr, nullptr) && handlers.program)
                handlers.program(u, program);
        }
    }
}

bool EvolverLink::isConnected(int unit) const
{
    if (unit < 0 || unit >= unitCount)
        return false;
    const Impl::Unit& u = impl->units[static_cast<std::size_t>(unit)];
    return u.out && u.out->isPortOpen();
}

std::string EvolverLink::outPort(int unit) const
{
    return unit >= 0 && unit < unitCount ? impl->units[static_cast<std::size_t>(unit)].outName : std::string();
}

std::string EvolverLink::inPort(int unit) const
{
    return unit >= 0 && unit < unitCount ? impl->units[static_cast<std::size_t>(unit)].inName : std::string();
}

void EvolverLink::reconnect()
{
    for (Impl::Unit& unit : impl->units) {
        try {
            if (unit.out) unit.out->closePort();
            if (unit.in) unit.in->closePort();
        } catch (const RtMidiError&) {
        }
        unit.outName.clear();
        unit.inName.clear();
        unit.nextTry = {};
        unit.announced = false;
    }
}
