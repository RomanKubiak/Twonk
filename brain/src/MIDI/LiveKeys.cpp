#include "LiveKeys.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

/// @file LiveKeys.cpp
/// @brief The notes held, the bend and the wheel, as atomics.

namespace live {
namespace {

std::array<std::atomic<std::uint32_t>, 4> notes{};   // a bit a note
std::atomic<int> bend14{8192};
std::atomic<int> mod7{0};
std::atomic<unsigned> bendCount{0}, modCount{0};
View::LiveTarget shown;   // UI thread only

bool same(const View::LiveTarget& a, const View::LiveTarget& b)
{
    if (a.kind != b.kind) return false;
    switch (a.kind) {
    case View::LiveTarget::instrument: return a.target == b.target;
    case View::LiveTarget::device: return a.destination == b.destination && a.channel == b.channel;
    case View::LiveTarget::drums: return true;
    default: return false;
    }
}

}  // namespace

bool playing(const View::LiveTarget& target)
{
    return target.kind != View::LiveTarget::none && same(target, shown);
}

bool held(int note)
{
    if (note < 0 || note > 127) return false;
    return (notes[static_cast<std::size_t>(note >> 5)].load(std::memory_order_relaxed) >> (note & 31)) & 1u;
}

std::bitset<128> heldNotes()
{
    std::bitset<128> out;
    for (int w = 0; w < 4; ++w) {
        const std::uint32_t bits = notes[static_cast<std::size_t>(w)].load(std::memory_order_relaxed);
        for (int b = 0; b < 32; ++b)
            if ((bits >> b) & 1u) out.set(static_cast<std::size_t>(w * 32 + b));
    }
    return out;
}

float bend()
{
    return static_cast<float>(bend14.load(std::memory_order_relaxed) - 8192) / 8192.0f;
}

float mod()
{
    return static_cast<float>(mod7.load(std::memory_order_relaxed)) / 127.0f;
}

bool follow(Follow& f, const View::LiveTarget& target, float* pitch, float* modValue)
{
    const unsigned b = bendCount.load(std::memory_order_relaxed), m = modCount.load(std::memory_order_relaxed);
    if (!playing(target)) {   // what came for another instrument isn't this one's to show
        f.bendSeen = b;
        f.modSeen = m;
        return false;
    }
    if (b != f.bendSeen) {
        f.bendSeen = b;
        const int v = bend14.load(std::memory_order_relaxed);
        if (pitch) *pitch = v == 8192 ? 0.5f : static_cast<float>(v) / 16383.0f;   // the middle exactly: no spring back
    }
    if (m != f.modSeen) {
        f.modSeen = m;
        if (modValue) *modValue = mod();
    }
    return std::fabs(bend()) > 0.002f;
}

void setShown(const View::LiveTarget& target)
{
    if (same(target, shown)) return;
    shown = target;
    allOff();
}

void noteOn(int note)
{
    if (note < 0 || note > 127) return;
    notes[static_cast<std::size_t>(note >> 5)].fetch_or(1u << (note & 31), std::memory_order_relaxed);
}

void noteOff(int note)
{
    if (note < 0 || note > 127) return;
    notes[static_cast<std::size_t>(note >> 5)].fetch_and(~(1u << (note & 31)), std::memory_order_relaxed);
}

void allOff()
{
    for (auto& w : notes) w.store(0, std::memory_order_relaxed);
}

void setBend(int value14)
{
    bend14.store(value14 < 0 ? 0 : value14 > 16383 ? 16383 : value14, std::memory_order_relaxed);
    bendCount.fetch_add(1, std::memory_order_relaxed);
}

void setMod(int value7)
{
    mod7.store(value7 < 0 ? 0 : value7 > 127 ? 127 : value7, std::memory_order_relaxed);
    modCount.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace live
