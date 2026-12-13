# PlatformIO pre-script: how the board presents itself over USB.
#
# USB_MIDI4_SERIAL gives four MIDI ports named "Teensy MIDIx4 MIDI 1..4" and a serial port.
# The board runs two Evolver instances, so it should show two MIDI ports, Evolver 1 (A) and
# Evolver 2 (B), and the serial port for debug output.
#
# Teensyduino has no setting for the number of ports or their names, so its usb_desc.c (the
# descriptors) is patched as it is built: the framework's own file is read, changed in a few
# checked places, written to the build directory and compiled instead of it. Every other core
# file keeps USB_MIDI4_SERIAL's settings (endpoints, sizes); only the descriptors say 2 cables,
# and the firmware uses cables 0 and 1 only. The product name ("Evolver") is in
# src/teensy/usb_name.c. The manufacturer stays "Teensyduino", so /dev/serial/by-id/*Teensy*
# (the upload script and the core) still finds the board.
#
# Linux (snd-usb-audio) names a port "<product> <jack name>", so jack names "1" and "2" make
# the ALSA ports "Evolver 1" and "Evolver 2" under the client "Evolver".
import os
import re

Import("env")  # noqa: F821  (PlatformIO's SCons environment)

CABLES = 2
JACK_NAMES = ["1", "2"]   # one per cable: the ports are "<product> <jack name>"
FIRST_STRING = 0x10       # string descriptor indexes for the jack names (clear of the core's)


def patched(source):
    """The framework's usb_desc.c with 2 cables and named jacks; fails loudly if it changed."""
    def sub(pattern, replacement, text, what, count=0):
        new, n = re.subn(pattern, replacement, text, count=count)
        if n == 0:
            raise SystemExit("usb_evolver.py: Teensyduino's usb_desc.c changed - cannot patch " + what)
        return new

    text = sub(r'(#include "usb_desc.h"\n)',
               r'\1#undef MIDI_NUM_CABLES\n#define MIDI_NUM_CABLES %d   // usb_evolver.py\n' % CABLES,
               source, "the cable count", 1)
    # cable 1's four jacks (written out in full, once per speed)
    text = sub(r'\b0,(\s*)// iJack\b', r'%d,\1// iJack (usb_evolver.py)' % FIRST_STRING, text, "cable 1's jack names")
    # cables 2 and up: the pair macro's four iJack fields (it is defined once per speed)
    jack = "%d" % (FIRST_STRING + 1)

    def name_pair(m):
        body = m.group(2)
        new_body = (body.replace("(a), 0, \\", "(a), %s, \\" % jack)
                        .replace("(b), 0, \\", "(b), %s, \\" % jack)
                        .replace("(b), 1, 0, \\", "(b), 1, %s, \\" % jack)
                        .replace("(a), 1, 0,", "(a), 1, %s," % jack))
        if new_body.count(jack) != 4:
            raise SystemExit("usb_evolver.py: Teensyduino's usb_desc.c changed - the jack pair macro is not as expected")
        return m.group(1) + new_body

    text = sub(r'(#define MIDI_INTERFACE_JACK_PAIR\(a, b, c, d\) \\\n)(.*?\n.*?\n.*?\n[^\n]*?,)(?=\n)', name_pair, text,
               "the jack pair macro")
    # the jack names' string descriptors, and their entries in the descriptor list
    strings = ""
    entries = ""
    for i, name in enumerate(JACK_NAMES):
        chars = ", ".join("'%s'" % c for c in name)
        strings += ("PROGMEM const struct usb_string_descriptor_struct usb_string_evolver_jack%d = {\n"
                    "        2 + %d * 2,\n        3,\n        {%s}\n};\n" % (i, len(name), chars))
        entries += "        {0x03%02X, 0x0409, (const uint8_t *)&usb_string_evolver_jack%d, 0},\n" % (FIRST_STRING + i, i)
    text = sub(r'(PROGMEM const struct usb_string_descriptor_struct string0 = )', strings.replace("\\", "\\\\") + r'\1',
               text, "the string descriptors", 1)
    text = sub(r'(        \{0x0300, 0x0000, \(const uint8_t \*\)&string0, 0\},\n)', entries.replace("\\", "\\\\") + r'\1',
               text, "the descriptor list", 1)
    return text


platform = env.PioPlatform()  # noqa: F821
core = env.BoardConfig().get("build.core")  # noqa: F821
original = os.path.join(platform.get_package_dir("framework-arduinoteensy"), "cores", core, "usb_desc.c")
generated = os.path.join(env.subst("$BUILD_DIR"), "usb_desc_evolver.c")  # noqa: F821
os.makedirs(os.path.dirname(generated), exist_ok=True)
with open(original, encoding="latin-1") as f:
    text = patched(f.read())
if not os.path.exists(generated) or open(generated, encoding="latin-1").read() != text:
    with open(generated, "w", encoding="latin-1", newline="\n") as f:
        f.write(text)


def use_patched(env, node):
    if os.path.basename(node.get_path()) != "usb_desc.c":
        return node
    return env.Object(os.path.join("$BUILD_DIR", "FrameworkArduino", "usb_desc_evolver.o"), generated)


env.AddBuildMiddleware(use_patched, "*usb_desc.c")  # noqa: F821
