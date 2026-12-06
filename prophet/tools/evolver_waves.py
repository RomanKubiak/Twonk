#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The Prophet VS's ROM waves from the Evolver's dump, as a VS-WAVES.DAT for upstream's gen_data.py.

The Evolver's waveshapes 1-96 are the Prophet VS's ROM waves. groovecan's Evolver firmware has
them as dumped from a real Evolver (evolver/src/RomWaveshapes.cpp, from
resources/Evolver_Waveshapes.syx), full-scale int16 = the VS's 12 bits shifted up by four.
Shape k is VS wave 31 + k: shape 1, the sine, is wave 32; shape 95, silence, is wave 126.

VS-WAVES.DAT (gen_data.py --vswaves): 128 samples a wave, 16-bit big-endian, 12 bits shifted
left by four, ordered by wave number. Waves 0-31 (the VS's user RAM) are left empty.

usage: evolver_waves.py RomWaveshapes.cpp VS-WAVES.DAT
"""
import re
import struct
import sys


def main():
    src, out = sys.argv[1], sys.argv[2]
    text = open(src, encoding='utf-8').read()
    body = text[text.index('romWaveshapes[romWaveshapeCount][romWaveshapeLength]'):]
    shapes = []
    for block in re.findall(r'\{\s*//\s*\d+\s*([^{}]*)\}', body):
        values = [int(v) for v in re.findall(r'-?\d+', block)]
        if len(values) != 128:
            sys.exit(f'{src}: a shape of {len(values)} samples')
        shapes.append(values)
    if len(shapes) < 96:
        sys.exit(f'{src}: {len(shapes)} shapes, the VS needs 96')
    waves = [[0] * 128 for _ in range(128)]
    for k in range(1, 97):                      # shape k -> VS wave 31 + k
        waves[31 + k] = [(v >> 4) << 4 for v in shapes[k - 1]]   # exactly 12 bits
    with open(out, 'wb') as f:
        for w in waves:
            f.write(struct.pack('>128h', *w))
    print(f'VS waves 32-127 from {src} (Evolver shapes 1-96) -> {out}')


if __name__ == '__main__':
    main()
