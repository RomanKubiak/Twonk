#!/usr/bin/env python3
"""Control-section layout preview, drawn over the touch surface (out/touch.svg).

    python gen_layout.py   -> out/layout.svg (+ out/layout.png with rsvg-convert or ImageMagick)

Proposal for the free band under the LCD and the strips: the two motorised faders horizontal
under the LCD. The encoder section under the strips is real copper now (gen_touch.py), so it
comes with touch.svg. Footprints are drawn at size so clearances can be judged; the dashed
outlines are what sits behind the panel.

Parts (sizes to confirm on the real parts before anything is milled):
  motor fader  TOP-UP MD100AM2B (100 mm, 2 x 10k + touch track, 10 V motor), ALPS RSA0N11M9 class:
               slot = travel + lever ~ 104 x 2.5 mm, knob ~ 12 x 23 mm, body ~ 128 x 12 mm behind
               (the datasheet in this folder has no drawing - measure the body, the motor overhang
               and the M3 mounting holes)
  arcade       SparkFun COM-09340 concave: 28 mm hole, 32 mm bezel, ~65 mm tall - does not fit (see README text)
"""
import os
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")

# --- the proposal (mm, panel coordinates: origin front-left, Y up) --------------------------------
FADER_TRAVEL, FADER_LEVER = 100.0, 4.0
FADER_SLOT_W = 2.5
FADER_KNOB = (12.0, 23.0)        # along the travel, across it
FADER_BODY = (128.0, 12.0)       # behind the panel
FADERS = [(80.0, 23.0), (80.0, 48.0)]     # slot centres, horizontal

PAGE, INK, NOTE, BODY = "#f4f4f4", "#c6ae63", "#d9d2bf", "#8d8578"


def Y(y):
    return -y


def text(x, y, s, size=2.4, fill=NOTE, anchor="middle", weight="normal"):
    return (f'<text x="{x:.2f}" y="{Y(y):.2f}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" '
            f'font-family="sans-serif" font-weight="{weight}">{s}</text>')


def rect(cx, cy, w, h, r=0.0, fill="none", stroke=INK, sw=0.35, dash=None):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return (f'<rect x="{cx - w / 2:.2f}" y="{Y(cy) - h / 2:.2f}" width="{w:.2f}" height="{h:.2f}" rx="{r:.2f}" '
            f'fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{d}/>')


def circle(cx, cy, d, fill="none", stroke=INK, sw=0.35, dash=None):
    ds = f' stroke-dasharray="{dash}"' if dash else ""
    return (f'<circle cx="{cx:.2f}" cy="{Y(cy):.2f}" r="{d / 2:.2f}" fill="{fill}" stroke="{stroke}" '
            f'stroke-width="{sw}"{ds}/>')


def overlay():
    el = []
    # the faders: body behind (dashed), slot, knob at mid travel
    for k, (cx, cy) in enumerate(FADERS):
        el.append(rect(cx, cy, *FADER_BODY, r=1.0, stroke=BODY, dash="1.2 0.8"))
        el.append(rect(cx, cy, FADER_TRAVEL + FADER_LEVER, FADER_SLOT_W, r=FADER_SLOT_W / 2, fill=PAGE, stroke="none"))
        el.append(rect(cx + 18, cy, *FADER_KNOB, r=2.0, fill="#2a2b30", stroke=INK, sw=0.45))
        el.append(text(cx - FADER_TRAVEL / 2 - 4, cy - 0.9, f"M{k + 1}", 2.6, INK, "end", "bold"))
    el.append(text(80.0, 61.0, "MOTOR FADERS  &#183;  100 mm, touch-sensing", 2.6, INK, weight="bold"))
    # where the arcade buttons would have to go, to scale, off the panel
    ax, ay = 26.0, -24.0
    el.append(text(ax - 16, ay + 19.5, "8 &#215; COM-09340 arcade buttons (32 mm bezel), to scale - 272 mm in a row:", 2.6, "#6d6453", "start"))
    for i in range(8):
        el.append(circle(ax + i * 34, ay, 32, stroke="#6d6453", dash="1.2 0.8"))
    return el


def main():
    with open(os.path.join(OUT, "touch.svg"), encoding="utf-8") as f:
        svg = f.read()
    # room under the panel for the arcade row
    svg = svg.replace('viewBox="-14 -185.0 335.000 199.000"', 'viewBox="-14 -185.0 335.000 250.000"', 1)
    svg = svg.replace('height="796"', 'height="1000"', 1)
    svg = svg.replace('height="199.0" fill="#f4f4f4"', 'height="250.0" fill="#f4f4f4"', 1)
    body = "\n".join(overlay())
    svg = svg.replace("</svg>", body + "\n</svg>")
    src, png = os.path.join(OUT, "layout.svg"), os.path.join(OUT, "layout.png")
    with open(src, "w", encoding="utf-8", newline="\n") as f:
        f.write(svg)
    for cmd in (["rsvg-convert", "-w", "3400", "-b", "white", "-o", png, src],
                ["convert", "-density", "160", "-background", "white", src, "-strip", png]):
        try:
            subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            print("wrote out/layout.svg, out/layout.png")
            return
        except (OSError, subprocess.CalledProcessError):
            continue
    print("wrote out/layout.svg (no SVG renderer for the PNG)")


if __name__ == "__main__":
    main()
