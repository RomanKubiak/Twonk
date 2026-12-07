#!/usr/bin/env python3
"""Tap or drag on groovecan's main screen from a shell, for testing without a finger.

Creates a virtual multi-touch screen through /dev/uinput (so it needs root), waits for SDL to
pick it up, plays the gestures, and removes it again. groovecan puts any touch device but the
small QDtech panel on the main screen; coordinates are its pixels.

    sudo python3 touch_inject.py tap 658 161                 # a tap
    sudo python3 touch_inject.py tap 658 161 tap 658 161     # two
    sudo python3 touch_inject.py drag 190 340 260 300        # from (190, 340) to (260, 300)
    sudo python3 touch_inject.py --size 1920x1080 wait 0.5 tap 100 100

Standard library only (the core has no python-evdev).
"""
import fcntl
import os
import struct
import sys
import time

UI_SET_EVBIT, UI_SET_KEYBIT, UI_SET_ABSBIT, UI_SET_PROPBIT = 0x40045564, 0x40045565, 0x40045567, 0x4004556E
UI_DEV_CREATE, UI_DEV_DESTROY = 0x5501, 0x5502
EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
BTN_TOUCH = 0x14A
ABS_X, ABS_Y = 0, 1
ABS_MT_SLOT, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TRACKING_ID = 0x2F, 0x35, 0x36, 0x39
INPUT_PROP_DIRECT = 1


def main(argv):
    width, height = 1920, 1080
    if len(argv) >= 2 and argv[0] == "--size":
        width, height = (int(v) for v in argv[1].split("x"))
        argv = argv[2:]
    fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_KEY)
    fcntl.ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_ABS)
    for code in (ABS_X, ABS_Y, ABS_MT_SLOT, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TRACKING_ID):
        fcntl.ioctl(fd, UI_SET_ABSBIT, code)
    fcntl.ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_DIRECT)
    # struct uinput_user_dev: name[80], input_id (4 x u16), ff_effects_max, then absmax/min/fuzz/flat[64]
    absmax, absmin = [0] * 64, [0] * 64
    for code, top in ((ABS_X, width - 1), (ABS_Y, height - 1), (ABS_MT_POSITION_X, width - 1), (ABS_MT_POSITION_Y, height - 1),
                      (ABS_MT_SLOT, 9), (ABS_MT_TRACKING_ID, 65535)):
        absmax[code] = top
    dev = struct.pack("80sHHHHI", b"groovecan test touch", 0x06, 0x1234, 0x5678, 1, 0)
    dev += struct.pack("64i", *absmax) + struct.pack("64i", *absmin) + struct.pack("64i", *([0] * 64)) * 2
    os.write(fd, dev)
    fcntl.ioctl(fd, UI_DEV_CREATE)
    time.sleep(2.0)   # udev and SDL find the new device

    def emit(kind, code, value):
        t = time.time()
        os.write(fd, struct.pack("llHHi", int(t), int((t % 1) * 1e6), kind, code, value))

    tracking = [0]

    def at(x, y):
        emit(EV_ABS, ABS_MT_POSITION_X, x)
        emit(EV_ABS, ABS_MT_POSITION_Y, y)
        emit(EV_ABS, ABS_X, x)
        emit(EV_ABS, ABS_Y, y)

    def down(x, y):
        tracking[0] += 1
        emit(EV_ABS, ABS_MT_SLOT, 0)
        emit(EV_ABS, ABS_MT_TRACKING_ID, tracking[0])
        at(x, y)
        emit(EV_KEY, BTN_TOUCH, 1)
        emit(EV_SYN, 0, 0)

    def up():
        emit(EV_ABS, ABS_MT_TRACKING_ID, -1)
        emit(EV_KEY, BTN_TOUCH, 0)
        emit(EV_SYN, 0, 0)

    i = 0
    while i < len(argv):
        what = argv[i]
        if what == "tap":
            x, y = int(argv[i + 1]), int(argv[i + 2])
            down(x, y)
            time.sleep(0.08)
            up()
            time.sleep(0.35)
            i += 3
        elif what == "drag":
            x0, y0, x1, y1 = (int(v) for v in argv[i + 1:i + 5])
            down(x0, y0)
            for k in range(1, 21):
                time.sleep(0.02)
                at(x0 + (x1 - x0) * k // 20, y0 + (y1 - y0) * k // 20)
                emit(EV_SYN, 0, 0)
            time.sleep(0.05)
            up()
            time.sleep(0.35)
            i += 5
        elif what == "wait":
            time.sleep(float(argv[i + 1]))
            i += 2
        else:
            sys.exit("unknown gesture " + what)
    time.sleep(0.3)
    fcntl.ioctl(fd, UI_DEV_DESTROY)
    os.close(fd)


if __name__ == "__main__":
    main(sys.argv[1:])
