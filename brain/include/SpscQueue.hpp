#pragma once

#include <array>
#include <atomic>
#include <cstddef>

/// @file SpscQueue.hpp
/// @brief Lock-free single-producer/single-consumer ring buffer.

/// @brief Wait-free ring buffer for one producer thread and one consumer thread.
///
/// The UI/sequencer thread pushes note and parameter events; the audio callback pops them. Neither
/// side blocks or allocates, so it is safe to pop from the realtime audio thread. It is not yet
/// used - it is here for the events that will cross into the audio callback once the voices land.
///
/// @tparam T        Trivially copyable element type.
/// @tparam Capacity Number of slots, which must be a power of two. One slot is always left empty to
///                  tell "full" from "empty", so the usable capacity is @c Capacity-1.
template <typename T, std::size_t Capacity>
class SpscQueue {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

public:
    /// @brief Push one element (producer side only).
    /// @param value Element to copy in.
    /// @return @c true if stored; @c false if the queue was full.
    bool push(const T& value)
    {
        const std::size_t head = writeIndex.load(std::memory_order_relaxed);
        const std::size_t next = (head + 1) & mask;
        if (next == readIndex.load(std::memory_order_acquire))
            return false;
        slots[head] = value;
        writeIndex.store(next, std::memory_order_release);
        return true;
    }

    /// @brief Pop one element (consumer side only).
    /// @param[out] value Receives the element when one is available.
    /// @return @c true if an element was returned; @c false if the queue was empty.
    bool pop(T& value)
    {
        const std::size_t tail = readIndex.load(std::memory_order_relaxed);
        if (tail == writeIndex.load(std::memory_order_acquire))
            return false;
        value = slots[tail];
        readIndex.store((tail + 1) & mask, std::memory_order_release);
        return true;
    }

private:
    static constexpr std::size_t mask = Capacity - 1;  ///< Wrap mask (Capacity is a power of two).
    std::array<T, Capacity> slots{};                   ///< Backing storage.
    std::atomic<std::size_t> writeIndex{0};            ///< Producer cursor.
    std::atomic<std::size_t> readIndex{0};             ///< Consumer cursor.
};
