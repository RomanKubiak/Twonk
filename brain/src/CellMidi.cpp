#include "CellMidi.hpp"

#include "RtMidi.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

/// @file CellMidi.cpp
/// @brief The cells' MIDI devices; see CellMidi.hpp.

namespace {

bool own(const std::string& name) { return name.rfind("twonk", 0) == 0 || name.rfind("groovecan", 0) == 0 || name.find("Midi Through") != std::string::npos; }

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// @brief The first of @p names holding @p want (any case), or -1.
int findPort(const std::vector<std::string>& names, const std::string& want)
{
    if (want.empty()) return -1;
    const std::string w = lower(want);
    for (std::size_t i = 0; i < names.size(); ++i)
        if (lower(names[i]).find(w) != std::string::npos) return static_cast<int>(i);
    return -1;
}

void inputArrived(double, std::vector<unsigned char>* message, void* ring)
{
    if (message && !message->empty())
        static_cast<cell::ByteRing*>(ring)->write(message->data(), static_cast<std::uint32_t>(message->size()));
}

}  // namespace

struct CellMidi::Port {
    std::uint32_t seen = 0;            ///< the wantSeq acted on
    std::unique_ptr<RtMidiIn> in;
    std::unique_ptr<RtMidiOut> out;
    Splitter split;
};

struct CellMidi::Cell {
    cell::Shared* shm = nullptr;
    std::uint32_t rawIn = 0, rawOut = 0;
    bool listed = false;               ///< it has the current device list
    Port in[cell::maxRawMidi], out[cell::maxRawMidi];
};

CellMidi::CellMidi() : pumpThread([this] { pump(); }) {}

CellMidi::~CellMidi()
{
    quit.store(true);
    pumpThread.join();
}

void CellMidi::refreshDevices()
{
    std::vector<std::string> ins, outs;
    try {
        RtMidiIn probeIn(RtMidi::LINUX_ALSA, "twonk cells");
        for (unsigned i = 0; i < probeIn.getPortCount(); ++i)
            if (!own(probeIn.getPortName(i))) ins.push_back(probeIn.getPortName(i));
        RtMidiOut probeOut(RtMidi::LINUX_ALSA, "twonk cells");
        for (unsigned i = 0; i < probeOut.getPortCount(); ++i)
            if (!own(probeOut.getPortName(i))) outs.push_back(probeOut.getPortName(i));
    } catch (const RtMidiError& e) {
        std::fprintf(stderr, "cells: MIDI devices: %s\n", e.getMessage().c_str());
    }
    if (ins != inputs || outs != outputs) {
        inputs = std::move(ins);
        outputs = std::move(outs);
        for (auto& [host, c] : cells) c->listed = false;
    }
}

void CellMidi::serve(CellHost& host, const cell::Descriptor& d)
{
    cell::Shared* shm = host.shared();
    if (!shm) return;
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> g(lock);
    if (now - listedAt > std::chrono::seconds(2)) {
        listedAt = now;
        refreshDevices();
    }
    std::unique_ptr<Cell>& slot = cells[&host];
    if (!slot) slot = std::make_unique<Cell>();
    Cell& c = *slot;
    c.shm = shm;
    c.rawIn = std::min<std::uint32_t>(d.rawMidiIn, cell::maxRawMidi);
    c.rawOut = std::min<std::uint32_t>(d.rawMidiOut, cell::maxRawMidi);

    if (d.wantsDevices && !c.listed) {   // the list, under its sequence count
        cell::DeviceList& l = shm->devices;
        const std::uint32_t s = l.seq.load(std::memory_order_relaxed);
        l.seq.store(s + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        l.inCount = static_cast<std::uint32_t>(std::min<std::size_t>(inputs.size(), cell::maxDevices));
        l.outCount = static_cast<std::uint32_t>(std::min<std::size_t>(outputs.size(), cell::maxDevices));
        for (std::uint32_t i = 0; i < l.inCount; ++i) std::snprintf(l.in[i], cell::deviceNameSize, "%s", inputs[i].c_str());
        for (std::uint32_t i = 0; i < l.outCount; ++i) std::snprintf(l.out[i], cell::deviceNameSize, "%s", outputs[i].c_str());
        l.seq.store(s + 2, std::memory_order_release);
        c.listed = true;
    }

    // a port whose wish moved: closed, then the device it names opened
    const auto act = [&](cell::RawPort& rp, Port& p, bool input) {
        const std::uint32_t want = rp.wantSeq.load(std::memory_order_acquire);
        if (want == p.seen) return;
        p.seen = want;
        p.in.reset();
        p.out.reset();
        p.split = Splitter{};
        rp.open.store(0, std::memory_order_release);
        rp.device[0] = 0;
        char name[cell::deviceNameSize];
        std::memcpy(name, rp.want, sizeof name);
        name[sizeof name - 1] = 0;
        const int index = findPort(input ? inputs : outputs, name);
        if (index >= 0) {
            try {
                if (input) {
                    p.in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk cell");
                    p.in->ignoreTypes(false, false, false);   // sysex, timing and sensing too: it is raw
                    p.in->setCallback(&inputArrived, &rp.ring);
                    p.in->openPort(static_cast<unsigned>(index), "cell in");
                } else {
                    p.out = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "twonk cell");
                    p.out->openPort(static_cast<unsigned>(index), "cell out");
                }
                std::snprintf(rp.device, sizeof rp.device, "%s", (input ? inputs : outputs)[static_cast<std::size_t>(index)].c_str());
                rp.open.store(1, std::memory_order_release);
            } catch (const RtMidiError& e) {
                p.in.reset();
                p.out.reset();
                std::fprintf(stderr, "cells: %s: %s\n", name, e.getMessage().c_str());
            }
        }
        rp.openSeq.store(want, std::memory_order_release);
    };
    for (std::uint32_t i = 0; i < c.rawIn; ++i) act(shm->rawIn[i], c.in[i], true);
    for (std::uint32_t i = 0; i < c.rawOut; ++i) act(shm->rawOut[i], c.out[i], false);
}

void CellMidi::forget(CellHost& host)
{
    std::lock_guard<std::mutex> g(lock);
    cells.erase(&host);   // closes its devices
}

void CellMidi::pump()
{
    std::uint8_t bytes[512];
    while (!quit.load(std::memory_order_relaxed)) {
        {
            std::lock_guard<std::mutex> g(lock);
            for (auto& [host, c] : cells) {
                for (std::uint32_t i = 0; i < c->rawOut; ++i) {
                    Port& p = c->out[i];
                    if (!p.out) continue;
                    std::uint32_t n;
                    while ((n = c->shm->rawOut[i].ring.read(bytes, sizeof bytes)) > 0)
                        for (std::uint32_t k = 0; k < n; ++k)
                            p.split.feed(bytes[k], [&](const unsigned char* m, std::size_t len) {
                                try {
                                    p.out->sendMessage(m, len);
                                } catch (const RtMidiError&) {
                                }
                            });
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
