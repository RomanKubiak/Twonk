// The USB manufacturer name: "twonk", as on every Twonk board.
#include "usb_names.h"

// The manufacturer every Twonk board reports, so they all read "twonk" in lsusb and
// /dev/serial/by-id (usb-twonk_<product>_<serial>), like the RP2350 boards.
#define MANUFACTURER {'t', 'w', 'o', 'n', 'k'}
#define MANUFACTURER_LEN 5

struct usb_string_descriptor_struct usb_string_manufacturer_name = {
    2 + MANUFACTURER_LEN * 2,
    3,
    MANUFACTURER
};
