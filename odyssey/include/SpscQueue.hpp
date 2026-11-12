/// @file
/// @brief Lock-free single-producer/single-consumer ring buffer.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace odyssey {

/// @brief Wait-free ring buffer for one producer and one consumer.
///
/// Used to carry control events from core 0 (USB) to the audio IRQ on core 1.
/// Neither side blocks, allocates or takes a lock, so @ref pop is safe from the
/// IRQ. The release/acquire pair on the cursors is what makes the slot contents
/// visible across the cores; on this target that is a data memory barrier.
///
/// @tparam T trivially copyable element type.
/// @tparam Capacity slot count, a power of two. One slot is always left empty
///         to tell full from empty, so the usable capacity is @c Capacity-1.
template <typename T, std::size_t Capacity>
class SpscQueue {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

public:
    /// @brief Push one element. Producer side only.
    /// @param value element to copy in.
    /// @return true if stored, false if the queue was full.
    bool push(const T& value) {
        const std::size_t head = writeIndex.load(std::memory_order_relaxed);
        const std::size_t next = (head + 1) & mask;
        if (next == readIndex.load(std::memory_order_acquire)) return false;
        slots[head] = value;
        writeIndex.store(next, std::memory_order_release);
        return true;
    }

    /// @brief Pop one element. Consumer side only.
    /// @param[out] value receives the element when one is available.
    /// @return true if an element was returned, false if the queue was empty.
    bool pop(T& value) {
        const std::size_t tail = readIndex.load(std::memory_order_relaxed);
        if (tail == writeIndex.load(std::memory_order_acquire)) return false;
        value = slots[tail];
        readIndex.store((tail + 1) & mask, std::memory_order_release);
        return true;
    }

private:
    static constexpr std::size_t mask = Capacity - 1;
    std::array<T, Capacity> slots{};
    std::atomic<std::size_t> writeIndex{0};     ///< producer cursor
    std::atomic<std::size_t> readIndex{0};      ///< consumer cursor
};

}  // namespace odyssey
