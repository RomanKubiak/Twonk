// Pico SDK board definition: Waveshare Core2350B (RP2350B + 8 MB PSRAM + 16 MB
// flash). Based on the SDK's boards/pico2.h, extended for the B package and the
// on-board QSPI PSRAM.
//
// -----------------------------------------------------
// NOTE: THIS HEADER IS ALSO INCLUDED BY ASSEMBLER SO
//       SHOULD ONLY CONSIST OF PREPROCESSOR DIRECTIVES
// -----------------------------------------------------

// pico_cmake_set PICO_PLATFORM=rp2350-arm-s

#ifndef _BOARDS_WAVESHARE_CORE2350B_H
#define _BOARDS_WAVESHARE_CORE2350B_H

// For board detection
#define WAVESHARE_CORE2350B

#ifndef PICO_RP2350B
#define PICO_RP2350B 1          // 80-pin B package: 48 GPIO
#endif

// --- UART (debug) ---
#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif
#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 0
#endif
#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 1
#endif

// --- FLASH ---
// 16 MB QSPI flash (W25Q128 or compatible); W25Q080 boot2 is forward-compatible.
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif
// pico_cmake_set_default PICO_FLASH_SIZE_BYTES = (16 * 1024 * 1024)
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

// --- PSRAM ---
// 8 MB APS6408-class PSRAM on QMI chip-select 1 (GP47). The SDK's PSRAM support
// is enabled from software (see src/psram.c); this records the pin for it.
#ifndef PICO_DEFAULT_PSRAM_CS_PIN
#define PICO_DEFAULT_PSRAM_CS_PIN 47
#endif

#ifndef PICO_RP2350_A2_SUPPORTED
#define PICO_RP2350_A2_SUPPORTED 1
#endif

#endif
