#!/usr/bin/env python3
"""Send a SysEx file (program dumps) to a real Evolver over a raw MIDI port, paced so it can
store each program before the next arrives (Python standard library only).

    evolver_send.py /dev/snd/midiC5D0 Evolver_Programs_All_3-0.syx [--gap 0.3]

Program Data messages (F0 01 20 01 02 bank prog ...) are stored by the Evolver in the slot they
name, overwriting it: this replaces the unit's programs.
"""
import os
import sys
import time


def main():
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    port, path = sys.argv[1], sys.argv[2]
    gap = float(sys.argv[sys.argv.index("--gap") + 1]) if "--gap" in sys.argv else 0.3
    data = open(path, "rb").read()
    msgs, i = [], data.find(b"\xF0")
    while i >= 0:
        j = data.find(b"\xF7", i)
        if j < 0:
            break
        msgs.append(data[i:j + 1])
        i = data.find(b"\xF0", j)
    fd = os.open(port, os.O_WRONLY)
    for n, m in enumerate(msgs):
        os.write(fd, m)
        # the wire takes 0.32 ms a byte at 31250 baud; then the gap for the Evolver to store it
        time.sleep(len(m) * 0.00032 + gap)
        print(f"\r{n + 1} / {len(msgs)} sent", end="", file=sys.stderr, flush=True)
    os.close(fd)
    print(file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
