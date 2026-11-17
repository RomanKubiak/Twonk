#include "MidiHub.hpp"

#include "MidiNames.hpp"
#include "Prefs.hpp"

#include "RtMidi.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

/// @file MidiHub.cpp
/// @brief The scheduled MIDI output to the destinations.

namespace {

using Clock = std::chrono::steady_clock;

/// @brief One message waiting for its time.
struct Pending {
    Clock::time_point at;
    int destination = 0;
    std::array<unsigned char, 3> bytes{};
    bool noteOff = false;   ///< the end of a note: kept, and sent at once, by allNotesOff
};

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

struct MidiHub::Impl {
    const Prefs& prefs;
    std::mutex lock;
    std::condition_variable wake;
    std::vector<Pending> queue;   ///< kept sorted by time
    bool stopping = false;
    std::thread worker;

    /// @brief One output per destination, opened on first use.
    struct Port {
        std::unique_ptr<RtMidiOut> out;
        std::string name;          ///< the port it has open, "" = none
        Clock::time_point nextTry{};
    };
    std::array<Port, destinationCount> ports;

    explicit Impl(const Prefs& p) : prefs(p) {}

    std::string wanted(int destination) const;
    bool ensure(int destination);   ///< worker thread, lock held
    void run();
};

std::string MidiHub::Impl::wanted(int destination) const
{
    switch (destination) {
    case oddy: return prefs.get(Prefs::odysseyOut);
    case evo: return prefs.get(Prefs::evolverOut);
    default: return destination >= extA && destination <= extD ? prefs.get(prefsKey(destination)) : std::string();
    }
}

bool MidiHub::Impl::ensure(int destination)
{
    Port& port = ports[static_cast<std::size_t>(destination)];
    if (port.out && port.out->isPortOpen())
        return true;
    const Clock::time_point now = Clock::now();
    if (now < port.nextTry)
        return false;
    port.nextTry = now + std::chrono::seconds(2);   // a missing synth is looked for again, not on every note
    try {
        if (!port.out)
            port.out = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "groovecan notes");
        const std::string chosen = wanted(destination);
        // with nothing chosen, the board and the Teensy are found by name; an EXT slot needs a choice
        const char* fallback = destination == oddy ? "odyssey" : destination == evo ? "teensy" : nullptr;
        if (chosen.empty() && !fallback)
            return false;
        const unsigned int count = port.out->getPortCount();
        for (unsigned int i = 0; i < count; ++i) {
            const std::string name = port.out->getPortName(i);
            const bool match = chosen.empty() ? lower(name).find(fallback) != std::string::npos : samePort(name, chosen);
            if (!match || lower(name).find("groovecan") != std::string::npos)
                continue;
            port.out->openPort(i, "groovecan notes");
            port.name = name;
            std::printf("midi: %s -> %s\n", destinationName(destination), name.c_str());
            return true;
        }
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "midi: %s: %s\n", destinationName(destination), error.getMessage().c_str());
    }
    return false;
}

void MidiHub::Impl::run()
{
    std::unique_lock<std::mutex> guard(lock);
    while (!stopping) {
        if (queue.empty()) {
            wake.wait(guard);
            continue;
        }
        const Clock::time_point due = queue.front().at;
        if (Clock::now() < due) {
            wake.wait_until(guard, due);
            continue;
        }
        const Pending message = queue.front();
        queue.erase(queue.begin());
        if (!ensure(message.destination))
            continue;
        Port& port = ports[static_cast<std::size_t>(message.destination)];
        try {
            port.out->sendMessage(message.bytes.data(), message.bytes.size());
        } catch (const RtMidiError&) {
            port.out->closePort();   // gone (unplugged): looked for again on a later message
            port.name.clear();
        }
    }
}

const char* MidiHub::destinationName(int destination)
{
    static constexpr const char* names[destinationCount] = {"OFF", "ODDY", "EVO", "EXT A", "EXT B", "EXT C", "EXT D"};
    return names[std::clamp(destination, 0, destinationCount - 1)];
}

