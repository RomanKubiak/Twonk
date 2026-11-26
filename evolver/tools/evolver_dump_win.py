#!/usr/bin/env python3
"""Dump a real Evolver's waveshapes and programs on Windows, through winmm (ctypes, no packages).

    evolver_dump_win.py --list
    evolver_dump_win.py PORT OUTDIR [--waves] [--programs] [--only N,N]

PORT is a name fragment ("RoMIO") or a number from --list, used for both input and output.
Writes OUTDIR/Evolver_Waveshapes.syx and OUTDIR/Evolver_Programs.syx, as evolver_dump.py does on
the core. The Evolver needs Global MIDI Rec = ALL and MIDI Xmit = ALL.
"""
import ctypes
import ctypes.wintypes as wt
import os
import sys
import time

winmm = ctypes.WinDLL("winmm")
MAXPNAMELEN = 32
MHDR_DONE = 0x1
CALLBACK_NULL = 0
MIM_BUFFERS, MIM_BUFSIZE = 32, 1024
WAVE_LEN, PROGRAM_LEN = 300, 228


class MIDIHDR(ctypes.Structure):
    pass


MIDIHDR._fields_ = [("lpData", ctypes.c_void_p), ("dwBufferLength", wt.DWORD), ("dwBytesRecorded", wt.DWORD),
                    ("dwUser", ctypes.c_size_t), ("dwFlags", wt.DWORD), ("lpNext", ctypes.POINTER(MIDIHDR)),
                    ("reserved", ctypes.c_size_t), ("dwOffset", wt.DWORD), ("dwReserved", ctypes.c_size_t * 8)]


class MIDIINCAPSW(ctypes.Structure):
    _fields_ = [("wMid", wt.WORD), ("wPid", wt.WORD), ("vDriverVersion", wt.UINT),
                ("szPname", wt.WCHAR * MAXPNAMELEN), ("dwSupport", wt.DWORD)]


class MIDIOUTCAPSW(ctypes.Structure):
    _fields_ = [("wMid", wt.WORD), ("wPid", wt.WORD), ("vDriverVersion", wt.UINT),
                ("szPname", wt.WCHAR * MAXPNAMELEN), ("wTechnology", wt.WORD), ("wVoices", wt.WORD),
                ("wNotes", wt.WORD), ("wChannelMask", wt.WORD), ("dwSupport", wt.DWORD)]


def ports():
    ins, outs = [], []
    for i in range(winmm.midiInGetNumDevs()):
        c = MIDIINCAPSW()
        winmm.midiInGetDevCapsW(i, ctypes.byref(c), ctypes.sizeof(c))
        ins.append(c.szPname)
    for i in range(winmm.midiOutGetNumDevs()):
        c = MIDIOUTCAPSW()
        winmm.midiOutGetDevCapsW(i, ctypes.byref(c), ctypes.sizeof(c))
        outs.append(c.szPname)
    return ins, outs


def pick(names, key):
    if key.isdigit():
        return int(key)
    for i, n in enumerate(names):
        if key.lower() in n.lower():
            return i
    raise SystemExit(f"no MIDI port matching {key!r} in {names}")


