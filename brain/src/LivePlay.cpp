#include "LivePlay.hpp"

#include "LiveKeys.hpp"
#include "MidiHub.hpp"
#include "MidiNames.hpp"

#include <RtMidi.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <map>

namespace {

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

bool LivePlay::ownPort(const std::string& alsaName)
{
    const std::string l = lower(alsaName);
    return l.find("twonk") != std::string::npos || l.find("groovecan") != std::string::npos || l.find("rtmidi") != std::string::npos || l.find("midi through") != std::string::npos;
}

bool LivePlay::modulePort(const std::string& name)
{
    const std::string l = lower(name);
    for (const char* m : {"prophet", "evolver", "teensy", "odyssey", "oddy", "mangler"})
        if (l.find(m) != std::string::npos) return true;
    return false;
}

struct LivePlay::Impl {
    MidiHub& hub;
    EvolverSend evolver;

    mutable std::mutex lock;   // route, held, queue
    Route current;
    std::map<int, Route> held;   // note -> where its start went (one per note: the last)
    std::vector<Queued> queue;
    std::vector<Forwarded> forwarded;
    std::atomic<long long> lastNoteNs{0};

    struct Port {
        std::string name;   // the ALSA name it was opened by
        std::unique_ptr<RtMidiIn> in;
    };
    std::vector<std::unique_ptr<Port>> ports;

    Impl(MidiHub& h, EvolverSend e) : hub(h), evolver(std::move(e)) {}

    void deliver(const Route& r, const unsigned char* b, std::size_t n)
    {
        const int status = b[0] & 0xf0;
        switch (r.kind) {
        case Route::hub: {
            std::vector<unsigned char> out(b, b + n);
            out[0] = static_cast<unsigned char>(status | (r.channel & 15));
            hub.send(r.destination, out);
            break;
        }
        case Route::evolver: {
            const int unit = r.unit, d1 = n > 1 ? b[1] : 0, d2 = n > 2 ? b[2] : 0;
            EvolverSend send = evolver;
            if (send) hub.callAt(0.0, [send, unit, status, d1, d2] { send(unit, status, d1, d2); }, status == 0x80);
            break;
        }
        case Route::queued: {
            Queued q;
            q.route = r;
            for (std::size_t i = 0; i < n && i < 3; ++i) q.bytes[i] = b[i];
            queue.push_back(q);
            if (queue.size() > 4096) queue.erase(queue.begin(), queue.begin() + 1024);
            break;
        }
        default: break;
        }
    }

