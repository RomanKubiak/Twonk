// The USB MIDI port's name, so the core tells the mixer from the Evolver board ("Teensy MIDIx4").
#include "usb_names.h"

#define MIDI_NAME {'g', 'r', 'o', 'o', 'v', 'e', 'c', 'a', 'n', ' ', 'm', 'i', 'x', 'e', 'r'}
#define MIDI_NAME_LEN 15

struct usb_string_descriptor_struct usb_string_product_name = {
    2 + MIDI_NAME_LEN * 2,
    3,
    MIDI_NAME
};
