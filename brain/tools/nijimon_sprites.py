#!/usr/bin/env python3
"""The BELL panel's pictures: Nijimon Bell's own SVGs (src/DRUMS/NIJIMONBELL/upstream/assets: the car, the
city, the unicorn; see its README for where they come from) as 8-bit sprites -> src/DRUMS/NIJIMONBELL/NijimonSprites.inc.

Each SVG is drawn by rsvg-convert at a small size (the sprite's pixels are the panel's "8-bit" blocks),
its see-through pixels dropped, its colours cut to a palette of at most 16, and each row written as runs
of one colour: y, x, length, colour. The panel draws the runs as blocks, and its glow and glitch from
them. Needs rsvg-convert and Pillow; run from anywhere.
"""
import io
import os
import subprocess

from PIL import Image

here = os.path.dirname(os.path.abspath(__file__)) + "/.."
assets = here + "/cells/nijimonbell/upstream/assets/"

# name, file, width the SVG is drawn at
sprites = [("car", "car.svg", 125), ("city", "cityscape.svg", 200), ("unicorn", "unicorn.svg", 96)]


def sprite(name, svg, width):
    png = subprocess.run(["rsvg-convert", "-w", str(width), assets + svg], check=True, capture_output=True).stdout
    image = Image.open(io.BytesIO(png)).convert("RGBA")
    alpha = image.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    box = alpha.getbbox()
    image, alpha = image.crop(box), alpha.crop(box)
    w, h = image.size
    flat = Image.new("RGB", image.size, (0, 0, 0))
    flat.paste(image.convert("RGB"), mask=alpha)
    quantised = flat.quantize(colors=16, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    palette = quantised.getpalette()[: 16 * 3]
    used, runs = {}, []
    px, opaque = quantised.load(), alpha.load()
    for y in range(h):
        x = 0
        while x < w:
            if not opaque[x, y]:
                x += 1
                continue
            c = px[x, y]
            start = x
            while x < w and opaque[x, y] and px[x, y] == c:
                x += 1
            colour = used.setdefault(c, len(used))
            runs.append((y, start, x - start, colour))
    colours = [0] * len(used)
    for c, i in used.items():
        r, g, b = palette[3 * c: 3 * c + 3]
        colours[i] = 0xFF000000 | (b << 16) | (g << 8) | r   # ImGui's ABGR
    return w, h, colours, runs


with open(here + "/src/NijimonSprites.inc", "w") as f:
    f.write("// Made by tools/nijimon_sprites.py from src/DRUMS/NIJIMONBELL/upstream/assets/*.svg (Nijimon Bell, MIT;\n"
            "// the pictures' own sources are in its README); do not edit. Runs: y, x, length, colour.\n")
    for name, svg, width in sprites:
        w, h, colours, runs = sprite(name, svg, width)
        f.write("constexpr ImU32 %sColours[] = {%s};\n" % (name, ", ".join("0x%08Xu" % c for c in colours)))
        f.write("constexpr std::uint16_t %sRuns[] = {\n" % name)
        for i in range(0, len(runs), 8):
            f.write("    " + ", ".join("%d, %d, %d, %d" % r for r in runs[i:i + 8]) + ",\n")
        f.write("};\n")
        f.write("constexpr Sprite %sSprite{%d, %d, %sColours, %d, %sRuns, %d};\n" % (name, w, h, name, len(colours), name, len(runs)))
        print(name, "%dx%d" % (w, h), len(colours), "colours", len(runs), "runs")
