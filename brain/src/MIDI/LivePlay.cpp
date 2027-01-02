#include "LivePlay.hpp"

#include "LiveKeys.hpp"
#include "MidiHub.hpp"
#include "MidiNames.hpp"
#include "SeqInputs.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <map>

/// @file LivePlay.cpp
/// @brief Controllers' messages to where they are to sound, on the input thread.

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
    struct Held {
        Route route;
        std::string port;
    };
    std::map<int, Held> held;   // note -> where its start went and who holds it (one per note: the last)
    std::map<std::pair<std::string, int>, Route> turned;   // port, controller (or bend) -> where it was put off its rest: the pedals, the bend
    static constexpr int bend = 128;
    std::vector<Queued> queue;
    std::vector<Forwarded> forwarded;
    std::vector<Heard> heard;
    std::atomic<long long> lastNoteNs{0};

    SeqInputs inputs{"twonk live", [this](const std::string& port, const unsigned char* bytes, std::size_t count, std::chrono::steady_clock::time_point at) {
                         message(port, std::vector<unsigned char>(bytes, bytes + count), at);
                     }};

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
    void message(const std::string& port, const std::vector<unsigned char>& m, std::chrono::steady_clock::time_point at)
    {
        if (m.empty() || m[0] < 0x80 || m[0] >= 0xf0) return;   // channel messages only (clock and SysEx stay out)
        const int status = m[0] & 0xf0;
        const std::size_t n = (status == 0xc0 || status == 0xd0) ? 2 : 3;
        if (m.size() < n) return;
        std::lock_guard<std::mutex> g(lock);
        if ((status == 0x90 || status == 0x80) && heard.size() < 4096)
            heard.push_back({status == 0x90 && m[2] > 0, m[1], m[2], m[0] & 15, at});
        if (status == 0x90 && m[2] > 0) {
            held[m[1]] = {current, port};
            live::noteOn(m[1]);
            lastNoteNs.store(std::chrono::steady_clock::now().time_since_epoch().count(), std::memory_order_relaxed);
            deliver(current, m.data(), n);
        } else if (status == 0x80 || status == 0x90) {
            const auto it = held.find(m[1]);
            const Route r = it != held.end() ? it->second.route : current;
            if (it != held.end()) held.erase(it);
            live::noteOff(m[1]);
            deliver(r, m.data(), n);
        } else if (status == 0xc0) {
            // program changes stay with the instrument's own pickers
        } else {
            deliver(current, m.data(), n);   // bend, mod wheel, pedals, aftertouch
            if (status == 0xe0 || (status == 0xb0 && m[1] >= 64 && m[1] <= 69)) {
                const std::pair<std::string, int> what{port, status == 0xe0 ? bend : m[1]};
                if (status == 0xe0 ? (m[2] != 64 || m[1] != 0) : m[2] > 0) turned[what] = current;
                else turned.erase(what);
            }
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
                    if (!(it->second.route == current)) {
                        const unsigned char off[3] = {static_cast<unsigned char>(0x80), static_cast<unsigned char>(it->first), 0};
                        deliver(it->second.route, off, 3);
                    }
                    it = held.erase(it);
                }
        }
    }

    /// @brief @p port is listened to no more (unplugged, or somebody else's now): what it held is let go, or it
    ///        would sound for good - nobody is there to send the ends.
    void release(const std::string& port)
    {
        std::lock_guard<std::mutex> g(lock);
        const auto now = std::chrono::steady_clock::now();
        for (auto it = held.begin(); it != held.end();) {
            if (it->second.port != port) { ++it; continue; }
            const unsigned char off[3] = {0x80, static_cast<unsigned char>(it->first), 0};
            deliver(it->second.route, off, 3);
            live::noteOff(it->first);
            if (heard.size() < 4096) heard.push_back({false, it->first, 0, 0, now});
            it = held.erase(it);
        }
        for (auto it = turned.begin(); it != turned.end();) {
            if (it->first.first != port) { ++it; continue; }
            const bool isBend = it->first.second == bend;
            const unsigned char rest[3] = {static_cast<unsigned char>(isBend ? 0xe0 : 0xb0), static_cast<unsigned char>(isBend ? 0 : it->first.second), static_cast<unsigned char>(isBend ? 64 : 0)};
            deliver(it->second, rest, 3);
            if (isBend) live::setBend(8192);
            it = turned.erase(it);
        }
    }
};

LivePlay::LivePlay(MidiHub& hub, EvolverSend evolver) : impl(std::make_unique<Impl>(hub, std::move(evolver))) {}

LivePlay::~LivePlay() = default;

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
    for (const std::string& name : impl->inputs.list()) {
        if (ownPort(name)) continue;
        const auto in = [&](const std::vector<std::string>& list) {
            return std::any_of(list.begin(), list.end(), [&](const std::string& e) {
                return !e.empty() && (samePort(e, name) || MidiHub::displayName(name) == e || samePort(e, MidiHub::displayName(name)));
            });
        };
        if (!in(exclude) && (!modulePort(name) || in(include))) want.push_back(name);
    }
    const std::vector<std::string> before = impl->inputs.open();
    impl->inputs.set(want);
    for (const std::string& p : before)
        if (std::find(want.begin(), want.end(), p) == want.end()) impl->release(p);
}

void LivePlay::hear(const std::string& from, const std::vector<unsigned char>& message)
{
    impl->message(from, message, std::chrono::steady_clock::now());
}

void LivePlay::portGone(const std::string& alsaName)
{
    impl->inputs.forget(alsaName);
    impl->release(alsaName);
}

std::vector<std::string> LivePlay::ports() const
{
    std::vector<std::string> out;
    for (const std::string& p : impl->inputs.open()) out.push_back(MidiHub::displayName(p));
    return out;
}

std::vector<LivePlay::Queued> LivePlay::take()
{
    std::lock_guard<std::mutex> g(impl->lock);
    std::vector<Queued> out;
    out.swap(impl->queue);
    return out;
}

std::vector<LivePlay::Heard> LivePlay::takeHeard()
{
    std::lock_guard<std::mutex> g(impl->lock);
    std::vector<Heard> out;
    out.swap(impl->heard);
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