    // the input thread
    void message(const std::vector<unsigned char>& m)
    {
        if (m.empty() || m[0] < 0x80 || m[0] >= 0xf0) return;   // channel messages only (clock and SysEx stay out)
        const int status = m[0] & 0xf0;
        const std::size_t n = (status == 0xc0 || status == 0xd0) ? 2 : 3;
        if (m.size() < n) return;
        std::lock_guard<std::mutex> g(lock);
        if (status == 0x90 && m[2] > 0) {
            held[m[1]] = current;
            live::noteOn(m[1]);
            lastNoteNs.store(std::chrono::steady_clock::now().time_since_epoch().count(), std::memory_order_relaxed);
            deliver(current, m.data(), n);
        } else if (status == 0x80 || status == 0x90) {
            const auto it = held.find(m[1]);
            const Route r = it != held.end() ? it->second : current;
            if (it != held.end()) held.erase(it);
            live::noteOff(m[1]);
            deliver(r, m.data(), n);
        } else if (status == 0xc0) {
            // program changes stay with the instrument's own pickers
        } else {
            deliver(current, m.data(), n);   // bend, mod wheel, pedals, aftertouch
            if (status == 0xb0 && current.kind == Route::hub && forwarded.size() < 4096) {
                Forwarded f;
                f.destination = current.destination;
                f.channel = current.channel;
                f.bytes = {m[0], m[1], m[2]};
                forwarded.push_back(f);
            }
            if (status == 0xe0) live::setBend(m[2] << 7 | m[1]);
            else if (status == 0xb0 && m[1] == 1) live::setMod(m[2]);
            else if (status == 0xb0 && (m[1] == 123 || m[1] == 120)) live::allOff();
            if (status == 0xb0 && (m[1] == 123 || m[1] == 120))
                for (auto it = held.begin(); it != held.end();) {   // all notes off: everywhere a note is held
                    if (!(it->second == current)) {
                        const unsigned char off[3] = {static_cast<unsigned char>(0x80), static_cast<unsigned char>(it->first), 0};
                        deliver(it->second, off, 3);
                    }
                    it = held.erase(it);
                }
        }
    }
};

LivePlay::LivePlay(MidiHub& hub, EvolverSend evolver) : impl(std::make_unique<Impl>(hub, std::move(evolver))) {}

LivePlay::~LivePlay()
{
    for (auto& p : impl->ports)
        if (p->in) p->in->closePort();
}

void LivePlay::setRoute(const Route& route)
{
    std::lock_guard<std::mutex> g(impl->lock);
    impl->current = route;
}

LivePlay::Route LivePlay::route() const
{
    std::lock_guard<std::mutex> g(impl->lock);
    return impl->current;
}

void LivePlay::listen(const std::vector<std::string>& exclude, const std::vector<std::string>& include)
{
    std::vector<std::string> want;
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk live probe");
        for (unsigned i = 0; i < probe.getPortCount(); ++i) {
            const std::string name = probe.getPortName(i);
            if (ownPort(name)) continue;
            const auto in = [&](const std::vector<std::string>& list) {
                return std::any_of(list.begin(), list.end(), [&](const std::string& e) {
                    return !e.empty() && (samePort(e, name) || MidiHub::displayName(name) == e || samePort(e, MidiHub::displayName(name)));
                });
            };
            const bool skip = in(exclude) || (modulePort(name) && !in(include));
            if (!skip && std::find(want.begin(), want.end(), name) == want.end()) want.push_back(name);
        }
    } catch (const RtMidiError&) {
        return;
    }
    // close the ones not wanted any more (ALSA's numbers change at a replug: compare the keys)
    auto& ports = impl->ports;
    ports.erase(std::remove_if(ports.begin(), ports.end(), [&](const std::unique_ptr<Impl::Port>& p) {
                    const bool keep = std::any_of(want.begin(), want.end(), [&](const std::string& w) { return w == p->name; });
                    if (!keep && p->in) p->in->closePort();
                    return !keep;
                }),
                ports.end());
    for (const std::string& w : want) {
        if (std::any_of(ports.begin(), ports.end(), [&](const std::unique_ptr<Impl::Port>& p) { return p->name == w; })) continue;
        try {
            auto port = std::make_unique<Impl::Port>();
            port->name = w;
            port->in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk live", 1024);
            for (unsigned i = 0; i < port->in->getPortCount(); ++i) {
                if (port->in->getPortName(i) != w) continue;
                Impl* self = impl.get();
                port->in->setCallback([](double, std::vector<unsigned char>* message, void* user) {
                    if (message) static_cast<Impl*>(user)->message(*message);
                }, self);
                port->in->ignoreTypes(true, true, true);   // SysEx, timing and active sensing stay out
                port->in->openPort(i, "twonk live in");
                ports.push_back(std::move(port));
                break;
            }
        } catch (const RtMidiError&) {
        }
    }
}

void LivePlay::portGone(const std::string& alsaName)
{
    auto& ports = impl->ports;
    ports.erase(std::remove_if(ports.begin(), ports.end(), [&](const std::unique_ptr<Impl::Port>& p) { return p->name == alsaName; }), ports.end());
}

std::vector<std::string> LivePlay::ports() const
{
    std::vector<std::string> out;
    for (const auto& p : impl->ports) out.push_back(MidiHub::displayName(p->name));
    return out;
}

std::vector<LivePlay::Queued> LivePlay::take()
{
    std::lock_guard<std::mutex> g(impl->lock);
    std::vector<Queued> out;
    out.swap(impl->queue);
    return out;
}

std::vector<LivePlay::Forwarded> LivePlay::takeForwarded()
{
    std::lock_guard<std::mutex> g(impl->lock);
    std::vector<Forwarded> out;
    out.swap(impl->forwarded);
    return out;
}

double LivePlay::sinceNote() const
{
    const long long t = impl->lastNoteNs.load(std::memory_order_relaxed);
    if (t == 0) return 1e9;
    const long long now = std::chrono::steady_clock::now().time_since_epoch().count();
    return static_cast<double>(now - t) * 1e-9 *
           (static_cast<double>(std::chrono::steady_clock::period::num) * 1e9 / static_cast<double>(std::chrono::steady_clock::period::den));
}
