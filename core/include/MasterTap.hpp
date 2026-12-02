#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

/// @file MasterTap.hpp
/// @brief The stereo master as the engine made it, block by block, for a reader on another
///        thread (the loop recorder, the streamer): a lock-free ring of samples and a queue of
///        the blocks' headers (where each starts in the engine's frames). The audio thread never
///        waits: a block that does not fit is dropped and counted.
class MasterTap {
public:
    struct Block {
        std::int64_t frame = 0;     ///< the engine frame of its first sample
        std::uint32_t frames = 0;   ///< how many (stereo frames)
        std::uint32_t rate = 48000;
    };

    explicit MasterTap(std::size_t capacityFrames = std::size_t(1) << 19) : ring(capacityFrames * 2), capacity(capacityFrames) {}

    // --- audio thread -------------------------------------------------------------------------
    void push(const float* interleaved, std::uint32_t frames, std::int64_t frame, std::uint32_t rate)
    {
        const std::uint64_t w = writeAt.load(std::memory_order_relaxed);
        const std::uint64_t h = headTail.load(std::memory_order_relaxed);
        if (w - readAt.load(std::memory_order_acquire) + frames > capacity ||
            h - headHead.load(std::memory_order_acquire) >= headers.size()) {
            dropped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        for (std::uint32_t i = 0; i < frames; ++i) {
            const std::size_t at = static_cast<std::size_t>((w + i) % capacity) * 2;
            ring[at] = interleaved[2 * i];
            ring[at + 1] = interleaved[2 * i + 1];
        }
        writeAt.store(w + frames, std::memory_order_release);
        headers[h % headers.size()] = {frame, frames, rate};
        headTail.store(h + 1, std::memory_order_release);
    }

    // --- the reader ---------------------------------------------------------------------------
    /// @brief The next block, its samples into @p out (interleaved). @return false: none waiting.
    bool pop(Block& b, std::vector<float>& out)
    {
        const std::uint64_t h = headHead.load(std::memory_order_relaxed);
        if (h == headTail.load(std::memory_order_acquire)) return false;
        b = headers[h % headers.size()];
        const std::uint64_t r = readAt.load(std::memory_order_relaxed);
        out.resize(static_cast<std::size_t>(b.frames) * 2);
        for (std::uint32_t i = 0; i < b.frames; ++i) {
            const std::size_t at = static_cast<std::size_t>((r + i) % capacity) * 2;
            out[2 * i] = ring[at];
            out[2 * i + 1] = ring[at + 1];
        }
        readAt.store(r + b.frames, std::memory_order_release);
        headHead.store(h + 1, std::memory_order_release);
        return true;
    }
    /// @brief Forget what waits (a reader starting over).
    void clear()
    {
        Block b;
        std::vector<float> scratch;
        while (pop(b, scratch)) {}
    }
    std::uint32_t droppedBlocks() const { return dropped.load(std::memory_order_relaxed); }

private:
    std::vector<float> ring;
    std::size_t capacity;
    std::array<Block, 4096> headers{};
    std::atomic<std::uint64_t> writeAt{0}, readAt{0}, headTail{0}, headHead{0};
    std::atomic<std::uint32_t> dropped{0};
};
