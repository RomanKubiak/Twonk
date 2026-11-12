/// @file
/// @brief USB descriptors for the odyssey composite device (MIDI + vendor bulk).
///
/// One USB-MIDI function (so the core sees a standard ALSA MIDI port) plus one
/// vendor interface with bulk IN/OUT endpoints (the optional low-latency control
/// link). The callbacks keep C linkage because TinyUSB resolves them as C
/// symbols. Standard TinyUSB boilerplate - verify endpoint numbers and string
/// indices against your build.
#include "pico/unique_id.h"
#include "pico/usb_reset_interface.h"
#include "tusb.h"

#define USB_VID 0xCAFE          // TODO: use a real/allocated VID:PID for release
#define USB_PID 0x4005

extern "C" {

static const tusb_desc_device_t descDevice = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0x00,
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,
    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01,
};

const uint8_t* tud_descriptor_device_cb(void) {
    return reinterpret_cast<const uint8_t*>(&descDevice);
}

enum { ITF_NUM_MIDI = 0, ITF_NUM_MIDI_STREAMING, ITF_NUM_VENDOR, ITF_NUM_RESET, ITF_NUM_TOTAL };

#define EPNUM_MIDI_OUT   0x01
#define EPNUM_MIDI_IN    0x81
#define EPNUM_VENDOR_OUT 0x02
#define EPNUM_VENDOR_IN  0x82

// The picotool reset interface: one interface descriptor, no endpoints (see UsbReset.cpp).
#define TUD_RPI_RESET_DESC_LEN 9
#define TUD_RPI_RESET_DESCRIPTOR(_itfnum, _stridx)                                    \
    9, TUSB_DESC_INTERFACE, _itfnum, 0, 0, TUSB_CLASS_VENDOR_SPECIFIC,                \
        RESET_INTERFACE_SUBCLASS, RESET_INTERFACE_PROTOCOL, _stridx

#define CONFIG_TOTAL_LEN \
    (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN + TUD_VENDOR_DESC_LEN + TUD_RPI_RESET_DESC_LEN)

static const uint8_t descConfiguration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 4, EPNUM_MIDI_OUT, EPNUM_MIDI_IN, 64),
    TUD_VENDOR_DESCRIPTOR(ITF_NUM_VENDOR, 5, EPNUM_VENDOR_OUT, EPNUM_VENDOR_IN, 64),
    TUD_RPI_RESET_DESCRIPTOR(ITF_NUM_RESET, 6),
};

const uint8_t* tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return descConfiguration;
}

static const char* stringDesc[] = {
    (const char[]){0x09, 0x04},     // 0: English (0x0409)
    "groovecan",                     // 1: Manufacturer
    "odyssey synth",                 // 2: Product
    nullptr,                         // 3: Serial - filled from the chip id (see below)
    "odyssey MIDI",                  // 4: MIDI interface
    "odyssey link",                  // 5: Vendor link interface
    "Reset",                         // 6: picotool reset interface
};

static uint16_t descStr[32];

// The board's unique id as the USB serial. picotool tracks a device by serial
// across the reboot into BOOTSEL, so a fixed string makes `picotool load -f`
// lose the board the moment it reboots.
static const char* serialString(void) {
    static char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    if (serial[0] == 0) pico_get_unique_board_id_string(serial, sizeof serial);
    return serial;
}

const uint16_t* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    uint8_t chrCount;
    if (index == 0) {
        descStr[1] = 0x0409;
        chrCount = 1;
    } else {
        if (index >= sizeof(stringDesc) / sizeof(stringDesc[0])) return nullptr;
        const char* str = index == 3 ? serialString() : stringDesc[index];
        chrCount = 0;
        while (str[chrCount] && chrCount < 31) {
            descStr[1 + chrCount] = str[chrCount];
            chrCount++;
        }
    }
    descStr[0] = static_cast<uint16_t>((TUSB_DESC_STRING << 8) | (2 * chrCount + 2));
    return descStr;
}

}  // extern "C"
