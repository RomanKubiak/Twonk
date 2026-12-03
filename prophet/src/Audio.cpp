#include "Audio.hpp"

#include "Board.hpp"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "i2s.pio.h"

namespace prophet {

namespace {

PIO pio = pio0;

/// 16-bit sample in the top half of the 32-bit I2S slot (see i2s.pio).
std::uint32_t slot(float x) {
    x *= 32767.0f;
    if (x > 32767.0f) x = 32767.0f;
    if (x < -32768.0f) x = -32768.0f;
    return static_cast<std::uint32_t>(static_cast<std::uint16_t>(static_cast<std::int16_t>(x))) << 16;
}

}  // namespace

Audio* Audio::instance = nullptr;

void Audio::assign(int c) {
    const std::uint32_t* src;
    if (ready > 0) {
        playing[c] = tail;
        src = ring[tail];
        tail = (tail + 1) % audioRing;
        ready = ready - 1;
    } else {
        playing[c] = -1;
        src = silence;
        underrunCount = underrunCount + 1;
    }
    dma_channel_set_read_addr(dmaCh[c], src, false);
    dma_channel_set_trans_count(dmaCh[c], audioBlock * 2, false);
}

void Audio::irq() {
    for (int c = 0; c < 2; c++) {
        if (!dma_channel_get_irq0_status(dmaCh[c])) continue;
        dma_channel_acknowledge_irq0(dmaCh[c]);
        blockCount = blockCount + 1;
        if (playing[c] >= 0) freeBlocks = freeBlocks + 1;    // played: its block is free again
        assign(c);   // armed now, started by the chain when the other channel finishes
    }
}

void Audio::irqTrampoline() { instance->irq(); }

bool Audio::fill() {
    if (quietNow) return false;
    bool any = false;
    while (freeBlocks > 0) {
        const std::uint32_t t0 = time_us_32();
        render(scratch, audioBlock);
        std::uint32_t* out = ring[head];
        for (int i = 0; i < audioBlock * 2; i++) out[i] = slot(scratch[i]);
        const std::uint32_t us = time_us_32() - t0;
        loadNow = static_cast<float>(us) * 100.f * static_cast<float>(sampleRate) /
                  (static_cast<float>(audioBlock) * 1.0e6f);
        if (loadNow > loadPeak) loadPeak = loadNow;
        const std::uint32_t ints = save_and_disable_interrupts();
        head = (head + 1) % audioRing;
        ready = ready + 1;
        freeBlocks = freeBlocks - 1;
        restore_interrupts(ints);
        any = true;
    }
    return any;
}

void Audio::startRing() {
    head = tail = 0;
    ready = 0;
    freeBlocks = audioRing;
    for (int c = 0; c < 2; c++) {
        dma_channel_config cfg = dma_channel_get_default_config(dmaCh[c]);
        channel_config_set_transfer_data_size(&cfg, DMA_SIZE_32);
        channel_config_set_read_increment(&cfg, true);
        channel_config_set_write_increment(&cfg, false);
        channel_config_set_dreq(&cfg, pio_get_dreq(pio, sm, true));
        channel_config_set_chain_to(&cfg, dmaCh[c ^ 1]);
        playing[c] = -1;
        dma_channel_configure(dmaCh[c], &cfg, &pio->txf[sm], silence, audioBlock * 2, false);
        dma_channel_set_irq0_enabled(dmaCh[c], true);
    }
    dma_channel_start(dmaCh[0]);
}

void Audio::init(RenderFn fn) {
    render = fn;
    instance = this;
    const uint offset = pio_add_program(pio, &i2s_out_program);
    sm = static_cast<unsigned>(pio_claim_unused_sm(pio, true));
    i2s_out_program_init(pio, sm, offset, board::pinI2sDin, board::pinI2sBck);
    // 128 PIO cycles per stereo frame (64 BCK, 2 cycles each). At 444 MHz the divider is
    // 78 + 166/256: 44101.6 Hz, which the PCM5102's PLL takes from BCK.
    const float div = static_cast<float>(clock_get_hz(clk_sys)) / (128.0f * static_cast<float>(sampleRate));
    pio_sm_set_clkdiv(pio, sm, div);
    for (int c = 0; c < 2; c++) dmaCh[c] = dma_claim_unused_channel(true);
    irq_set_exclusive_handler(DMA_IRQ_0, irqTrampoline);
    irq_set_enabled(DMA_IRQ_0, true);
    pio_sm_set_enabled(pio, sm, true);
    startRing();    // silence first; the blocks rendered now follow it
    fill();
}

void Audio::quiet() {
    if (quietNow) return;
    quietNow = true;
    irq_set_enabled(DMA_IRQ_0, false);
    for (int c = 0; c < 2; c++) {
        dma_channel_set_irq0_enabled(dmaCh[c], false);
        dma_channel_abort(dmaCh[c]);
        dma_channel_acknowledge_irq0(dmaCh[c]);
    }
    // one channel, no chain, the same zero word for as long as it takes
    dma_channel_config cfg = dma_channel_get_default_config(dmaCh[0]);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_32);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, false);
    channel_config_set_dreq(&cfg, pio_get_dreq(pio, sm, true));
    dma_channel_configure(dmaCh[0], &cfg, &pio->txf[sm], &zero, 0x0FFFFFFFu, true);
}

void Audio::resume() {
    if (!quietNow) return;
    dma_channel_abort(dmaCh[0]);
    dma_channel_acknowledge_irq0(dmaCh[0]);
    quietNow = false;
    irq_set_enabled(DMA_IRQ_0, true);
    startRing();
    fill();
}

}  // namespace prophet
