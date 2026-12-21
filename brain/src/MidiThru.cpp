#include "MidiThru.hpp"

#include "MidiHub.hpp"
#include "Prefs.hpp"

#include <RtMidi.h>

#include <algorithm>
#include <sstream>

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
    int destination = 0;
    std::unique_ptr<RtMidiIn> in;
    MidiHub* hub = nullptr;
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
        if (r->name == MidiHub::displayName(alsaName)) r->in.reset();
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
                    if (message && !message->empty() && rt->hub && rt->destination > 0) rt->hub->send(rt->destination, *message);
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
