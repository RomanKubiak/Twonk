// The USB product name: the ALSA client "Evolver", its ports "Evolver 1" and "Evolver 2" (the
// jack names come from tools/usb_evolver.py). The core finds the board by it, so it stays
// "Evolver"; the manufacturer is "twonk".
#include "usb_names.h"

#define PRODUCT {'E', 'v', 'o', 'l', 'v', 'e', 'r'}
#define PRODUCT_LEN 7

struct usb_string_descriptor_struct usb_string_product_name = {
    2 + PRODUCT_LEN * 2,
    3,
    PRODUCT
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
