#!/usr/bin/env python3
"""Dump a real Evolver's waveshapes and programs over a raw MIDI port (Python standard library only).

    evolver_dump.py /dev/snd/midiC5D0 OUTDIR [--waves] [--programs] [--out hw:5,0,1]

Both kinds when neither is given. --out sends the requests through another ALSA port (amidi):
an interface whose second output is the one wired to the Evolver's MIDI IN (the RoMIO's OUT 2),
which the device file, always its first port, cannot reach.

Writes OUTDIR/Evolver_Waveshapes.syx (Waveshape Data, 0 - 127: the VS ROM shapes and the user
shapes) and OUTDIR/Evolver_Programs.syx (Program Data, banks 1 - 4 x 128), each reply checked for
its kind, number and length before it is kept. The Evolver must have MIDI SysEx on (Global).
"""
import os
import select
import subprocess
import sys
import time

OUT_PORT = None   # an ALSA port for the requests (amidi -p), or None: the device file itself

WAVE_LEN = 300      # F0 01 20 01 0A nn [293] F7
PROGRAM_LEN = 228   # F0 01 20 01 02 bb pp [220] F7


def open_port(path):
    return os.open(path, os.O_RDWR | os.O_NONBLOCK)


def drain(fd):
    while select.select([fd], [], [], 0.05)[0]:
        try:
            if not os.read(fd, 4096):
                return
        except BlockingIOError:
            return


def request(fd, msg, head, length, timeout=1.5):
    """Send msg; return the first reply that starts with head and is length bytes, F7 last."""
    if OUT_PORT:
        subprocess.run(["amidi", "-p", OUT_PORT, "-S", bytes(msg).hex()], check=False)
    else:
        os.write(fd, bytes(msg))
    buf = bytearray()
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if select.select([fd], [], [], 0.05)[0]:
            try:
                buf += os.read(fd, 4096)
            except BlockingIOError:
                pass
            i = buf.find(bytes(head))
            if i >= 0 and len(buf) >= i + length:
                reply = bytes(buf[i:i + length])
                if reply[-1] == 0xF7 and all(b < 0x80 for b in reply[1:-1]):
                    return reply
                return None   # the right start, but damaged
    return None


def dump(fd, label, items, out_path):
    got = 0
    with open(out_path + ".tmp", "wb") as f:
        for n, (msg, head, length) in enumerate(items):
            reply = None
            for _ in range(3):
                drain(fd)
                reply = request(fd, msg, head, length)
                if reply:
                    break
                time.sleep(0.1)
            if reply:
                f.write(reply)
                got += 1
            print(f"\r{label} {n + 1:3d} / {len(items)}, {got:3d} received", end="", file=sys.stderr, flush=True)
            if n == 4 and got == 0:
                print(f"\nno answer to the first {label}s: is SysEx on (Global), and is the Evolver's "
                      "MIDI IN and OUT on this port?", file=sys.stderr)
                break
    print(file=sys.stderr)
    if got:
        os.replace(out_path + ".tmp", out_path)
    else:
        os.remove(out_path + ".tmp")
    return got


def main():
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    global OUT_PORT
    port, outdir = sys.argv[1], sys.argv[2]
    args = sys.argv[3:]
    if "--out" in args:
        OUT_PORT = args[args.index("--out") + 1]
        del args[args.index("--out"):args.index("--out") + 2]
    flags = set(args)
    waves = "--waves" in flags or not flags
    programs = "--programs" in flags or not flags
    fd = open_port(port)
    ok = True
    if "--listen" in flags:   # the Evolver's own MIDI Dump (Global knob 8, ALL, then START/STOP)
        print("listening: start MIDI Dump ALL on the Evolver now (quiet for 10 s ends it)", file=sys.stderr)
        buf, last, start = bytearray(), time.monotonic(), time.monotonic()
        while time.monotonic() - last < 10.0 and time.monotonic() - start < 300.0:
            if select.select([fd], [], [], 0.1)[0]:
                try:
                    chunk = os.read(fd, 4096)
                except BlockingIOError:
                    continue
                if chunk:
                    buf += chunk
                    if buf.find(b"\xF0\x01\x20\x01\x02") >= 0:
                        last = time.monotonic()
                    print(f"\r{buf.count(bytes([0xF0, 0x01, 0x20, 0x01, 0x02]))} programs", end="", file=sys.stderr, flush=True)
            elif buf.find(b"\xF0\x01\x20\x01\x02") < 0:
                last = time.monotonic()   # nothing yet: keep waiting (up to 5 minutes)
        print(file=sys.stderr)
        kept = bytearray()
        i = buf.find(b"\xF0\x01\x20\x01\x02")
        while i >= 0:
            msg = buf[i:i + PROGRAM_LEN]
            if len(msg) == PROGRAM_LEN and msg[-1] == 0xF7 and all(b < 0x80 for b in msg[1:-1]):
                kept += msg
            i = buf.find(b"\xF0\x01\x20\x01\x02", i + 1)
        if kept:
            with open(os.path.join(outdir, "Evolver_Programs.syx"), "wb") as f:
                f.write(kept)
        print(f"{len(kept) // PROGRAM_LEN} programs kept", file=sys.stderr)
        return 0 if kept else 1
    if waves:
        items = [([0xF0, 0x01, 0x20, 0x01, 0x0B, n, 0xF7], [0xF0, 0x01, 0x20, 0x01, 0x0A, n], WAVE_LEN) for n in range(128)]
        ok &= dump(fd, "waveshape", items, os.path.join(outdir, "Evolver_Waveshapes.syx")) > 0
    if programs:
        items = [([0xF0, 0x01, 0x20, 0x01, 0x05, b, p, 0xF7], [0xF0, 0x01, 0x20, 0x01, 0x02, b, p], PROGRAM_LEN)
                 for b in range(4) for p in range(128)]
        ok &= dump(fd, "program", items, os.path.join(outdir, "Evolver_Programs.syx")) > 0
    os.close(fd)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
