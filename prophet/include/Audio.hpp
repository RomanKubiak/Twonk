/// @file
/// @brief I2S output to the PCM5102: odyssey's PIO program and two chained DMA channels, fed
/// from a ring of blocks that the main loop renders into.
///
/// Upstream runs the engine, MIDI and the panel one after another on one core and never
/// concurrently; this keeps that. The DMA interrupt only hands the next rendered block to the
/// channel that just finished (or a silent one, counted as an underrun); rendering happens in
/// @ref fill, from the main loop, so MIDI and the engine never meet across cores or interrupts.
#pragma once

#include <cstdint>

#include "Config.hpp"

namespace prophet {

class Audio {
public:
    /// Renders @p frames stereo frames, interleaved L R, into @p out (-1..+1).
    using RenderFn = void (*)(float* out, int frames);

    void init(RenderFn render);

    /// @brief Render into every free block of the ring. Call often from the main loop.
    /// @return true if anything was rendered.
    bool fill();

    /// @brief Hold the output at silence while interrupts are off (a flash write): the DMA
    /// reads one zero word over and over, so the DAC keeps its clocks and hears nothing.
    void quiet();
    /// @brief Back to the ring after @ref quiet.
    void resume();

    std::uint32_t underruns() const { return underrunCount; }
    std::uint32_t blocks() const { return blockCount; }
    /// Render time against the time a block lasts, in percent: last block and peak.
    float load() const { return loadNow; }
    float peakLoad() const { return loadPeak; }
    void resetPeak() { loadPeak = 0.f; }

private:
    static void irqTrampoline();
    void irq();
    void startRing();
    void assign(int channel);       ///< give @p channel the next ready block (or silence)

    RenderFn render = nullptr;
    std::uint32_t ring[audioRing][audioBlock * 2]{};
    std::uint32_t silence[audioBlock * 2]{};
    std::uint32_t zero = 0;
    int dmaCh[2]{};
    int playing[2]{-1, -1};         ///< ring block each channel holds, -1 = silence
    unsigned sm = 0;
    // ring bookkeeping: head = next block to render, tail = next ready block to play
    volatile int head = 0, tail = 0, ready = 0, freeBlocks = audioRing;
    volatile std::uint32_t underrunCount = 0, blockCount = 0;
    float loadNow = 0.f, loadPeak = 0.f;
    float scratch[audioBlock * 2]{};
    bool quietNow = false;

    static Audio* instance;
};

}  // namespace prophet
