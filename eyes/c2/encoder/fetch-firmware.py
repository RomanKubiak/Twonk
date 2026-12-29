#!/usr/bin/env python3
"""Fetch the S905 encoder's firmware into this folder: h264_enc_mc_gx.bin, 8280 bytes.

Amlogic publishes it as a C array in its kernel source, with no licence to pass it on, so it stays out of git
(.gitignore). It is taken from a pinned commit and kept only if its sha256 is the known one.
"""
import hashlib, os, re, struct, sys, urllib.request

URL = ('https://raw.githubusercontent.com/khadas/linux/1bd6972cd0093725c0b1dc87f6546648bbb22452/'
       'drivers/amlogic/amports/arch/ucode/h264_enc/h264_enc_gx.h')
SHA = '0b33a732edc0a2f8303e2b66a4aa8f30c6fd06d0a0a7da633e369fec9b5bfd3b'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'h264_enc_mc_gx.bin')


def right(data): return hashlib.sha256(data).hexdigest() == SHA


if os.path.exists(OUT) and right(open(OUT, 'rb').read()): sys.exit(0)
text = urllib.request.urlopen(URL, timeout=60).read().decode('latin-1')
words = [int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]+)', text[text.index('{'):text.index('}')])]
data = struct.pack('<%dI' % len(words), *words)
if not right(data): sys.exit('the firmware at %s is not the known one' % URL)
with open(OUT, 'wb') as f: f.write(data)
print('fetched', OUT)
