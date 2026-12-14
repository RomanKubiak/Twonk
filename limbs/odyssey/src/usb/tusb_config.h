// TinyUSB device configuration: a composite USB-MIDI + vendor-bulk device.
// stdio/debug goes to UART (GP0/GP1), not USB, so TinyUSB owns the USB device.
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

// Enabled device classes.
#define CFG_TUD_MIDI    1
#define CFG_TUD_VENDOR  1       // bulk link for audio-rate parameter frames
#define CFG_TUD_CDC     0
#define CFG_TUD_MSC     0
#define CFG_TUD_HID     0

// FIFO sizes.
#define CFG_TUD_MIDI_RX_BUFSIZE   128
#define CFG_TUD_MIDI_TX_BUFSIZE   128
#define CFG_TUD_VENDOR_RX_BUFSIZE 256
#define CFG_TUD_VENDOR_TX_BUFSIZE 256
