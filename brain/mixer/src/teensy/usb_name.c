// The USB names: product "twonk mixer" (the ALSA card and MIDI client, so the core tells the
// mixer from the Evolver board, "Evolver") and manufacturer "twonk".
#include "usb_names.h"

#define MIDI_NAME {'t', 'w', 'o', 'n', 'k', ' ', 'm', 'i', 'x', 'e', 'r'}
#define MIDI_NAME_LEN 11

struct usb_string_descriptor_struct usb_string_product_name = {
    2 + MIDI_NAME_LEN * 2,
    3,
    MIDI_NAME
};

// The manufacturer every Twonk board reports, so they all read "twonk" in lsusb and
// /dev/serial/by-id (usb-twonk_<product>_<serial>), like the RP2350 boards.
#define MANUFACTURER {'t', 'w', 'o', 'n', 'k'}
#define MANUFACTURER_LEN 5

struct usb_string_descriptor_struct usb_string_manufacturer_name = {
    2 + MANUFACTURER_LEN * 2,
    3,
    MANUFACTURER
};