const char* MidiHub::prefsKey(int destination)
{
    static constexpr const char* keys[] = {"midi.ext.a", "midi.ext.b", "midi.ext.c", "midi.ext.d"};
    return destination >= extA && destination <= extD ? keys[destination - extA] : "";
}

MidiHub::MidiHub(const Prefs& prefs) : impl(std::make_unique<Impl>(prefs))
{
    impl->worker = std::thread([this] { impl->run(); });
}

MidiHub::~MidiHub()
{
    allNotesOff();
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        impl->stopping = true;
    }
    impl->wake.notify_all();
    impl->worker.join();
}

void MidiHub::note(int destination, int channel, int key, int velocity, double delay, double length)
{
    if (destination <= off || destination >= destinationCount)
        return;
    const unsigned char ch = static_cast<unsigned char>(std::clamp(channel, 1, 16) - 1);
    const unsigned char k = static_cast<unsigned char>(std::clamp(key, 0, 127));
    const unsigned char v = static_cast<unsigned char>(std::clamp(velocity, 1, 127));
    const Clock::time_point on = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(std::max(0.0, delay)));
    const Clock::time_point offAt = on + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(std::max(0.001, length)));
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        auto insert = [this](const Pending& p) {
            impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                                [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
        };
        insert({on, destination, {static_cast<unsigned char>(0x90 | ch), k, v}, false});
        insert({offAt, destination, {static_cast<unsigned char>(0x80 | ch), k, 0}, true});
    }
    impl->wake.notify_all();
}

void MidiHub::noteOn(int destination, int channel, int key, int velocity)
{
    if (destination <= off || destination >= destinationCount)
        return;
    const unsigned char ch = static_cast<unsigned char>(std::clamp(channel, 1, 16) - 1);
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        const Pending p{Clock::now(), destination,
                        {static_cast<unsigned char>(0x90 | ch), static_cast<unsigned char>(std::clamp(key, 0, 127)),
                         static_cast<unsigned char>(std::clamp(velocity, 1, 127))}, false};
        impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                            [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
    }
    impl->wake.notify_all();
}

void MidiHub::noteOff(int destination, int channel, int key)
{
    if (destination <= off || destination >= destinationCount)
        return;
    const unsigned char ch = static_cast<unsigned char>(std::clamp(channel, 1, 16) - 1);
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        const Pending p{Clock::now(), destination,
                        {static_cast<unsigned char>(0x80 | ch), static_cast<unsigned char>(std::clamp(key, 0, 127)), 0}, true};
        impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                            [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
    }
    impl->wake.notify_all();
}

void MidiHub::controller(int destination, int channel, int number, int value, double delay)
{
    if (destination <= off || destination >= destinationCount)
        return;
    const unsigned char ch = static_cast<unsigned char>(std::clamp(channel, 1, 16) - 1);
    const Clock::time_point at = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(std::max(0.0, delay)));
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        const Pending p{at, destination,
                        {static_cast<unsigned char>(0xB0 | ch), static_cast<unsigned char>(std::clamp(number, 0, 127)),
                         static_cast<unsigned char>(std::clamp(value, 0, 127))}, false};
        impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                            [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
    }
    impl->wake.notify_all();
}

void MidiHub::allNotesOff()
{
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        // whatever was still to start is dropped; whatever is sounding ends now
        impl->queue.erase(std::remove_if(impl->queue.begin(), impl->queue.end(), [](const Pending& p) { return !p.noteOff; }),
                          impl->queue.end());
        for (Pending& p : impl->queue)
            p.at = Clock::now();
    }
    impl->wake.notify_all();
}

void MidiHub::reconnect()
{
    std::lock_guard<std::mutex> guard(impl->lock);
    for (Impl::Port& port : impl->ports) {
        if (port.out && port.out->isPortOpen())
            port.out->closePort();
        port.name.clear();
        port.nextTry = {};
    }
}

std::string MidiHub::portOf(int destination) const
{
    if (destination <= off || destination >= destinationCount)
        return {};
    std::lock_guard<std::mutex> guard(impl->lock);
    return impl->ports[static_cast<std::size_t>(destination)].name;
}
