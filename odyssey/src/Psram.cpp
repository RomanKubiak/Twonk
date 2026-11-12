#include "Psram.hpp"

#include <cmath>
#include <cstdint>

#include "Board.hpp"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/structs/io_bank0.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

// APS6404/APS6408-class QSPI PSRAM on QMI chip-select 1, brought up with the
// sequence in the RP2350 datasheet ("Setting up the QMI for PSRAM"), which
// Waveshare's own Core2350B PSRAM example follows; that example also confirms
// CS = GP47 on this board.
//
// Everything that touches the QMI runs from RAM: reconfiguring the QMI while
// the CPU fetches instructions over XIP from the same peripheral would fault.
// Afterwards the chip is ordinary cached memory in the CS1 XIP window.

namespace odyssey {

std::size_t Psram::total = 0;
std::size_t Psram::used = 0;

namespace {

constexpr std::uint8_t cmdQuadEnd = 0xf5;      ///< leave QPI mode (read the id as plain SPI)
constexpr std::uint8_t cmdQuadEnable = 0x35;   ///< enter quad mode
constexpr std::uint8_t cmdReadId = 0x9f;
constexpr std::uint8_t cmdResetEnable = 0x66;
constexpr std::uint8_t cmdReset = 0x99;
constexpr std::uint8_t cmdQuadRead = 0xeb;
constexpr std::uint8_t cmdQuadWrite = 0x38;
constexpr std::uint8_t cmdNoop = 0xff;

constexpr std::uint8_t kgdPresent = 0x5d;      ///< "known good die" marker of a live part

constexpr float maxSelectSeconds = 0.000008f;     ///< longest CS low, 8 us (datasheet)
constexpr float minDeselectSeconds = 0.00000005f; ///< shortest CS high, 50 ns
constexpr float maxSckHz = 109000000.0f;          ///< highest SCK at 3.3 V

/// @brief Read the chip id. @return its size in bytes, or 0 if nothing answers.
std::size_t __no_inline_not_in_flash_func(readSize)() {
    std::uint32_t stash = save_and_disable_interrupts();

    qmi_hw->direct_csr = 30u << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS;
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}  // let the last XIP transfer cool down

    // leave QPI mode, in case the part (or a previous run) already entered it
    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    qmi_hw->direct_tx = QMI_DIRECT_TX_OE_BITS |
                        QMI_DIRECT_TX_IWIDTH_VALUE_Q << QMI_DIRECT_TX_IWIDTH_LSB | cmdQuadEnd;
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
    (void)qmi_hw->direct_rx;
    qmi_hw->direct_csr &= ~QMI_DIRECT_CSR_ASSERT_CS1N_BITS;

    // 0x9f, three address bytes, then manufacturer id, KGD and EID
    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    std::uint8_t kgd = 0;
    std::uint8_t eid = 0;
    for (int i = 0; i < 7; i++) {
        qmi_hw->direct_tx = i == 0 ? cmdReadId : cmdNoop;
        while (!(qmi_hw->direct_csr & QMI_DIRECT_CSR_TXEMPTY_BITS)) {}
        while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
        auto rx = static_cast<std::uint8_t>(qmi_hw->direct_rx);
        if (i == 5) kgd = rx;
        else if (i == 6) eid = rx;
    }
    qmi_hw->direct_csr &= ~(QMI_DIRECT_CSR_ASSERT_CS1N_BITS | QMI_DIRECT_CSR_EN_BITS);
    restore_interrupts(stash);

    if (kgd != kgdPresent) return 0;
    // EID density field: 0 -> 2 Mbyte, 1 -> 4 Mbyte, 2 (or EID 0x26) -> 8 Mbyte.
    auto density = static_cast<std::uint8_t>(eid >> 5);
    if (eid == 0x26 || density == 2) return 8u * 1024 * 1024;
    if (density == 1) return 4u * 1024 * 1024;
    return 2u * 1024 * 1024;
}

/// @brief Set the CS1 QMI timing for the current system clock.
void __no_inline_not_in_flash_func(setTiming)() {
    const float sysHz = static_cast<float>(clock_get_hz(clk_sys));
    const float secsPerCycle = 1.0f / sysHz;
    const auto clockDivider = static_cast<std::uint8_t>(std::ceil(sysHz / maxSckHz));
    // max select counts 64-cycle units; min deselect counts system cycles
    const auto maxSelect = static_cast<std::uint8_t>(maxSelectSeconds / secsPerCycle / 64.0f);
    const auto minDeselect =
        static_cast<std::uint8_t>(std::ceil(minDeselectSeconds / secsPerCycle) - 1.0f);

    std::uint32_t stash = save_and_disable_interrupts();
    qmi_hw->m[1].timing = QMI_M1_TIMING_PAGEBREAK_VALUE_1024 << QMI_M1_TIMING_PAGEBREAK_LSB |
                          3u << QMI_M1_TIMING_SELECT_HOLD_LSB |
                          1u << QMI_M1_TIMING_COOLDOWN_LSB |
                          1u << QMI_M1_TIMING_RXDELAY_LSB |
                          static_cast<std::uint32_t>(maxSelect) << QMI_M1_TIMING_MAX_SELECT_LSB |
                          static_cast<std::uint32_t>(minDeselect) << QMI_M1_TIMING_MIN_DESELECT_LSB |
                          static_cast<std::uint32_t>(clockDivider) << QMI_M1_TIMING_CLKDIV_LSB;
    restore_interrupts(stash);
}

/// @brief Put the chip in quad mode and map CS1 as readable/writable XIP memory.
void __no_inline_not_in_flash_func(enterQuadMode)() {
    std::uint32_t stash = save_and_disable_interrupts();
    qmi_hw->direct_csr = 30u << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS;
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}

