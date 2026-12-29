#!/usr/bin/env python3
"""On the core, for evo_compare.py: find both units, keep what they play and put it back.

    evo_state.py save              the ports to ./ports, edit buffers and the Evolver's main parameters to ./state.json
    evo_state.py restore           back again
    evo_state.py wav ALL OUT       of a raw 16-channel recording: Teensy L, Evolver L, Teensy R, Evolver R

Python standard library only.
"""
import array
import json
import os
import re
import select
import subprocess
import sys
import time
import wave

HEAD = [0xF0, 0x01, 0x20, 0x01]
INSTANCE = "Evolver 2"     # the Teensy's instance that is on the Tascam's 9 / 10 (heard there 2026-12-27; 1 is not)
CHANNELS = (8, 0, 9, 1)   # of the Tascam's sixteen


def ports():
    """[(alsa port, name)] of every raw MIDI port."""
    out = subprocess.run(["amidi", "-l"], capture_output=True, text=True).stdout
    return re.findall(r"^\s*[IO]+\s+(hw:\S+)[ \t]+(.*?)\s*$", out, re.M)


def ask(port, msg, kind, listen=None, wait=1.5):
    """Send a request to @p port; the first message of @p kind back on any of @p listen, or None."""
    readers = [subprocess.Popen(["amidi", "-p", p, "-r", "/dev/stdout"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
               for p in (listen or [port])]
    time.sleep(0.15)
    subprocess.run(["amidi", "-p", port, "-S", bytes(HEAD + msg + [0xF7]).hex()], stderr=subprocess.DEVNULL)
    bufs, end, found = {r.stdout.fileno(): bytearray() for r in readers}, time.monotonic() + wait, None
    while time.monotonic() < end and not found:
        for fd in select.select(list(bufs), [], [], 0.05)[0]:
            bufs[fd] += os.read(fd, 4096)
            i = bufs[fd].find(bytes(HEAD + [kind]))
            j = bufs[fd].find(b"\xf7", i) if i >= 0 else -1
            if j > 0:
                found = list(bufs[fd][i:j + 1])
    for r in readers:
        r.terminate()
        r.wait()
    return found


def send(port, msg):
    subprocess.run(["amidi", "-p", port, "-S", bytes(msg).hex()], check=False)


def save():
    teensy = [p for p, n in ports() if n == INSTANCE]
    romio = [p for p, n in ports() if "ROMIO" in n]
    ins = romio[:1]   # its second port is an output only
    evo = main = None
    for p in romio:
        reply = ask(p, [0x0E], 0x0F, ins)
        if reply:
            nib = reply[5:-1]
            evo, main = p, [nib[2 * k] | nib[2 * k + 1] << 4 for k in range(len(nib) // 2)]
            break
    alone = os.environ.get("ALONE")   # the Teensy by itself: to try a test without the Evolver
    if alone and not evo:
        evo, main = romio[-1], [0] * 3 + [36] + [0] * 12
    if not teensy or not evo:
        print("not found: teensy", teensy, "evolver", evo, "of", ports())
        return 1
    state = {"teensy": teensy[0], "evo": evo, "main": main,
             "edit": {"teensy": ask(teensy[0], [0x06], 0x03), "evo": ask(evo, [0x06], 0x03, ins)}}
    json.dump(state, open("state.json", "w"))
    open("ports", "w").write(f"TEENSY={teensy[0]}\nEVO={evo}\n")
    print("teensy", teensy[0], "evolver", evo, "main parameters", main, "edit buffers kept",
          {k: len(v or []) for k, v in state["edit"].items()})
    for unit in (evo, teensy[0]):   # Master Transpose shifts every note; the clock is the test's, over MIDI
        send(unit, HEAD + [0x09, 3, 36 & 15, 36 >> 4, 0xF7])
        send(unit, HEAD + [0x09, 7, 2, 0, 0xF7])
    return 0


def restore():
    state = json.load(open("state.json"))
    for n in (2, 3, 7):   # Master Volume (evo_sound.py turns it down), Master Transpose, MIDI Clock
        v = state["main"][n]
        send(state["evo"], HEAD + [0x09, n, v & 15, v >> 4, 0xF7])
    send(state["teensy"], [0xB0, 102, 127])   # the poly link
    for unit in ("teensy", "evo"):
        if state["edit"][unit]:
            send(state[unit], state["edit"][unit])
    return 0


def wav(raw, to):
    a = array.array("h")
    with open(raw, "rb") as f:
        a.frombytes(f.read())
    n = len(a) // 16
    out = array.array("h", bytes(2 * 4 * n))
    for k, c in enumerate(CHANNELS):
        out[k::4] = a[c:16 * n:16]
    w = wave.open(to, "wb")
    w.setparams((4, 2, 48000, n, "NONE", ""))
    w.writeframes(out.tobytes())
    w.close()
    level = [max(map(abs, a[c:16 * n:16 * 7]), default=0) for c in range(16)]
    print("the most on each of the sixteen inputs:", level)
    return 0


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    sys.exit(save() if what == "save" else restore() if what == "restore" else wav(*sys.argv[2:4]) if what == "wav" else print(__doc__) or 2)
