#pragma once

#include "cell/Abi.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

/// @file cell/Lock.hpp
/// @brief A parameter lock, from the core to a cell: a value that holds from one sample on for a number
///        of them, over the value as set, which is back by itself afterwards.
///
/// It goes over the MIDI ring, so that it keeps its place among the notes: three events whose status bytes
/// are none of MIDI's (below 0x80), the value and the length in the later two's frame fields. The runtime
/// (src/CELLS/runtime/Cell.cpp) takes them out before the cell sees its messages, and cuts the block where a
/// value changes: every cell that takes notes can be locked, and none has to know.

namespace cell {

/// @brief One lock: which parameter, its value, from when and for how long.
struct Lock {
    std::uint32_t frame = 0;    ///< In its block.
    std::uint32_t index = 0;    ///< The cell's parameter.
    float value = 0.0f;   ///< In the parameter's own units (an option's: its index).
    std::uint32_t frames = 0;   ///< How long it holds.
};

constexpr int lockEvents = 3;   ///< MIDI ring events one lock takes.
constexpr std::uint8_t lockMark = 0x10;   ///< The first one's status; the next two follow it.

/// @brief Writes @p k as the events to push into the ring, in this order.
inline void encodeLock(const Lock& k, MidiEvent (&out)[lockEvents])
{
    for (int i = 0; i < lockEvents; ++i) {
        out[i] = MidiEvent{};
        out[i].bytes[0] = static_cast<std::uint8_t>(lockMark + i);
    }
    out[0].frame = k.frame;
    out[0].bytes[1] = static_cast<std::uint8_t>(k.index & 0xFFu);
    out[0].bytes[2] = static_cast<std::uint8_t>(k.index >> 8);
    std::memcpy(&out[1].frame, &k.value, sizeof k.value);
    out[2].frame = k.frames;
}

/// @brief The cell's side, for the runtime: the locks of a block as they come, and those that hold.
class Locks {
public:
    /// @brief Takes @p e if it is part of a lock. False: a message of the cell's.
    bool take(const MidiEvent& e)
    {
        if (e.bytes[0] < lockMark || e.bytes[0] >= lockMark + lockEvents) return false;
        const int part = e.bytes[0] - lockMark;
        if (part == 0) {
            coming = Lock{};
            coming.frame = e.frame;
            coming.index = static_cast<std::uint32_t>(e.bytes[1] | (e.bytes[2] << 8));
            next = 1;
        } else if (part == next) {
            if (part == 1) {
                std::memcpy(&coming.value, &e.frame, sizeof coming.value);
                next = 2;
            } else {
                coming.frames = e.frame;
                next = 0;
                if (coming.frames > 0 && newCount < fresh.size()) {   // by frame, those of one frame as they came
                    std::size_t i = newCount++;
                    for (; i > 0 && fresh[i - 1].frame > coming.frame; --i) fresh[i] = fresh[i - 1];
                    fresh[i] = coming;
                }
            }
        } else {
            next = 0;   // one was lost to a full ring: the whole is
        }
        return true;
    }
    /// @brief Whether this block has any to do with it.
    bool any() const { return newCount > 0 || heldCount > 0; }
    /// @brief Goes to @p at in the block: those that are over let go, those that begin held.
    void moveTo(std::uint32_t at)
    {
        const std::uint32_t passed = at - here;
        here = at;
        std::size_t kept = 0;
        for (std::size_t i = 0; i < heldCount; ++i)
            if (held[i].frames > passed) {
                held[kept] = held[i];
                held[kept++].frames -= passed;
            }
        heldCount = kept;
        for (; taken < newCount && fresh[taken].frame <= at; ++taken) {
            if (heldCount == held.size()) {   // the oldest makes room
                std::copy(held.begin() + 1, held.end(), held.begin());
                --heldCount;
            }
            held[heldCount++] = fresh[taken];
        }
    }
    /// @brief The next frame up to @p end where a value changes.
    std::uint32_t nextChange(std::uint32_t end) const
    {
        for (std::size_t i = 0; i < heldCount; ++i) end = std::min(end, here + held[i].frames);
        if (taken < newCount) end = std::min(end, fresh[taken].frame);
        return end;
    }
    /// @brief The held ones over @p values, the newest last.
    void over(float* values, const Descriptor& d) const
    {
        for (std::size_t i = 0; i < heldCount; ++i)
            if (held[i].index < d.paramCount) {
                const ParamInfo& p = d.params[held[i].index];
                values[held[i].index] = std::clamp(held[i].value, p.min, p.max);
            }
    }
    /// @brief The block is over, @p frames long.
    void endBlock(std::uint32_t frames)
    {
        moveTo(frames);
        here = 0;
        newCount = taken = 0;
    }
    /// @brief Forgets every lock, those that hold and those to come.
    void clear() { heldCount = newCount = taken = 0, here = 0, next = 0; }

private:
    std::array<Lock, 128> held{};    ///< Their @c frames: what is left.
    std::array<Lock, 96> fresh{};
    std::size_t heldCount = 0, newCount = 0, taken = 0;
    std::uint32_t here = 0;
    Lock coming;
    int next = 0;
};

}  // namespace cell
