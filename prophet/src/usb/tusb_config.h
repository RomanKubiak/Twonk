// TinyUSB device configuration: USB-MIDI (plus the picotool reset interface, src/UsbReset.cpp).
// stdio/debug goes to UART0 (GP0/GP1), not USB.
#pragma once

#define CFG_TUSB_MCU          OPT_MCU_RP2040   // RP2350 uses the same TinyUSB port
#define CFG_TUSB_OS           OPT_OS_PICO
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

#ifndef CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_SECTION
#endif
#ifndef CFG_TUSB_MEM_ALIGN
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))
#endif

#define CFG_TUD_ENDPOINT0_SIZE 64

#define CFG_TUD_MIDI    1
#define CFG_TUD_VENDOR  0
#define CFG_TUD_CDC     0
#define CFG_TUD_MSC     0
#define CFG_TUD_HID     0

// Larger than odyssey's: a VS bank dump is 16 KB of SysEx, and the wave dump 12 KB.
#define CFG_TUD_MIDI_RX_BUFSIZE 512
#define CFG_TUD_MIDI_TX_BUFSIZE 512