    // reset-enable, reset, then quad-enable, repeated so the quad enable lands
    // after the reset has settled
    for (int i = 0; i < 34; i++) {
        qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
        qmi_hw->direct_tx = i == 0 ? cmdResetEnable : (i == 1 ? cmdReset : cmdQuadEnable);
        while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
        qmi_hw->direct_csr &= ~QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
        for (int j = 0; j < 20; j++) __asm volatile("nop");
        (void)qmi_hw->direct_rx;
    }
    qmi_hw->direct_csr &= ~(QMI_DIRECT_CSR_ASSERT_CS1N_BITS | QMI_DIRECT_CSR_EN_BITS);
    restore_interrupts(stash);

    setTiming();

    stash = save_and_disable_interrupts();
    qmi_hw->m[1].rfmt = QMI_M1_RFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_PREFIX_WIDTH_LSB |
                        QMI_M1_RFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_RFMT_ADDR_WIDTH_LSB |
                        QMI_M1_RFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_SUFFIX_WIDTH_LSB |
                        QMI_M1_RFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_RFMT_DUMMY_WIDTH_LSB |
                        QMI_M1_RFMT_DUMMY_LEN_VALUE_24 << QMI_M1_RFMT_DUMMY_LEN_LSB |
                        QMI_M1_RFMT_DATA_WIDTH_VALUE_Q << QMI_M1_RFMT_DATA_WIDTH_LSB |
                        QMI_M1_RFMT_PREFIX_LEN_VALUE_8 << QMI_M1_RFMT_PREFIX_LEN_LSB |
                        QMI_M1_RFMT_SUFFIX_LEN_VALUE_NONE << QMI_M1_RFMT_SUFFIX_LEN_LSB;
    qmi_hw->m[1].rcmd = static_cast<std::uint32_t>(cmdQuadRead) << QMI_M1_RCMD_PREFIX_LSB;
    qmi_hw->m[1].wfmt = QMI_M1_WFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_PREFIX_WIDTH_LSB |
                        QMI_M1_WFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_WFMT_ADDR_WIDTH_LSB |
                        QMI_M1_WFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_SUFFIX_WIDTH_LSB |
                        QMI_M1_WFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_WFMT_DUMMY_WIDTH_LSB |
                        QMI_M1_WFMT_DUMMY_LEN_VALUE_NONE << QMI_M1_WFMT_DUMMY_LEN_LSB |
                        QMI_M1_WFMT_DATA_WIDTH_VALUE_Q << QMI_M1_WFMT_DATA_WIDTH_LSB |
                        QMI_M1_WFMT_PREFIX_LEN_VALUE_8 << QMI_M1_WFMT_PREFIX_LEN_LSB |
                        QMI_M1_WFMT_SUFFIX_LEN_VALUE_NONE << QMI_M1_WFMT_SUFFIX_LEN_LSB;
    qmi_hw->m[1].wcmd = static_cast<std::uint32_t>(cmdQuadWrite) << QMI_M1_WCMD_PREFIX_LSB;
    xip_ctrl_hw->ctrl |= XIP_CTRL_WRITABLE_M1_BITS;   // CS1 is writable memory
    restore_interrupts(stash);
}

/// @brief Write and read back a pattern across @p bytes of the window.
/// @return @c true when every probe matched.
///
/// The id read alone is not proof: a mis-timed or absent part can still answer
/// with the right marker. Nothing uses the PSRAM unless this passes.
bool verifyWindow(std::size_t bytes) {
    auto* p = reinterpret_cast<volatile std::uint32_t*>(board::psramXipBase);
    const std::size_t words = bytes / sizeof(std::uint32_t);
    const std::size_t step = words / 64 ? words / 64 : 1;   // ~64 probes, both ends included
    for (std::size_t i = 0; i < words; i += step)
        p[i] = static_cast<std::uint32_t>(i * 2654435761u);
    p[words - 1] = 0xa5a5a5a5u;
    __dmb();
    for (std::size_t i = 0; i < words; i += step)
        if (p[i] != static_cast<std::uint32_t>(i * 2654435761u)) return false;
    return p[words - 1] == 0xa5a5a5a5u;
}

}  // namespace

std::size_t Psram::init(unsigned csPin) {
    total = 0;
    used = 0;

    gpio_set_function(csPin, GPIO_FUNC_XIP_CS1);
    std::size_t found = readSize();
    if (found == 0) return 0;       // nothing there: the delay stays disabled

    enterQuadMode();
    if (!verifyWindow(found)) return 0;

    total = found;
    return total;
}

void* Psram::alloc(std::size_t bytes) {
    if (!total) return nullptr;
    bytes = (bytes + 7u) & ~static_cast<std::size_t>(7u);
    if (used + bytes > total) return nullptr;
    void* p = reinterpret_cast<void*>(board::psramXipBase + used);
    used += bytes;
    return p;
}

}  // namespace odyssey
