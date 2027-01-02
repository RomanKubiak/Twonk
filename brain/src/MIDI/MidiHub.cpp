#include "MidiHub.hpp"

#include "MidiNames.hpp"
#include "SESSION/Prefs.hpp"
#include "CORE/Realtime.hpp"

#include "RtMidi.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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
    Pending() = default;
    Pending(Clock::time_point at, int destination, std::array<unsigned char, 3> bytes, bool noteOff)
        : at(at), destination(destination), bytes(bytes), noteOff(noteOff) {}
    Clock::time_point at;
    int destination = 0;
    std::array<unsigned char, 3> bytes{};
    bool noteOff = false;   ///< the end of a note: kept, and sent at once, by allNotesOff
    unsigned char length = 3;   ///< bytes of it to send (2 for a program change)
    std::vector<unsigned char> longer;   ///< a message of any other length (SysEx), sent instead
    std::function<void()> call;           ///< run instead of a message (callAt)
};

/// Each device slot's name, and whether its output is enabled: set by refreshDevices on the
/// control thread, read by the choosers on the same thread.
std::array<std::string, MidiHub::maxDevices> deviceLabels;
std::array<bool, MidiHub::maxDevices> deviceOut{};
std::array<std::string, MidiHub::maxDevices> devicePorts;   ///< each slot's port name
std::array<std::string, 4> extLabels;   ///< the EXT A-D ports an old setup chose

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
    std::array<Port, allDestinations> ports;
    /// @brief Guards `ports`: the worker opens and writes to them outside @c lock, so a
    ///        port being found again (a USB device coming back) never holds up the UI thread.
    mutable std::mutex portLock;
    std::array<std::function<void(const unsigned char*, std::size_t)>, allDestinations> internal;

    // the MIDI clock: its own thread, ticks on time whatever the frame rate
    std::array<std::atomic<bool>, allDestinations> clockOn{};
    std::array<std::atomic<bool>, allDestinations> clockAsked{}, clockForced{};   ///< by the CTRLR page, by CONFIG
    std::thread clockThread;
    std::mutex clockLock;
    std::condition_variable clockWake;
    bool clockQuit = false, clockRunning = false, wasPlaying = false;
    double clockBpm = 120.0, anchorTicks = 0.0;
    Clock::time_point anchorTime{};
    long long ticksSent = -1;
    std::atomic<long long> ticks{-1};
    bool startPending = false;              ///< START / CONTINUE to send when the anchor comes
    unsigned char startStatus = 0xFA;
    int songPosition = -1;                  ///< with a CONTINUE: the 16th it continues from (sent first)
    std::atomic<bool> freeRun{true};        ///< the clock while stopped
    Clock::time_point freeNext{};           ///< the next tick while stopped
    std::vector<std::string> clockSkip;     ///< ports clocked elsewhere (under portLock)
    std::array<std::atomic<bool>, allDestinations> joining{};   ///< plugged in mid-song: to be told where it is
    std::array<std::atomic<std::uint64_t>, allDestinations> clockSent{};   ///< ticks handed to an open port
    // clockState's measurement (control thread)
    std::array<std::uint64_t, allDestinations> clockSeen{};
    Clock::time_point clockSeenAt{};
    std::string clockLine;

    explicit Impl(const Prefs& p) : prefs(p) {}
    /// @brief Song Position Pointer (16ths) to every destination taking the clock, now.
    ///        @p only: to that one alone.
    void songPointer(int sixteenths, int only = off);
    bool skipped(int destination);

    /// @brief A one-byte realtime message to every destination taking the clock, now.
    void realtime(unsigned char status, int only = off);
    void clockLoop();
    /// @brief Before tick @p tick goes out, with no lock held: whoever was plugged in mid-song.
    void join(long long tick);

    std::string wanted(int destination) const;
    bool ensure(int destination);   ///< worker thread, lock held
    void run();
};

