#include "Audio.hpp"

#include "Board.hpp"
#include "Fast.hpp"
#include "Engine.hpp"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "i2s.pio.h"

namespace odyssey {

namespace {

PIO pio = pio0;

std::int16_t toI16(float x) {
    x *= 32767.0f;
    if (x > 32767.0f) x = 32767.0f;
    if (x < -32768.0f) x = -32768.0f;
    return static_cast<std::int16_t>(x);
}

}  // namespace

Audio* Audio::instance = nullptr;

void Audio::render(int bank) {
    engine->renderBlock(renderLeft, renderRight);
    for (int i = 0; i < audioBlock; i++) {
        auto l = static_cast<std::uint16_t>(toI16(renderLeft[i]));
        auto r = static_cast<std::uint16_t>(toI16(renderRight[i]));
        buf[bank][2 * i] = static_cast<std::uint32_t>(l) << 16;      // left slot
        buf[bank][2 * i + 1] = static_cast<std::uint32_t>(r) << 16;  // right slot
    }
}

void Audio::dmaIrq() {
    for (int b = 0; b < 2; b++) {
        if (dma_channel_get_irq0_status(dmaCh[b])) {
            dma_channel_acknowledge_irq0(dmaCh[b]);
            dma_channel_set_read_addr(dmaCh[b], buf[b], false);
            dma_channel_set_trans_count(dmaCh[b], audioBlock * 2, false);
            render(b);
        }
    }
}

void Audio::dmaIrqTrampoline() { instance->dmaIrq(); }

void Audio::init(Engine& engineRef) {
    fast::flushDenormals();     // core 1 runs every envelope and filter tail
    engine = &engineRef;
    instance = this;

    uint offset = pio_add_program(pio, &i2s_out_program);
    sm = static_cast<unsigned>(pio_claim_unused_sm(pio, true));
    i2s_out_program_init(pio, sm, offset, board::pinI2sDin, board::pinI2sBck);

    // 128 PIO cycles per stereo frame (64 BCK, 2 cycles each).
    float div = static_cast<float>(clock_get_hz(clk_sys)) / (128.0f * sampleRate);
    pio_sm_set_clkdiv(pio, sm, div);

    for (int b = 0; b < 2; b++) {
        dmaCh[b] = dma_claim_unused_channel(true);
        render(b);
    }
    for (int b = 0; b < 2; b++) {
        dma_channel_config c = dma_channel_get_default_config(dmaCh[b]);
        channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
        channel_config_set_read_increment(&c, true);
        channel_config_set_write_increment(&c, false);
        channel_config_set_dreq(&c, pio_get_dreq(pio, sm, true));
        channel_config_set_chain_to(&c, dmaCh[b ^ 1]);
        dma_channel_configure(dmaCh[b], &c, &pio->txf[sm], buf[b], audioBlock * 2, false);
        dma_channel_set_irq0_enabled(dmaCh[b], true);
    }

    irq_set_exclusive_handler(DMA_IRQ_0, dmaIrqTrampoline);
    irq_set_enabled(DMA_IRQ_0, true);

    pio_sm_set_enabled(pio, sm, true);
    dma_channel_start(dmaCh[0]);
}

}  // namespace odyssey
