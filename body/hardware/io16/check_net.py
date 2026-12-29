#!/usr/bin/env python3
"""check_net.py NETLIST -- the net list KiCad reads from the schematic, against the two drawings
mono_line_input.svg / mono_line_output.svg and the audio board's connector pins, written out here
a second time and by hand rather than taken from the generator."""
import re
import sys

nets = {}
for m in re.finditer(r'\(net\s+\(code "?\d+"?\)\s+\(name "([^"]*)"\)(.*?)(?=\(net\s+\(code|\Z)', open(sys.argv[1], encoding="utf-8").read(), re.S):
    nets[m[1]] = {f"{a}.{b}" for a, b in re.findall(r'\(node\s+\(ref "([^"]+)"\)\s+\(pin "([^"]+)"\)', m[2])}
by_pin = {p: ends for ends in nets.values() for p in ends}
ground = nets["GND"]
want_ground = {"TP1.1"}
bad = []


def same(*pins):
    if by_pin.get(pins[0]) != set(pins):
        bad.append(f"want {sorted(pins)}, have {sorted(by_pin.get(pins[0], []))}")


# 8x8 board: inputs 3/4 = IN1, 5/6 = IN2, 7/8 = IN3, 9/10 = IN4; outputs 3/4 = OUT4 ... 9/10 = OUT1
IN_PIN, OUT_PIN = {1: 3, 2: 5, 3: 7, 4: 9}, {1: 9, 2: 7, 3: 5, 4: 3}
for n in range(1, 17):
    cable, ch = (n - 1) // 4 + 1, (n - 1) % 4 + 1
    same(f"J{n}.T", f"R{100+n}.1")
    same(f"R{100+n}.2", f"R{200+n}.1", f"C{100+n}.2")
    same(f"C{100+n}.1", f"P{cable}.{IN_PIN[ch]}")
    same(f"C{200+n}.1", f"P{cable}.{IN_PIN[ch] + 1}")
    want_ground |= {f"R{200+n}.2", f"C{200+n}.2", f"J{n}.S", f"J{n}.TN", f"J{100+n}.S", f"R{400+n}.2"}
    same(f"J{100+n}.T", f"R{300+n}.2")
    same(f"R{300+n}.1", f"R{400+n}.1", f"C{300+n}.2")
    same(f"C{300+n}.1", f"P{cable + 4}.{OUT_PIN[ch]}")
    same(f"P{cable + 4}.{OUT_PIN[ch] + 1}")
    for p in (f"J{n}.R", f"J{n}.RN", f"J{100+n}.TN", f"J{100+n}.R", f"J{100+n}.RN"):
        same(p)
for k in range(1, 9):
    want_ground |= {f"P{k}.11", f"P{k}.12"}
    same(f"P{k}.1")
    same(f"P{k}.2")
if ground != want_ground:
    bad.append(f"ground: extra {sorted(ground - want_ground)}, missing {sorted(want_ground - ground)}")
print("\n".join(bad) or f"net list ok: {len(nets)} nets, {len(by_pin)} pins")
sys.exit(bool(bad))