std::string MidiHub::Impl::wanted(int destination) const
{
    switch (destination) {
    case oddy: return prefs.get(Prefs::odysseyOut);
    case evo: return prefs.get(Prefs::evolverOut);
    default:
        if (isDevice(destination)) {   // a device: while its OUT is enabled in CONFIG
            const int slot = destination - device0;
            return prefs.get(deviceKey(slot, ".out")) == "1" ? prefs.get(deviceKey(slot)) : std::string();
        }
        return destination >= extA && destination <= extD ? prefs.get(prefsKey(destination)) : std::string();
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
    const std::string chosen = wanted(destination);
    // with nothing chosen, the board and the Teensy are found by name; an EXT slot needs a choice
    const char* fallback = destination == oddy ? "odyssey" : destination == evo ? "evolver board" : nullptr;
    if (chosen.empty() && !fallback) {
        port.out.reset();   // each is a client of ALSA's, which has room for 64 programs' in all
        return false;
    }
    try {
        if (!port.out)
            port.out = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "twonk notes");
        const unsigned int count = port.out->getPortCount();
        for (unsigned int i = 0; i < count; ++i) {
            const std::string name = port.out->getPortName(i);
            const bool match = !chosen.empty()          ? samePort(name, chosen)
                               : destination == evo         ? isEvolverBoardPort(name)
                                                            : lower(name).find(fallback) != std::string::npos;
            if (!match || lower(name).find("twonk") != std::string::npos || lower(name).find("groovecan") != std::string::npos)
                continue;
            port.out->openPort(i, "twonk notes");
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
    realtime::promote(realtime::midiPriority, "MIDI out");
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
        const auto sink = internal[static_cast<std::size_t>(message.destination)];
        // out of the queue's lock: whoever adds a note never waits on a port
        guard.unlock();
        if (message.call) {
            message.call();
        } else if (sink) {
            if (!message.longer.empty()) sink(message.longer.data(), message.longer.size());
            else sink(message.bytes.data(), message.length);
        } else {
            std::lock_guard<std::mutex> portGuard(portLock);
            if (ensure(message.destination)) {
                Port& port = ports[static_cast<std::size_t>(message.destination)];
                try {
                    if (!message.longer.empty()) port.out->sendMessage(message.longer.data(), message.longer.size());
                    else port.out->sendMessage(message.bytes.data(), message.length);
                    if (message.longer.empty() && message.bytes[0] == 0xF8)
                        clockSent[static_cast<std::size_t>(message.destination)].fetch_add(1, std::memory_order_relaxed);
                } catch (const RtMidiError&) {
                    port.out->closePort();   // gone (unplugged): looked for again on a later message
                    port.name.clear();
                }
            }
        }
        guard.lock();
    }
}

const char* MidiHub::destinationName(int destination)
{
    static constexpr const char* names[destinationCount] = {"OFF", "ODDY", "EVO", "EXT A", "EXT B", "EXT C", "EXT D", "CHIP"};
    if (isDevice(destination)) return deviceLabels[static_cast<std::size_t>(destination - device0)].c_str();
    if (destination == vacmodOut) return "ALL FX";
    if (isFx(destination)) return fxlines::name(destination - fxOut);
    if (destination == droneOut) return "DRONE";
    if (destination == schaltwerkIn) return "SCHALTWERK";
    if (destination == mc202Out) return "MC-202";
    if (const synths::Id s = synthOf(destination); s.kind >= 0) return synths::name(s.kind, s.index);
    if (destination == slicerOut) return "SLICER";
    if (destination == rackOut) return e99::name;
    return names[std::clamp(destination, 0, destinationCount - 1)];
}

std::string MidiHub::displayName(const std::string& alsa)
{
    std::string s = alsa;
    // ALSA's client:port numbers at the end ("... 20:0")
    const std::size_t sp = s.find_last_of(' ');
    if (sp != std::string::npos) {
        const std::string tail = s.substr(sp + 1);
        const std::size_t colon = tail.find(':');
        const bool numbers = colon != std::string::npos && colon > 0 && colon + 1 < tail.size() &&
                             tail.find_first_not_of("0123456789:") == std::string::npos;
        if (numbers) s.erase(sp);
    }
    // "Client:Port": the port alone where it starts with the client's name, else "Client Port"
    const std::size_t colon = s.find(':');
    if (colon != std::string::npos) {
        const std::string client = s.substr(0, colon), port = s.substr(colon + 1);
        if (port.rfind(client, 0) == 0 || port.empty()) s = port.empty() ? client : port;
        else if (client == port) s = client;
        else s = client + " " + port;
    }
    return s;
}

std::string MidiHub::deviceKey(int slot, const char* field)
{
    return "midi.dev." + std::to_string(slot) + field;
}

std::vector<int> MidiHub::outputChoices(int current)
{
    std::vector<int> out = {off, oddy, evo, chip, droneOut, schaltwerkIn};
    if (synths::now().mc202) out.push_back(mc202Out);
    out.push_back(slicerOut);
    for (int k = 0; k < synths::kinds; ++k)   // the synths there are
        for (int i = 0; i < synths::each; ++i)
            if (synths::here(k, i)) out.push_back(synthOut(k, i));
    if (e99::now().here) out.push_back(rackOut);
    for (int l = 0; l < fxlines::count; ++l)   // the effects there are
        if (fxlines::used(l)) out.push_back(fxOut + l);
    for (int s = 0; s < maxDevices; ++s)
        if (deviceOut[static_cast<std::size_t>(s)]) out.push_back(device0 + s);
    for (int d = extA; d <= extD; ++d)   // an old session's EXT slot, while its port is still set
        if (!extLabels[static_cast<std::size_t>(d - extA)].empty()) out.push_back(d);
    if (current > off && current < allDestinations && std::find(out.begin(), out.end(), current) == out.end()) out.push_back(current);
    return out;
}

int MidiHub::deviceNamed(const std::string& fragment, std::string* port)
{
    if (fragment.empty()) return off;
    const std::string want = lower(fragment);
    for (int s = 0; s < maxDevices; ++s) {
        const std::size_t i = static_cast<std::size_t>(s);
        if (!deviceOut[i]) continue;
        if (lower(devicePorts[i]).find(want) == std::string::npos && lower(deviceLabels[i]).find(want) == std::string::npos) continue;
        if (port) *port = devicePorts[i];
        return device0 + s;
    }
    return off;
}

void MidiHub::refreshDevices()
{
    for (int s = 0; s < maxDevices; ++s) {
        const std::string name = impl->prefs.get(deviceKey(s));
        deviceOut[static_cast<std::size_t>(s)] = !name.empty() && impl->prefs.get(deviceKey(s, ".out")) == "1";
        const std::string custom = impl->prefs.get(deviceKey(s, ".name"));   // the user's own, from CONFIG > MIDI
        std::string label = !custom.empty() ? custom : name.empty() ? "DEV " + std::to_string(s + 1) : displayName(name);
        for (char& c : label) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        deviceLabels[static_cast<std::size_t>(s)] = label;
        devicePorts[static_cast<std::size_t>(s)] = name;
        const bool clock = deviceOut[static_cast<std::size_t>(s)] && impl->prefs.get(deviceKey(s, ".clock")) == "1";
        impl->clockForced[static_cast<std::size_t>(device0 + s)].store(clock, std::memory_order_relaxed);
        const std::size_t d = static_cast<std::size_t>(device0 + s);
        impl->clockOn[d].store(clock || impl->clockAsked[d].load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
    for (int d = extA; d <= extD; ++d) extLabels[static_cast<std::size_t>(d - extA)] = impl->prefs.get(prefsKey(d));
    reconnect();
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

bool MidiHub::Impl::skipped(int destination)
{
    std::lock_guard<std::mutex> guard(portLock);
    const std::string& name = ports[static_cast<std::size_t>(destination)].name;
    if (name.empty()) return false;
    for (const std::string& s : clockSkip)
        if (s == name) return true;
    return false;
}

void MidiHub::Impl::songPointer(int sixteenths, int only)
{
    const int v = std::clamp(sixteenths, 0, 16383);

    std::array<bool, allDestinations> skip{};
    for (int d = off + 1; d < allDestinations; ++d) skip[static_cast<std::size_t>(d)] = skipped(d);
    {
        std::lock_guard<std::mutex> guard(lock);
        for (int d = off + 1; d < allDestinations; ++d) {
            if (!clockOn[static_cast<std::size_t>(d)].load(std::memory_order_relaxed) || skip[static_cast<std::size_t>(d)]) continue;
            if (only != off && d != only) continue;
            Pending p(Clock::now(), d, {0xF2, static_cast<unsigned char>(v & 0x7F), static_cast<unsigned char>((v >> 7) & 0x7F)}, false);
            queue.insert(std::upper_bound(queue.begin(), queue.end(), p, [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
        }
    }
    wake.notify_all();
}

void MidiHub::Impl::join(long long tick)
{
    if (tick % 6 != 0) return;   // a song position counts 16ths
    for (int d = off + 1; d < allDestinations; ++d) {
        if (!joining[static_cast<std::size_t>(d)].exchange(false, std::memory_order_relaxed)) continue;
        songPointer(static_cast<int>(tick / 6), d);
        realtime(0xFB, d);
    }
}

void MidiHub::Impl::realtime(unsigned char status, int only)
{
    // which destinations are skipped, looked at before the queue's lock (never both held)
    std::array<bool, allDestinations> skip{};
    for (int d = off + 1; d < allDestinations; ++d) skip[static_cast<std::size_t>(d)] = skipped(d);
    {
        std::lock_guard<std::mutex> guard(lock);
        for (int d = off + 1; d < allDestinations; ++d) {
            if (!clockOn[static_cast<std::size_t>(d)].load(std::memory_order_relaxed) || skip[static_cast<std::size_t>(d)]) continue;
            if (only != off && d != only) continue;
            Pending p(Clock::now(), d, {status, 0, 0}, false);
            p.length = 1;
            queue.insert(std::upper_bound(queue.begin(), queue.end(), p, [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
        }
    }
    wake.notify_all();
}

void MidiHub::Impl::clockLoop()
{
    realtime::promote(realtime::midiPriority, "MIDI clock");
    std::unique_lock<std::mutex> guard(clockLock);
    while (!clockQuit) {
        if (!clockRunning) {
            // stopped: the clock carries on at the tempo if asked (no START), so the devices
            // following it have the tempo before they start
            if (!freeRun.load(std::memory_order_relaxed)) {
                clockWake.wait(guard);
                continue;
            }
            const auto perTick = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(60.0 / (std::max(20.0, clockBpm) * 24.0)));
            const Clock::time_point now = Clock::now();
            if (freeNext.time_since_epoch().count() == 0 || now - freeNext > perTick * 4) freeNext = now;   // started, or fell far behind
            if (now >= freeNext) {
                freeNext += perTick;
                guard.unlock();
                realtime(0xF8);
                guard.lock();
            }
            clockWake.wait_until(guard, freeNext);
            continue;
        }
        if (startPending) {   // START when tick 0 (or the paused tick) is heard, not before
            if (Clock::now() < anchorTime) {
                clockWake.wait_until(guard, anchorTime);
                continue;
            }
            startPending = false;
            for (auto& j : joining) j.store(false, std::memory_order_relaxed);   // told with everyone else
            const unsigned char status = startStatus;
            const int position = songPosition;
            guard.unlock();
            if (position >= 0) songPointer(position);   // where it continues from, then CONTINUE
            realtime(status);
            guard.lock();
        }
        const double perTick = 60.0 / (std::max(20.0, clockBpm) * 24.0);
        const double due = anchorTicks + std::chrono::duration<double>(Clock::now() - anchorTime).count() / perTick;
        while (static_cast<double>(ticksSent + 1) <= due) {   // every tick come due, the first at once
            ++ticksSent;
            ticks.store(ticksSent, std::memory_order_relaxed);
            const long long tick = ticksSent;
            guard.unlock();
            join(tick);
            realtime(0xF8);
            guard.lock();
        }
        const auto next = anchorTime + std::chrono::duration_cast<Clock::duration>(
                                           std::chrono::duration<double>((static_cast<double>(ticksSent + 1) - anchorTicks) * perTick));
        clockWake.wait_until(guard, next);
    }
}

void MidiHub::setClock(int destination, bool on)
{
    if (destination <= off || destination >= allDestinations) return;
    const std::size_t d = static_cast<std::size_t>(destination);
    impl->clockAsked[d].store(on, std::memory_order_relaxed);   // the CTRLR page's; CONFIG's clock out stays
    impl->clockOn[d].store(on || impl->clockForced[d].load(std::memory_order_relaxed), std::memory_order_relaxed);
}

long long MidiHub::clockTicks() const { return impl->ticks.load(std::memory_order_relaxed); }

void MidiHub::setClockSkip(const std::vector<std::string>& ports)
{
    std::lock_guard<std::mutex> guard(impl->portLock);
    impl->clockSkip = ports;
}

void MidiHub::setClockWhileStopped(bool on)
{
    impl->freeRun.store(on, std::memory_order_relaxed);
    impl->clockWake.notify_all();
}

void MidiHub::follow(bool playing, bool paused, double bpm, double anchorTick, Clock::time_point anchor)
{
    if (!impl->clockThread.joinable()) impl->clockThread = std::thread([this] { impl->clockLoop(); });
    std::unique_lock<std::mutex> guard(impl->clockLock);
    (void)paused;
    if (playing && !impl->wasPlaying) {
        // START from the top; from anywhere else SONG POSITION and CONTINUE - on the next 16th
        // (a song position counts 16ths: the ticks then go on from exactly there), when heard
        const double perTick = 60.0 / (std::max(20.0, bpm) * 24.0);
        double startTick = anchorTick;
        Clock::time_point startAt = anchor;
        if (anchorTick < 0.5) {
            impl->startStatus = 0xFA;
            impl->songPosition = -1;
            startTick = 0.0;
        } else {
            const double next = std::ceil(anchorTick / 6.0 - 1e-9) * 6.0;
            startAt = anchor + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>((next - anchorTick) * perTick));
            startTick = next;
            impl->startStatus = 0xFB;
            impl->songPosition = static_cast<int>(next / 6.0);
        }
        impl->startPending = true;
        impl->anchorTime = startAt;
        impl->anchorTicks = startTick;
        impl->ticksSent = static_cast<long long>(std::llround(startTick)) - 1;
        impl->clockBpm = bpm;
        impl->clockRunning = true;
        impl->clockWake.notify_all();
    } else if (!playing && impl->wasPlaying) {
        impl->clockRunning = false;
        impl->ticks.store(-1, std::memory_order_relaxed);
        impl->freeNext = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(60.0 / (std::max(20.0, bpm) * 24.0)));
        guard.unlock();
        impl->realtime(0xFC);
        guard.lock();
        impl->clockWake.notify_all();
    } else if (!playing && bpm != impl->clockBpm) {   // stopped, a new tempo: the free clock takes it
        impl->clockBpm = bpm;
        impl->clockWake.notify_all();
    } else if (playing && (bpm != impl->clockBpm || anchorTick != impl->anchorTicks ||
                           std::chrono::abs(anchor - impl->anchorTime) > std::chrono::microseconds(200))) {
        // a new tempo, or the line drawn again: the ticks carry on from the new anchor
        impl->anchorTime = anchor;
        impl->anchorTicks = anchorTick;
        impl->clockBpm = bpm;
        impl->clockWake.notify_all();
    }
    impl->wasPlaying = playing;
}

MidiHub::~MidiHub()
{
    {
        std::lock_guard<std::mutex> guard(impl->clockLock);
        impl->clockQuit = true;
    }
    impl->clockWake.notify_all();
    if (impl->clockThread.joinable()) impl->clockThread.join();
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
    if (destination <= off || destination >= allDestinations)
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
    if (destination <= off || destination >= allDestinations)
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
    if (destination <= off || destination >= allDestinations)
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

void MidiHub::program(int destination, int channel, int number)
{
    if (destination <= off || destination >= allDestinations)
        return;
    const unsigned char ch = static_cast<unsigned char>(std::clamp(channel, 1, 16) - 1);
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        Pending p{Clock::now(), destination, {static_cast<unsigned char>(0xC0 | ch), static_cast<unsigned char>(std::clamp(number, 0, 127)), 0}, false};
        p.length = 2;
        impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                            [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
    }
    impl->wake.notify_all();
}

void MidiHub::send(int destination, const std::vector<unsigned char>& bytes)
{
    if (destination <= off || destination >= allDestinations || bytes.empty())
        return;
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        Pending p{Clock::now(), destination, {}, false};
        if (bytes.size() <= 3) {
            std::copy(bytes.begin(), bytes.end(), p.bytes.begin());
            p.length = static_cast<unsigned char>(bytes.size());
        } else {
            p.longer = bytes;
        }
        impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                            [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
    }
    impl->wake.notify_all();
}

void MidiHub::send(int destination, const std::vector<unsigned char>& bytes, double delaySeconds)
{
    if (destination <= off || destination >= allDestinations || bytes.empty())
        return;
    const Clock::time_point at = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(std::max(0.0, delaySeconds)));
    const bool ending = bytes.size() == 3 && ((bytes[0] & 0xF0) == 0x80 || ((bytes[0] & 0xF0) == 0x90 && bytes[2] == 0));
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        Pending p(at, destination, {}, ending);
        if (bytes.size() <= 3) {
            std::copy(bytes.begin(), bytes.end(), p.bytes.begin());
            p.length = static_cast<unsigned char>(bytes.size());
        } else {
            p.longer = bytes;
        }
        impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                            [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
    }
    impl->wake.notify_all();
}

void MidiHub::callAt(double delaySeconds, std::function<void()> call, bool ending)
{
    const Clock::time_point at = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(std::max(0.0, delaySeconds)));
    {
        std::lock_guard<std::mutex> guard(impl->lock);
        Pending p(at, off, {}, ending);
        p.call = std::move(call);
        impl->queue.insert(std::upper_bound(impl->queue.begin(), impl->queue.end(), p,
                                            [](const Pending& a, const Pending& b) { return a.at < b.at; }), p);
    }
    impl->wake.notify_all();
}

void MidiHub::controller(int destination, int channel, int number, int value, double delay)
{
    if (destination <= off || destination >= allDestinations)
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
        // whatever was still to start is dropped; whatever is sounding ends now. The clock's own
        // messages stay: the STOP that goes with this may not have left yet
        impl->queue.erase(std::remove_if(impl->queue.begin(), impl->queue.end(), [](const Pending& p) {
                              const bool system = !p.call && p.longer.empty() && p.bytes[0] >= 0xF2;
                              return !p.noteOff && !system;
                          }),
                          impl->queue.end());
        for (Pending& p : impl->queue)
            p.at = Clock::now();
    }
    impl->wake.notify_all();
}

void MidiHub::reconnect()
{
    std::lock_guard<std::mutex> guard(impl->portLock);
    for (Impl::Port& port : impl->ports) {
        port.out.reset();
        port.name.clear();
        port.nextTry = {};
    }
}

void MidiHub::portGone(const std::string& alsaName)
{
    std::lock_guard<std::mutex> guard(impl->portLock);
    for (Impl::Port& port : impl->ports) {
        if (port.name != alsaName) continue;
        if (port.out && port.out->isPortOpen()) port.out->closePort();
        port.name.clear();
        port.nextTry = {};
    }
}

void MidiHub::portCame(const std::string& alsaName)
{
    {
        std::lock_guard<std::mutex> guard(impl->portLock);
        for (Impl::Port& port : impl->ports) port.nextTry = {};   // looked for at once, not in two seconds
    }
    for (int d = off + 1; d < allDestinations; ++d) {
        const std::string name = impl->wanted(d);
        const std::size_t i = static_cast<std::size_t>(d);
        if (!name.empty() && samePort(name, alsaName) && impl->clockOn[i].load(std::memory_order_relaxed))
            impl->joining[i].store(true, std::memory_order_relaxed);
    }
}

std::string MidiHub::clockState()
{
    const Clock::time_point now = Clock::now();
    const double span = std::chrono::duration<double>(now - impl->clockSeenAt).count();
    if (span < 1.0 && !impl->clockLine.empty()) return impl->clockLine;
    impl->clockSeenAt = now;
    std::string to, missing;
    double fastest = 0.0;
    const auto add = [](std::string& list, const char* name) { list += (list.empty() ? "" : ", ") + std::string(name); };
    for (int d = off + 1; d < allDestinations; ++d) {
        const std::size_t i = static_cast<std::size_t>(d);
        const std::uint64_t sent = impl->clockSent[i].load(std::memory_order_relaxed);
        const std::uint64_t since = sent - impl->clockSeen[i];
        impl->clockSeen[i] = sent;
        if (!impl->clockOn[i].load(std::memory_order_relaxed) || impl->wanted(d).empty()) continue;
        if (portOf(d).empty()) add(missing, destinationName(d));
        else if (since > 0) {
            add(to, destinationName(d));
            if (span < 3.0) fastest = std::max(fastest, static_cast<double>(since) / span);
        }
    }
    char tempo[32] = "";
    if (fastest > 0.0) std::snprintf(tempo, sizeof tempo, "%.0f BPM ", fastest * 60.0 / 24.0);
    impl->clockLine = to.empty() ? (missing.empty() ? "no device gets it (OUT ENABLED and CLOCK OUT, both on)" : "nothing sent") : tempo + ("to " + to);
    if (!missing.empty()) impl->clockLine += "   NOT CONNECTED: " + missing;
    return impl->clockLine;
}

void MidiHub::setInternal(int destination, std::function<void(const unsigned char*, std::size_t)> sink)
{
    if (destination <= off || destination >= allDestinations) return;
    std::lock_guard<std::mutex> guard(impl->lock);
    impl->internal[static_cast<std::size_t>(destination)] = std::move(sink);
}

std::string MidiHub::portOf(int destination) const
{
    if (destination <= off || destination >= allDestinations)
        return {};
    std::lock_guard<std::mutex> guard(impl->portLock);
    return impl->ports[static_cast<std::size_t>(destination)].name;
}
