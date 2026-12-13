// The USB product name: the ALSA client "Evolver", its ports "Evolver 1" and "Evolver 2" (the
// jack names come from tools/usb_evolver.py). The core finds the board by it.
#include "usb_names.h"

#define PRODUCT {'E', 'v', 'o', 'l', 'v', 'e', 'r'}
#define PRODUCT_LEN 7

struct usb_string_descriptor_struct usb_string_product_name = {
    2 + PRODUCT_LEN * 2,
    3,
    PRODUCT
};
