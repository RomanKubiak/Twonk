#!/usr/bin/env python3
"""An EDID for the 21" monitor on the core's HDMI1, which sends none (and no hotplug).

    python3 make_edid.py   -> groovecan-1080p.bin

Without an EDID the kernel can only build a mode from the command line, and a plain
video=HDMI-A-2:1920x1080@60 comes out with GTF timings (~172 MHz pixel clock): the monitor
answers "signal out of range". This EDID offers the standard CEA-861 1080p60 timing instead
(148.5 MHz, 2200 x 1125 total, +H +V sync), the one every 1080p HDMI monitor takes.

On the core (see restore.sh):
    sudo install -D -m 644 groovecan-1080p.bin /lib/firmware/edid/groovecan-1080p.bin
    cmdline.txt:  drm.edid_firmware=HDMI-A-2:edid/groovecan-1080p.bin video=HDMI-A-2:D
(D forces the connector on, since no hotplug arrives either.)
"""
import os

e = bytearray(128)
e[0:8] = bytes([0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00])
# manufacturer "GVC", product 1, no serial, week 1 of 2026, EDID 1.3
mid = ((ord("G") - 64) << 10) | ((ord("V") - 64) << 5) | (ord("C") - 64)
e[8], e[9] = mid >> 8, mid & 0xFF
e[10], e[11] = 0x01, 0x00
e[16], e[17] = 1, 2026 - 1990
e[18], e[19] = 1, 3
e[20] = 0x80                    # digital input
e[21], e[22] = 0, 0             # no physical size: the app then keeps the layout it had with no
                                # EDID at all (uiScaleFor: a large screen without a size is 1.00)
e[23] = 120                     # gamma 2.2
e[24] = 0x0A                    # RGB colour, the first detailed timing is the preferred one
e[25:35] = bytes([0xEE, 0x91, 0xA3, 0x54, 0x4C, 0x99, 0x26, 0x0F, 0x50, 0x54])   # sRGB-ish chromaticity
e[35:38] = bytes([0x21, 0x08, 0x00])   # established: 640x480, 800x600, 1024x768 @ 60
e[38:54] = bytes([0xD1, 0xC0] + [0x01, 0x01] * 7)   # standard: 1920x1080 16:9 @ 60
# detailed timing 1: CEA 1080p60 - 148.5 MHz, H 1920 + 280 (88 / 44), V 1080 + 45 (4 / 5), size 0 mm
e[54:72] = bytes([0x02, 0x3A, 0x80, 0x18, 0x71, 0x38, 0x2D, 0x40, 0x58, 0x2C, 0x45, 0x00,
                  0x00, 0x00, 0x00, 0x00, 0x00, 0x1E])
# range limits: 50-75 Hz vertical, 30-83 kHz horizontal, 170 MHz
e[72:90] = bytes([0x00, 0x00, 0x00, 0xFD, 0x00, 0x32, 0x4B, 0x1E, 0x53, 0x11, 0x00, 0x0A] + [0x20] * 6)
# monitor name
name = b"groovecan\n"
e[90:108] = bytes([0x00, 0x00, 0x00, 0xFC, 0x00]) + name + b" " * (13 - len(name))
e[108:126] = bytes([0x00, 0x00, 0x00, 0x10] + [0x00] * 14)   # dummy descriptor
e[126] = 1                      # one extension: the CEA-861 block below
e[127] = (-sum(e[:127])) & 0xFF
assert sum(e) % 256 == 0 and len(e) == 128

# CEA-861 extension. Without it the Pi takes the sink for DVI: full-range RGB (0-255) and no AVI
# infoframe, while a monitor fed CEA 1080p assumes limited range (16-235) - everything lighter
# than ~92 % grey clips to white, and the app's light theme comes out as a white screen. With the
# HDMI vendor block the Pi runs HDMI, sends the infoframe, and outputs limited range for a CE
# format by itself (Broadcast RGB: Automatic), so the two agree.
x = bytearray(128)
blocks = bytes([
    0x41, 0x90,                         # video: VIC 16 (1080p60), native
    0x23, 0x09, 0x07, 0x07,             # audio: LPCM 2 ch, 32/44.1/48 kHz, 16/20/24 bit
    0x83, 0x01, 0x00, 0x00,             # speakers: front left / right
    0x65, 0x03, 0x0C, 0x00, 0x10, 0x00,  # HDMI vendor block (OUI 00-0C-03), physical address 1.0.0.0
    0xE2, 0x00, 0x40,                   # video capability: RGB quantisation range selectable (QS)
])
x[0], x[1] = 0x02, 0x03                 # CEA extension, revision 3
x[2] = 4 + len(blocks)                  # no detailed timings in this block
x[3] = 0x40                             # basic audio
x[4:4 + len(blocks)] = blocks
x[127] = (-sum(x[:127])) & 0xFF
assert sum(x) % 256 == 0

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "groovecan-1080p.bin")
with open(out, "wb") as f:
    f.write(e + x)
print("wrote", out)