class Port:
    def __init__(self, in_id, out_id):
        self.hin, self.hout = wt.HANDLE(), wt.HANDLE()
        r = winmm.midiInOpen(ctypes.byref(self.hin), in_id, None, None, CALLBACK_NULL)
        if r:
            raise SystemExit(f"midiInOpen failed ({r}): is another program using the port?")
        r = winmm.midiOutOpen(ctypes.byref(self.hout), out_id, None, None, CALLBACK_NULL)
        if r:
            raise SystemExit(f"midiOutOpen failed ({r}): is another program using the port?")
        self.bufs, self.hdrs = [], []
        for _ in range(MIM_BUFFERS):
            b = ctypes.create_string_buffer(MIM_BUFSIZE)
            h = MIDIHDR(lpData=ctypes.cast(b, ctypes.c_void_p), dwBufferLength=MIM_BUFSIZE)
            winmm.midiInPrepareHeader(self.hin, ctypes.byref(h), ctypes.sizeof(h))
            winmm.midiInAddBuffer(self.hin, ctypes.byref(h), ctypes.sizeof(h))
            self.bufs.append(b)
            self.hdrs.append(h)
        winmm.midiInStart(self.hin)
        self.next = 0

    def read(self):
        """Whatever SysEx the driver has handed back, in order; the buffers go back to it."""
        out = bytearray()
        while True:
            h = self.hdrs[self.next]
            if not h.dwFlags & MHDR_DONE:
                return bytes(out)
            out += self.bufs[self.next].raw[:h.dwBytesRecorded]
            winmm.midiInUnprepareHeader(self.hin, ctypes.byref(h), ctypes.sizeof(h))
            h.dwFlags, h.dwBytesRecorded = 0, 0
            winmm.midiInPrepareHeader(self.hin, ctypes.byref(h), ctypes.sizeof(h))
            winmm.midiInAddBuffer(self.hin, ctypes.byref(h), ctypes.sizeof(h))
            self.next = (self.next + 1) % MIM_BUFFERS

    def send(self, msg):
        b = ctypes.create_string_buffer(bytes(msg), len(msg))
        h = MIDIHDR(lpData=ctypes.cast(b, ctypes.c_void_p), dwBufferLength=len(msg))
        winmm.midiOutPrepareHeader(self.hout, ctypes.byref(h), ctypes.sizeof(h))
        winmm.midiOutLongMsg(self.hout, ctypes.byref(h), ctypes.sizeof(h))
        end = time.monotonic() + 2.0
        while not h.dwFlags & MHDR_DONE and time.monotonic() < end:
            time.sleep(0.001)
        winmm.midiOutUnprepareHeader(self.hout, ctypes.byref(h), ctypes.sizeof(h))

    def close(self):
        winmm.midiInStop(self.hin)
        winmm.midiInReset(self.hin)
        for h in self.hdrs:
            winmm.midiInUnprepareHeader(self.hin, ctypes.byref(h), ctypes.sizeof(h))
        winmm.midiInClose(self.hin)
        winmm.midiOutClose(self.hout)


def request(port, msg, head, length, timeout=1.5):
    port.read()   # whatever was left over
    port.send(msg)
    buf = bytearray()
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        buf += port.read()
        i = buf.find(bytes(head))
        if i >= 0 and len(buf) >= i + length:
            reply = bytes(buf[i:i + length])
            return reply if reply[-1] == 0xF7 and all(b < 0x80 for b in reply[1:-1]) else None
        time.sleep(0.005)
    return None, bytes(buf)


def dump(port, label, items, path):
    got, first_miss = bytearray(), None
    for n, (msg, head, length) in enumerate(items):
        r = None
        for _ in range(3):
            r = request(port, msg, head, length)
            if isinstance(r, bytes):
                break
            if first_miss is None:
                first_miss = r
            time.sleep(0.05)
        if isinstance(r, bytes):
            got += r
        print(f"\r{label} {n + 1:3d} / {len(items)}, {len(got) // length:3d} received", end="", file=sys.stderr, flush=True)
        if n == 2 and not got:
            print(f"\nno {label}s coming back; what did come: {first_miss[1][:64].hex() if first_miss else ''}", file=sys.stderr)
            break
    print(file=sys.stderr)
    if got:
        with open(path, "wb") as f:
            f.write(got)
    return len(got) // items[0][2] if got else 0


def main():
    ins, outs = ports()
    if len(sys.argv) < 2 or sys.argv[1] == "--list":
        print("inputs: ", list(enumerate(ins)))
        print("outputs:", list(enumerate(outs)))
        return 0
    key, outdir = sys.argv[1], sys.argv[2]
    flags = sys.argv[3:]
    only = None
    if "--only" in flags:
        only = [int(x) for x in flags[flags.index("--only") + 1].split(",")]
    waves = "--waves" in flags or not any(f in flags for f in ("--waves", "--programs"))
    programs = "--programs" in flags or not any(f in flags for f in ("--waves", "--programs"))
    port = Port(pick(ins, key), pick(outs, key))
    try:
        if waves:
            numbers = only if only is not None else range(128)
            items = [([0xF0, 1, 0x20, 1, 0x0B, n, 0xF7], [0xF0, 1, 0x20, 1, 0x0A, n], WAVE_LEN) for n in numbers]
            print("waveshapes:", dump(port, "waveshape", items, os.path.join(outdir, "Evolver_Waveshapes.syx")), file=sys.stderr)
        if programs:
            items = [([0xF0, 1, 0x20, 1, 0x05, b, p, 0xF7], [0xF0, 1, 0x20, 1, 0x02, b, p], PROGRAM_LEN)
                     for b in range(4) for p in range(128)]
            print("programs:", dump(port, "program", items, os.path.join(outdir, "Evolver_Programs.syx")), file=sys.stderr)
    finally:
        port.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
