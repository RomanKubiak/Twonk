#include "MidiThru.hpp"

#include "MidiHub.hpp"
#include "SESSION/Prefs.hpp"

#include <RtMidi.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <sstream>

/// @file MidiThru.cpp
/// @brief The patches, their ports and the notes they hold.

namespace {
constexpr const char* prefsKey = "midi.thru";   ///< "port name<TAB>destination" a line each

/// @brief Whether an ALSA port is one of the core's own (its virtual ports, a probe) - not
///        something to patch.
bool ownPort(const std::string& name)
{
    return name.find("twonk") != std::string::npos || name.find("groovecan") != std::string::npos || name.find("RtMidi") != std::string::npos ||
           name.find("Midi Through") != std::string::npos;
}
}  // namespace

struct MidiThru::Route {
    std::string name;   ///< the port's display name
    std::atomic<int> destination{0};
    std::unique_ptr<RtMidiIn> in;
    MidiHub* hub = nullptr;
    std::mutex heldLock;                       ///< Of the two below: the input's thread and the UI's. Never held while @c in is closed.
    std::map<std::pair<int, int>, int> held;   ///< channel, note -> where it sounds
    std::map<std::pair<int, int>, int> pedals; ///< channel, controller (128: the bend) -> where it is off its rest

    ~Route()
    {
        in.reset();
        release();
    }
    void message(const std::vector<unsigned char>& m)
    {
        const int to = destination;
        if (m.empty() || !hub || to <= 0) return;
        const int status = m[0] & 0xf0, channel = m[0] & 0x0f;
        if (m.size() == 3 && m[0] < 0xf0) {
            const std::lock_guard<std::mutex> guard(heldLock);
            const std::pair<int, int> note{channel, m[1]};
            if (status == 0x90 && m[2] > 0) held[note] = to;
            else if (status == 0x80 || status == 0x90) {
                const auto it = held.find(note);
                const int at = it != held.end() ? it->second : to;   // an end goes where its start went
                if (it != held.end()) held.erase(it);
                hub->send(at, m);
                return;
            } else if (status == 0xe0 || (status == 0xb0 && m[1] >= 64 && m[1] <= 69)) {
                const std::pair<int, int> what{channel, status == 0xe0 ? 128 : m[1]};
                if (status == 0xe0 ? (m[2] != 64 || m[1] != 0) : m[2] > 0) pedals[what] = to;
                else pedals.erase(what);
            }
        }
        hub->send(to, m);
    }
    /// @brief The port is closed: what it held is let go, or it would sound for good.
    void release()
    {
        const std::lock_guard<std::mutex> guard(heldLock);
        for (const auto& [n, to] : held) hub->send(to, {static_cast<unsigned char>(0x80 | n.first), static_cast<unsigned char>(n.second), 0});
        for (const auto& [c, to] : pedals)
            if (c.second == 128) hub->send(to, {static_cast<unsigned char>(0xe0 | c.first), 0, 64});
            else hub->send(to, {static_cast<unsigned char>(0xb0 | c.first), static_cast<unsigned char>(c.second), 0});
        held.clear(), pedals.clear();
    }
};

MidiThru::MidiThru(MidiHub& h, Prefs& p) : hub(h), prefs(p)
{
    std::istringstream text(prefs.get(prefsKey));
    std::string line;
    while (std::getline(text, line)) {
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        auto r = std::make_unique<Route>();
        r->name = line.substr(0, tab);
        r->destination = std::atoi(line.c_str() + tab + 1);
        r->hub = &hub;
        if (r->destination > 0) routes.push_back(std::move(r));
    }
    refresh();
}

MidiThru::~MidiThru() = default;

std::vector<std::string> MidiThru::ports()
{
    std::vector<std::string> out;
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk thru probe");
        for (unsigned int i = 0; i < probe.getPortCount(); ++i) {
            const std::string name = MidiHub::displayName(probe.getPortName(i));
            if (!ownPort(probe.getPortName(i)) && std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
        }
    } catch (const RtMidiError&) {
    }
    lastPorts = out;
    return out;
}

int MidiThru::destination(const std::string& name) const
{
    std::lock_guard<std::mutex> guard(lock);
    for (const auto& r : routes)
        if (r->name == name) return r->destination;
    return 0;
}

void MidiThru::patch(const std::string& name, int destination)
{
    {
        std::lock_guard<std::mutex> guard(lock);
        auto it = std::find_if(routes.begin(), routes.end(), [&](const auto& r) { return r->name == name; });
        if (destination <= 0) {
            if (it != routes.end()) routes.erase(it);   // closing its port with it
        } else if (it != routes.end()) {
            (*it)->destination = destination;
        } else {
            auto r = std::make_unique<Route>();
            r->name = name;
            r->destination = destination;
            r->hub = &hub;
            routes.push_back(std::move(r));
        }
    }
    save();
    refresh();
}

void MidiThru::save()
{
    std::lock_guard<std::mutex> guard(lock);
    std::string text;
    for (const auto& r : routes) text += r->name + "\t" + std::to_string(r->destination) + "\n";
    prefs.set(prefsKey, text);
}

void MidiThru::portGone(const std::string& alsaName)
{
    std::lock_guard<std::mutex> guard(lock);
    for (auto& r : routes)
        if (r->name == MidiHub::displayName(alsaName)) r->in.reset(), r->release();
}

void MidiThru::refresh()
{
    std::lock_guard<std::mutex> guard(lock);
    for (auto& r : routes) {
        if (r->in && r->in->isPortOpen()) continue;
        try {
            auto in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk thru", 1024);
            for (unsigned int i = 0; i < in->getPortCount(); ++i) {
                if (MidiHub::displayName(in->getPortName(i)) != r->name || ownPort(in->getPortName(i))) continue;
                Route* route = r.get();
                in->setCallback([](double, std::vector<unsigned char>* message, void* user) {
                    auto* rt = static_cast<Route*>(user);
                    if (message) rt->message(*message);
                }, route);
                in->ignoreTypes(true, true, true);   // no sysex, clock or active sensing through
                in->openPort(i, "twonk thru in");
                r->in = std::move(in);
                break;
            }
        } catch (const RtMidiError&) {
        }
    }
}
