#include "SynthCell.hpp"

#include "CORE/Realtime.hpp"

#include <algorithm>
#include <cstdio>
#include <thread>

/// @file SynthCell.cpp
/// @brief The instrument cells, from the core: see SynthCell.hpp.

InstrumentCell::InstrumentCell(std::string program, std::string slot, int controls, std::size_t extra)
    : name(std::move(program)), label(std::move(slot)), controlCount(controls), extraBytes(extra)
{
    clearStates();
}

InstrumentCell::~InstrumentCell() { live.store(nullptr, std::memory_order_release); }

void InstrumentCell::clearStates()
{
    for (int s = 0; s < cell::stLength1; ++s)
        if (s != cell::stMemoryVersion) states[static_cast<std::size_t>(s)].store(0.0f, std::memory_order_relaxed);
    for (int s : {cell::stNote, cell::stStep, cell::stSeqStep}) states[static_cast<std::size_t>(s)].store(-1.0f, std::memory_order_relaxed);
}

void InstrumentCell::setPipelined(bool on)
{
    pipelined = on;
    if (host) host->setSynchronous(!on);
}

void InstrumentCell::poll(unsigned int rate)
{
    const auto now = std::chrono::steady_clock::now();
    const bool on = control(cell::ctlOn) >= 0.5f;
    if (on || sounding.load(std::memory_order_relaxed)) lastNeeded = now;

    if (on && !host && !refused) {
        host = std::make_unique<CellHost>(name, CellHost::defaultPath(name), realtime::cellPriority, extraBytes);
        host->setSynchronous(!pipelined);
    }
    if (host && rate > 0) host->setSampleRate(rate);
    if (host && !live.load(std::memory_order_relaxed) && host->live()) {
        const auto room = std::make_unique<cell::Descriptor>();   // large for a thread's stack
        cell::Descriptor& d = *room;
        if (host->descriptor(d) && static_cast<int>(d.controls) == controlCount) {
            live.store(host.get(), std::memory_order_release);
        } else {
            std::fprintf(stderr, "cells: %s has %u controls, the core knows %d: rebuild both\n", name.c_str(), d.controls, controlCount);
            refused = true;
        }
    }
    if (host && !stopping && (refused || (!on && now - lastNeeded > idleStop))) {
        live.store(nullptr, std::memory_order_release);
        stopping = std::move(host);
        stoppedAt = now;
        clearStates();
    }
    // destroyed once no block can be in it, on a thread of its own (a host waits for its cell to leave)
    if (stopping && now - stoppedAt > stopGrace)
        std::thread([h = std::move(stopping)]() mutable { h.reset(); }).detach();
}

void InstrumentCell::send(int status, int d1, int d2)
{
    std::lock_guard<std::mutex> guard(writers);
    const unsigned t = noteTail.load(std::memory_order_relaxed);
    if (t - noteHead.load(std::memory_order_acquire) >= notes.size()) return;   // full: dropped
    cell::MidiEvent& e = notes[t % notes.size()];
    e = cell::MidiEvent{};
    e.bytes[0] = static_cast<std::uint8_t>(status);
    e.bytes[1] = static_cast<std::uint8_t>(std::clamp(d1, 0, 127));
    e.bytes[2] = static_cast<std::uint8_t>(std::clamp(d2, 0, 127));
    noteTail.store(t + 1, std::memory_order_release);
}

