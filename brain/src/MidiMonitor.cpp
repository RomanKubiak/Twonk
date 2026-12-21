#include "MidiMonitor.hpp"

#include "MidiHub.hpp"

#include <RtMidi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>

// ---- listening --------------------------------------------------------------------------------

struct MidiMonitor::Impl {
    MidiMonitor& owner;
    mutable std::mutex lock;
    std::deque<Line> lines;
    std::uint64_t added = 0;
    MidiDecoder decoder;
    double listedAt = -100.0;

    struct Port {
        Impl* impl = nullptr;
        std::string name;    // ALSA's
        std::string shown;   // as people say it
        bool odyssey = false;   // the odyssey board: its status heartbeat comes in on it
        std::unique_ptr<RtMidiIn> in;
    };
    std::vector<std::unique_ptr<Port>> ports;

    explicit Impl(MidiMonitor& o) : owner(o) {}

    static std::string clockText()
    {
        const auto now = std::chrono::system_clock::now();
        const std::time_t secs = std::chrono::system_clock::to_time_t(now);
        const int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
        std::tm tm{};
        localtime_r(&secs, &tm);
        char t[16];
        std::snprintf(t, sizeof t, "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min, tm.tm_sec, ms);
        return t;
    }

    void message(const Port& port, const std::vector<unsigned char>& m)
    {
        if (m.empty() || owner.paused) return;
        if (!owner.showClock && (m[0] == 0xf8 || m[0] == 0xfe)) return;
        // the odyssey's status (load, voices, clock, peak...: limbs/odyssey/include/Midi.hpp), for the status bar
        if (!owner.showStatus && port.odyssey && m.size() >= 3 && m[0] == 0xBF && m[1] >= 20 && m[1] <= 29) return;
        const std::string t = clockText();
        std::lock_guard<std::mutex> g(lock);
        const std::vector<std::string> texts = decoder.feed(port.shown, m.data(), m.size());
        for (std::size_t i = 0; i < texts.size(); ++i) {
            Line l;
            l.time = t;
            l.source = port.shown;
            l.text = texts[i];
            l.kind = i > 0 ? 1 : m[0] >= 0xf0 ? 2 : 0;
            lines.push_back(std::move(l));
            ++added;
        }
        while (lines.size() > maxLines) lines.pop_front();
    }
};

MidiMonitor::MidiMonitor() : impl(std::make_unique<Impl>(*this)) {}

MidiMonitor::~MidiMonitor()
{
    for (auto& p : impl->ports)
        if (p->in) p->in->closePort();
}

void MidiMonitor::poll(double now)
{
    if (now - impl->listedAt < 2.0) return;
    impl->listedAt = now;
    std::vector<std::string> there;
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk monitor probe");
        for (unsigned i = 0; i < probe.getPortCount(); ++i) {
            const std::string name = probe.getPortName(i);
            std::string l = name;
            for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (l.find("twonk") != std::string::npos || l.find("groovecan") != std::string::npos || l.find("rtmidi") != std::string::npos || l.find("midi through") != std::string::npos) continue;
            there.push_back(name);
        }
    } catch (const RtMidiError&) {
        return;
    }
    auto& ports = impl->ports;
    ports.erase(std::remove_if(ports.begin(), ports.end(), [&](const std::unique_ptr<Impl::Port>& p) {
                    const bool keep = std::find(there.begin(), there.end(), p->name) != there.end();
                    if (!keep && p->in) p->in->closePort();
                    return !keep;
                }),
                ports.end());
    for (const std::string& name : there) {
        if (std::any_of(ports.begin(), ports.end(), [&](const std::unique_ptr<Impl::Port>& p) { return p->name == name; })) continue;
        try {
            auto port = std::make_unique<Impl::Port>();
            port->impl = impl.get();
            port->name = name;
            port->shown = MidiHub::displayName(name);
            std::string l = name;
            for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            port->odyssey = l.find("odyssey") != std::string::npos;
            port->in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk monitor", 1024);
            for (unsigned i = 0; i < port->in->getPortCount(); ++i) {
                if (port->in->getPortName(i) != name) continue;
                port->in->setCallback([](double, std::vector<unsigned char>* message, void* user) {
                    const auto* p = static_cast<const Impl::Port*>(user);
                    if (message) p->impl->message(*p, *message);
                }, port.get());
                port->in->ignoreTypes(false, false, false);   // SysEx, clock and sensing too (filtered above)
                port->in->openPort(i, "twonk monitor in");
                ports.push_back(std::move(port));
                break;
            }
        } catch (const RtMidiError&) {
        }
    }
}

void MidiMonitor::portChanged(const std::string& alsaName, bool plugged, const std::string& text)
{
    impl->listedAt = -100.0;
    if (!plugged) {   // closed now: back at once under the same name, it would pass for the old one
        auto& ports = impl->ports;
        ports.erase(std::remove_if(ports.begin(), ports.end(), [&](const std::unique_ptr<Impl::Port>& p) { return p->name == alsaName; }), ports.end());
    }
    if (paused) return;
    std::lock_guard<std::mutex> g(impl->lock);
    impl->lines.push_back({Impl::clockText(), MidiHub::displayName(alsaName), text, plugged ? 3 : 4});
    ++impl->added;
    while (impl->lines.size() > maxLines) impl->lines.pop_front();
}

std::vector<MidiMonitor::Line> MidiMonitor::lines(std::uint64_t* added) const
{
    std::lock_guard<std::mutex> g(impl->lock);
    if (added) *added = impl->added;
    return {impl->lines.begin(), impl->lines.end()};
}

void MidiMonitor::clear()
{
    std::lock_guard<std::mutex> g(impl->lock);
    impl->lines.clear();
    ++impl->added;
}
