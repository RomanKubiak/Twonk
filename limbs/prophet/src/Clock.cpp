// The flash timing check is a reduced form of PicoVintageSynthCollection's core/src/pico_hw.cpp
// ((c) 2026 Michi71, GPL-3.0-or-later): checksum a slab of flash at the bootrom's timing, raise
// the clock with the flash held slack, then keep the fastest timing that reproduces the sum.
#include "Clock.hpp"

#include "Config.hpp"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"
#include "pico_hw.h"

namespace prophet::clock {

namespace {

// QMI M0 timing words (COOLDOWN 1, PAGEBREAK none, SELECT_HOLD 0 ... as upstream's
// project_config.h): CLKDIV in the low byte, RXDELAY in bits 8-10.
constexpr std::uint32_t timingSlack = 0x60007208u;   // CLKDIV 8, RXDELAY 2: 55 MHz at 444
constexpr std::uint32_t timingMid = 0x60007504u;     // CLKDIV 4, RXDELAY 5: 111 MHz
constexpr std::uint32_t timingFast = 0x60007403u;    // CLKDIV 3, RXDELAY 4: 148 MHz

constexpr std::uint32_t probeWords = 8u * 1024u;     // 32 KB of the image itself

bool flashQuad = true;
std::uint32_t timingKept = timingSlack;

// Everything below runs from SRAM: while a candidate timing is in force every flash read is
// suspect, so it may corrupt data (the checksum) but never the instruction stream.

/// FNV-1a over the no-cache window: a cached second pass would "verify" any timing.
__attribute__((noinline)) std::uint32_t __not_in_flash_func(probe)() {
    const volatile std::uint32_t* p = reinterpret_cast<const volatile std::uint32_t*>(XIP_NOCACHE_NOALLOC_BASE);
    std::uint32_t h = 2166136261u;
    for (std::uint32_t i = 0; i < probeWords; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

__attribute__((noinline)) void __not_in_flash_func(applyTiming)(std::uint32_t timing) {
    qmi_hw->m[0].timing = timing;
    __dsb();
    (void)*reinterpret_cast<const volatile std::uint32_t*>(XIP_NOCACHE_NOALLOC_BASE);
    __dsb();
    __isb();
}

/// The candidates come in as arguments: a table in flash would be read under a candidate.
__attribute__((noinline)) std::uint32_t __not_in_flash_func(ladder)(std::uint32_t ref, std::uint32_t fast,
                                                                  std::uint32_t mid, std::uint32_t slack,
                                                                  bool* verified) {
    *verified = true;
    applyTiming(fast);
    if (probe() == ref) return fast;
    applyTiming(mid);
    if (probe() == ref) return mid;
    applyTiming(slack);
    if (probe() == ref) return slack;
    *verified = false;
    return slack;
}

__attribute__((noinline)) void __not_in_flash_func(raise)(std::uint32_t slack) {
    applyTiming(slack);
    set_sys_clock_hz(sysClockHz, false);
}

}  // namespace

Report init() {
    Report r;
    r.bootTiming = qmi_hw->m[0].timing;
    // Quad means the EBh command and a four-bit data phase; anything else the bootrom settled on
    // is a slower mode for a reason, so the flash keeps a slack timing then.
    const std::uint32_t width = (qmi_hw->m[0].rfmt & QMI_M0_RFMT_DATA_WIDTH_BITS) >> QMI_M0_RFMT_DATA_WIDTH_LSB;
    flashQuad = (qmi_hw->m[0].rcmd & 0xFFu) == 0xEBu && width == 2u;
    r.quad = flashQuad;

    const std::uint32_t ref = probe();       // at the timing the chip booted with: the truth

    // upstream ships 1.60 V for 444 MHz (its note: never bisected downward)
    vreg_disable_voltage_limit();
    vreg_set_voltage(VREG_VOLTAGE_1_60);
    sleep_ms(10);

    const std::uint32_t ints = save_and_disable_interrupts();
    raise(timingSlack);
    r.sysHz = clock_get_hz(clk_sys);
    if (r.sysHz == sysClockHz && flashQuad) {
        timingKept = ladder(ref, timingFast, timingMid, timingSlack, &r.verified);
    } else {
        applyTiming(timingSlack);
        timingKept = timingSlack;
        r.verified = probe() == ref;
    }
    restore_interrupts(ints);
    r.timing = timingKept;
    return r;
}

}  // namespace prophet::clock

// After flash_range_erase/program the SDK re-enters XIP with a slow serial read at CLKDIV 12:
// put the read mode back first, then the timing found above. RAM-resident, like its callers.
// (C++ linkage, as upstream's vs_store.cpp declares it through shim/pico_hw.h.)
void __attribute__((noinline)) __not_in_flash_func(picoface_flash_after_write)(void) {
    rom_flash_select_xip_read_mode(prophet::clock::flashQuad ? BOOTROM_XIP_MODE_EBH_QUAD : BOOTROM_XIP_MODE_BBH_DUAL, 3);
    rom_flash_flush_cache();
    __dsb();
    prophet::clock::applyTiming(prophet::clock::timingKept);
}