void InstrumentCell::begin(unsigned int frames, const cell::Transport& now)
{
    blockHost = nullptr;
    CellHost* h = live.load(std::memory_order_acquire);
    const bool on = control(cell::ctlOn) >= 0.5f;
    if (on) sounding.store(true, std::memory_order_relaxed);
    const bool up = h && h->live();
    const unsigned tail = noteTail.load(std::memory_order_acquire);
    unsigned head = noteHead.load(std::memory_order_relaxed);
    const std::size_t holds = std::exchange(heldCount, 0);
    if (!up || !sounding.load(std::memory_order_relaxed)) {   // nobody to play them: the notes are gone
        noteHead.store(tail, std::memory_order_release);
        timedCount = 0;
        if (!on) sounding.store(false, std::memory_order_relaxed);
        return;
    }
    for (; head != tail; ++head) h->sendMidi(0, notes[head % notes.size()]);
    noteHead.store(head, std::memory_order_release);
    for (std::size_t i = 0; i < timedCount; ++i) h->sendMidi(0, timed[i]);
    timedCount = 0;

    cell::Panel& panel = h->shared()->panel;
    // the count of memory sets first, and released last: a cell that sees it sees the memory
    const float sets = values[cell::ctlMemorySets].load(std::memory_order_acquire);
    for (int c = 0; c < cell::ctlCount; ++c)
        if (c != cell::ctlMemorySets && (c < controlCount || c >= cell::ctlOn))
            panel.control[c].store(control(c), std::memory_order_relaxed);
    for (std::size_t i = 0; i < holds; ++i) panel.control[held[i].first].store(held[i].second, std::memory_order_relaxed);
    panel.control[cell::ctlMemorySets].store(sets, std::memory_order_release);

    cell::Transport t = now;
    if (!h->isSynchronous()) {   // heard a block later
        t.beat += t.beatsPerFrame * frames;
        t.frame += frames;
    }
    if (h->beginBlock(0, frames, t)) blockHost = h;
}

bool InstrumentCell::end(float* left, float* right, unsigned int frames, std::int64_t deadlineNs)
{
    CellHost* h = blockHost;
    blockHost = nullptr;
    if (!h) return false;
    if (!h->endBlock(0, left, right, frames, deadlineNs)) {   // late: this block is silent
        std::fill_n(left, frames, 0.0f);
        std::fill_n(right, frames, 0.0f);
        return true;
    }
    const cell::Panel& panel = h->shared()->panel;
    const auto get = [&panel](int s) { return panel.state[s].load(std::memory_order_relaxed); };
    for (int s = 0; s < cell::stCount; ++s) states[static_cast<std::size_t>(s)].store(get(s), std::memory_order_relaxed);
    // a note recorded: into the controls as well, so that the cell, started again, has it
    const float version = get(cell::stMemoryVersion);
    const unsigned int generation = h->generation();
    if (h == memoryHost && generation == memoryGeneration && version != memoryVersion) {
        for (int k = 0; k < cell::stCount - cell::stLength1; ++k)
            values[static_cast<std::size_t>(cell::ctlLength1 + k)].store(get(cell::stLength1 + k), std::memory_order_relaxed);
        recorded.store(recorded.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    }
    memoryHost = h;
    memoryGeneration = generation;
    memoryVersion = version;
    const bool heard = get(cell::stSounding) >= 0.5f;
    if (!heard && control(cell::ctlOn) < 0.5f) sounding.store(false, std::memory_order_relaxed);
    return heard;
}

ProOneCell::ProOneCell(std::string slot) : SynthCell("proone", std::move(slot))
{
    const auto factory = std::make_unique<ProOne>();   // the memory as the synth leaves the factory
    std::array<int, ProOne::memorySize> notes{};
    int l1 = 0, l2 = 0;
    factory->memory(notes, l1, l2);
    setMemory(notes, l1, l2);
}

void ProOneCell::memory(std::array<int, ProOne::memorySize>& notes, int& seq1, int& seq2) const
{
    for (int k = 0; k < ProOne::memorySize; ++k) notes[static_cast<std::size_t>(k)] = static_cast<int>(control(cell::ctlMemory + k));
    seq1 = static_cast<int>(control(cell::ctlLength1));
    seq2 = static_cast<int>(control(cell::ctlLength2));
}

void ProOneCell::setMemory(const std::array<int, ProOne::memorySize>& notes, int seq1, int seq2)
{
    seq1 = std::clamp(seq1, 0, ProOne::memorySize);
    seq2 = std::clamp(seq2, 0, ProOne::memorySize - seq1);
    for (int k = 0; k < ProOne::memorySize; ++k)
        control(cell::ctlMemory + k, static_cast<float>(std::clamp(notes[static_cast<std::size_t>(k)], ProOne::rest, 127)));
    control(cell::ctlLength1, static_cast<float>(seq1));
    control(cell::ctlLength2, static_cast<float>(seq2));
    values[cell::ctlMemorySets].store(control(cell::ctlMemorySets) + 1.0f, std::memory_order_release);
}
