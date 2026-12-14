"""Render the Amnesia board (Eagle export) as SVG views with the rework marked on them:
traces to cut (yellow X), wires to add (green), diodes to add (magenta).
usage: rework.py <eagle_pcb.brd> <out dir>; then rsvg-convert each SVG to PNG."""
import math
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from brd import Board

b = Board(sys.argv[1])
out = sys.argv[2]

TOP, BOT = 1, 16
BG = "#0d3b22"


def near(ax, ay, bx, by, tol=0.08):
    return abs(ax - bx) < tol and abs(ay - by) < tol


# ---- find the rework geometry from the copper itself
u5 = b.elements["U5"]
p41, p42 = u5["pads"]["41"], u5["pads"]["42"]
pos5 = b.signals["+5V"]
pos12 = b.signals["+12V"]
dec5 = b.pad("M_DEC_+5", "1")
dec12 = b.pad("M_DEC_+12", "1")
decm12 = b.elements["M_DEC_-12"]["pads"]

cut1 = next(w for w in pos5["wires"] if w["layer"] == TOP and
            ((near(w["x1"], w["y1"], p41["x"], p41["y"]) and near(w["x2"], w["y2"], dec5["x"], dec5["y"])) or
             (near(w["x2"], w["y2"], p41["x"], p41["y"]) and near(w["x1"], w["y1"], dec5["x"], dec5["y"]))))
top42 = next(w for w in pos12["wires"] if w["layer"] == TOP and
             (near(w["x1"], w["y1"], p42["x"], p42["y"]) or near(w["x2"], w["y2"], p42["x"], p42["y"])))
inner = (top42["x1"], top42["y1"]) if not near(top42["x1"], top42["y1"], p42["x"], p42["y"]) else (top42["x2"], top42["y2"])
# the trace turns under the chip and runs on the top to a via (follow it one segment)
via42 = min(pos12["vias"], key=lambda v: math.hypot(v["x"] - inner[0], v["y"] - inner[1]))
link = [w for w in pos12["wires"] if w["layer"] == TOP and
        ((near(w["x1"], w["y1"], *inner) and near(w["x2"], w["y2"], via42["x"], via42["y"])) or
         (near(w["x2"], w["y2"], *inner) and near(w["x1"], w["y1"], via42["x"], via42["y"])))]
assert near(via42["x"], via42["y"], *inner) or link, "no via on pin 42's trace"
bot42 = [w for w in pos12["wires"] if w["layer"] == BOT and
         (near(w["x1"], w["y1"], via42["x"], via42["y"]) or near(w["x2"], w["y2"], via42["x"], via42["y"]))]
assert len(bot42) == 1, bot42
cut2 = bot42[0]
via5 = min(pos5["vias"], key=lambda v: math.hypot(v["x"] - dec5["x"], v["y"] - dec5["y"]))
gnd_d = b.pad("POWER_C1", "1")
gnd_a = b.pad("C4", "1")
j3 = b.elements["J3"]["pads"]
g2 = b.elements["GATE2_IN"]["pads"]
print("cut 1 (top, pin 41 -> M_DEC_+5):", cut1)
print("pin 42 top trace:", top42, "via", via42)
print("cut 2 (bottom, from the via):", cut2)
print("+5V via nearest M_DEC_+5:", via5, "distance from via42", round(math.hypot(via5["x"] - via42["x"], via5["y"] - via42["y"]), 2))
print("ground join", gnd_d["x"], gnd_d["y"], "->", gnd_a["x"], gnd_a["y"], round(math.hypot(gnd_a["x"] - gnd_d["x"], gnd_a["y"] - gnd_d["y"]), 1), "mm")
for n in ("1", "2", "3", "4", "5"):
    print("J3", n, round(j3[n]["x"], 2), round(j3[n]["y"], 2), b.pad_net.get(("J3", n)))
for n in g2:
    print("GATE2_IN", n, b.pad_net.get(("GATE2_IN", n)))


def mid(w, t=0.5):
    return w["x1"] + (w["x2"] - w["x1"]) * t, w["y1"] + (w["y2"] - w["y1"]) * t


# ---- drawing
class View:
    def __init__(self, x0, y0, x1, y1, scale, front, title):
        self.x0, self.y0, self.x1, self.y1 = x0, y0, x1, y1
        self.s = scale
        self.front = front          # the layer seen from this side: TOP from above, BOT from below (mirrored)
        self.w = (x1 - x0) * scale
        self.h = (y1 - y0) * scale
        self.items = []
        self.title = title

    def p(self, x, y):
        X = (x - self.x0) * self.s
        if self.front == BOT:
            X = self.w - X          # seen from below: left and right swap
        return X, (self.y1 - y) * self.s

    def add(self, s):
        self.items.append(s)

    def line(self, x1, y1, x2, y2, colour, width_mm=None, width_px=None, extra=""):
        a, c = self.p(x1, y1), self.p(x2, y2)
        w = width_px if width_px is not None else max(0.6, width_mm * self.s)
        self.add(f'<line x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{c[0]:.1f}" y2="{c[1]:.1f}" stroke="{colour}" stroke-width="{w:.2f}" stroke-linecap="round" {extra}/>')

    def circle(self, x, y, r_mm, fill, stroke="none", sw=1, r_px=None):
        c = self.p(x, y)
        r = r_px if r_px is not None else r_mm * self.s
        self.add(f'<circle cx="{c[0]:.1f}" cy="{c[1]:.1f}" r="{r:.2f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')

    def rect(self, x, y, dx, dy, deg, fill, stroke="none", sw=1):
        c = self.p(x, y)
        w, h = dx * self.s, dy * self.s
        d = -deg if self.front == TOP else deg
        self.add(f'<rect x="{-w / 2:.2f}" y="{-h / 2:.2f}" width="{w:.2f}" height="{h:.2f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" '
                 f'transform="translate({c[0]:.1f},{c[1]:.1f}) rotate({d:.1f})"/>')

    def text(self, x, y, t, size, colour, anchor="middle", dx=0, dy=0, weight="normal"):
        c = self.p(x, y)
        t = t.replace("&", "&amp;").replace("<", "&lt;")
        self.add(f'<text x="{c[0] + dx:.1f}" y="{c[1] + dy:.1f}" font-family="DejaVu Sans, sans-serif" font-size="{size}" fill="{colour}" '
                 f'text-anchor="{anchor}" font-weight="{weight}" paint-order="stroke" stroke="{BG}" stroke-width="3">{t}</text>')

    def svg(self, legend):
        lh = 22 * len(legend) + 40
        body = "\n".join(self.items)
        leg = []
        y = self.h + 28
        leg.append(f'<text x="12" y="{y}" font-family="DejaVu Sans, sans-serif" font-size="17" fill="#ffffff" font-weight="bold">{self.title}</text>')
        for colour, label in legend:
            y += 22
            leg.append(f'<rect x="12" y="{y - 12}" width="22" height="10" fill="{colour}"/>'
                       f'<text x="42" y="{y - 2}" font-family="DejaVu Sans, sans-serif" font-size="14" fill="#e8e8e8">{label}</text>')
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w:.0f}" height="{self.h + lh:.0f}">'
                f'<rect width="100%" height="100%" fill="{BG}"/>\n{body}\n' + "\n".join(leg) + "</svg>")


def draw_board(v, label_parts=(), pad_labels=()):
    front, back = v.front, (BOT if v.front == TOP else TOP)
    col = {TOP: "#d0453f", BOT: "#3f7fd8"}
    # pours, back copper, front copper
    for s in b.signals.values():
        for poly in s["polys"]:
            pts = " ".join(f"{v.p(x, y)[0]:.1f},{v.p(x, y)[1]:.1f}" for x, y in poly["pts"])
            v.add(f'<polygon points="{pts}" fill="{col[poly["layer"]]}" fill-opacity="{0.10 if poly["layer"] == front else 0.05}" stroke="none"/>')
    for layer, op in ((back, 0.35), (front, 0.95)):
        for s in b.signals.values():
            for w in s["wires"]:
                if w["layer"] == layer:
                    v.line(w["x1"], w["y1"], w["x2"], w["y2"], col[layer], w["w"], extra=f'stroke-opacity="{op}"')
    # silkscreen of the side seen
    silk = 21 if front == TOP else 22
    for e in b.elements.values():
        for (x1, y1, x2, y2, layer) in e["outline"]:
            if layer == silk:
                v.line(x1, y1, x2, y2, "#e6e6d8", width_px=1.0, extra='stroke-opacity="0.55"')
    # pads and vias
    for e in b.elements.values():
        for name, p in e["pads"].items():
            if not p["smd"]:
                v.circle(p["x"], p["y"], p["dx"] / 2, "#c9a227")
                v.circle(p["x"], p["y"], p["dx"] / 5, BG)
            elif p["layer"] == front:
                v.rect(p["x"], p["y"], p["dx"], p["dy"], p["deg"], "#c9a227")
            else:
                v.rect(p["x"], p["y"], p["dx"], p["dy"], p["deg"], "#c9a227", )
                v.items[-1] = v.items[-1].replace('fill="#c9a227"', 'fill="#c9a227" fill-opacity="0.18"')
    for s in b.signals.values():
        for via in s["vias"]:
            v.circle(via["x"], via["y"], via["d"] / 2, "#b9b9b9")
            v.circle(via["x"], via["y"], via["drill"] / 2, BG)
    for x1, y1, x2, y2 in b.outline:
        v.line(x1, y1, x2, y2, "#f0f0f0", width_px=2)
    for name in label_parts:
        e = b.elements[name]
        v.text(e["x"], e["y"], name, 13 if v.s < 10 else 15, "#ffffff", weight="bold")
    for (el, pad, text, dx, dy) in pad_labels:
        p = b.pad(el, pad)
        v.text(p["x"], p["y"], text, 13, "#fff4a8", dx=dx, dy=dy)


def label_at(v, at, text, colour, size=16):
    v.text(at[0], at[1], text, size, colour, anchor="start", weight="bold")


def body(v, e, half=8.76):
    pts = [(e["x"] - half, e["y"] - half), (e["x"] + half, e["y"] - half), (e["x"] + half, e["y"] + half), (e["x"] - half, e["y"] + half)]
    for i in range(4):
        a, c = pts[i], pts[(i + 1) % 4]
        v.line(a[0], a[1], c[0], c[1], "#ffffff", width_px=2, extra='stroke-dasharray="6,6" stroke-opacity="0.6"')
    v.text(e["x"], e["y"] - 2, "U5 (AD75019) body", 18, "#ffffff")


def cut(v, x, y, label, dx=14, dy=-10, at=None):
    r = 9
    c = v.p(x, y)
    for a, bb in (((-r, -r), (r, r)), ((-r, r), (r, -r))):
        v.add(f'<line x1="{c[0] + a[0]:.1f}" y1="{c[1] + a[1]:.1f}" x2="{c[0] + bb[0]:.1f}" y2="{c[1] + bb[1]:.1f}" stroke="#ffe600" stroke-width="5" stroke-linecap="round"/>')
    if at: label_at(v, at, label, "#ffe600")
    else: v.text(x, y, label, 16, "#ffe600", anchor="start", dx=dx, dy=dy, weight="bold")


def wire(v, a, c, label, dx=0, dy=-12, at=None):
    v.line(a[0], a[1], c[0], c[1], "#3dff6e", width_px=5, extra='stroke-dasharray="10,6"')
    v.circle(a[0], a[1], 0, "#3dff6e", r_px=6)
    v.circle(c[0], c[1], 0, "#3dff6e", r_px=6)
    if at: label_at(v, at, label, "#3dff6e")
    else: v.text((a[0] + c[0]) / 2, (a[1] + c[1]) / 2, label, 16, "#3dff6e", dx=dx, dy=dy, weight="bold")


def diode(v, anode, cathode, label, dx=0, dy=-14, at=None):
    v.line(anode[0], anode[1], cathode[0], cathode[1], "#ff4fd8", width_px=4)
    a, c = v.p(*anode), v.p(*cathode)
    mx, my = (a[0] + c[0]) / 2, (a[1] + c[1]) / 2
    ang = math.degrees(math.atan2(c[1] - a[1], c[0] - a[0]))
    v.add(f'<g transform="translate({mx:.1f},{my:.1f}) rotate({ang:.1f})"><polygon points="-9,-9 -9,9 7,0" fill="#ff4fd8"/>'
          f'<line x1="8" y1="-10" x2="8" y2="10" stroke="#ff4fd8" stroke-width="4"/></g>')
    if at: label_at(v, at, label, "#ff4fd8", 15)
    else: v.text((anode[0] + cathode[0]) / 2, (anode[1] + cathode[1]) / 2, label, 15, "#ff4fd8", dx=dx, dy=dy, weight="bold")


def mark(v, x, y, label, colour="#ffe600", dx=14, dy=-12):
    v.circle(x, y, 0, "none", stroke=colour, sw=3, r_px=14)
    v.text(x, y, label, 16, colour, anchor="start", dx=dx, dy=dy, weight="bold")


views = {}

# 1. the whole board from above, the places to work on circled
xs = [c for w in b.outline for c in (w[0], w[2])]
ys = [c for w in b.outline for c in (w[1], w[3])]
ov = View(min(xs) - 3, min(ys) - 3, max(xs) + 3, max(ys) + 3, 4.2, TOP, "Amnesia v3 - top, the rework places")
draw_board(ov, label_parts=("U5", "PICO", "J2", "J3", "POWER_C1", "C4"))
for (x, y, r, label, where) in ((u5["x"], u5["y"] + 9, 16, "A: U5 supplies (pins 41, 42) + diodes", "above"),
                                ((gnd_d["x"] + gnd_a["x"]) / 2, (gnd_d["y"] + gnd_a["y"]) / 2, 14, "B: ground join", "below"),
                                (b.elements["J3"]["x"], b.elements["J3"]["y"], 10, "C: J3 DC/DC ground", "above-left"),
                                (b.elements["GATE2_IN"]["x"], b.elements["GATE2_IN"]["y"], 6, "D: GATE2", "above")):
    c = ov.p(x, y)
    ov.add(f'<circle cx="{c[0]:.1f}" cy="{c[1]:.1f}" r="{r * ov.s:.1f}" fill="none" stroke="#ffe600" stroke-width="4"/>')
    if where == "above":
        ov.text(x, y + r, label, 17, "#ffe600", dy=-8, weight="bold")
    elif where == "below":
        ov.text(x, y - r, label, 17, "#ffe600", dy=22, weight="bold")
    else:
        ov.text(x - r, y + r, label, 17, "#ffe600", anchor="start", dy=-8, weight="bold")
views["overview"] = (ov, [("#d0453f", "top copper"), ("#3f7fd8", "bottom copper (through the board)"), ("#c9a227", "pads"),
                          ("#ffe600", "rework places A-D (close-ups in the other images)")])

# 2. U5 from above: pin 41
t = View(u5["x"] - 11, u5["y"] - 3, u5["x"] + 21, u5["y"] + 20, 40, TOP, "A1: U5 top side - pin 41 to +12 V, protection diodes")
draw_board(t, pad_labels=(("U5", "41", "41", 0, 62), ("U5", "42", "42", 0, 62), ("U5", "43", "43", 0, 62), ("U5", "1", "pin 1", 0, 62),
                          ("U5", "4", "4", 0, 62)))
body(t, u5)
for n in ("M_DEC_+5", "M_DEC_+12", "M_DEC_-12"):
    e = b.elements[n]
    t.text(e["x"], e["y"] + 3.2, n.replace("M_DEC_", "C "), 15, "#ffffff", weight="bold")
cx, cy = mid(cut1)
cut(t, cx, cy, "CUT 1 (top): the trace pin 41 - C +5", at=(7.0, 10.0))
wire(t, (p41["x"], p41["y"]), (dec12["x"], dec12["y"]), "WIRE 1: pin 41 -> C +12's chip-side pad", at=(7.0, 8.9))
diode(t, (dec5["x"] + 0.0, dec5["y"] + 0.9), (dec12["x"] + 0.0, dec12["y"] + 0.9), "D1: anode on C +5, cathode on C +12 (chip-side pads)",
      at=(-10.5, 18.9))
dm = decm12
diode(t, (dm["1"]["x"] - 1.4, dm["1"]["y"]), (dm["2"]["x"] - 1.4, dm["2"]["y"]), "D2: across C -12, anode on -12 V, cathode on GND",
      at=(-10.5, 17.9))
views["u5_top"] = (t, [("#ffe600", "cut the trace here"), ("#3dff6e", "add a wire"), ("#ff4fd8", "add a Schottky (BAT54 / 1N5817), bar = cathode"),
                       ("#d0453f", "top copper"), ("#3f7fd8", "bottom copper")])

# 3. U5 from below (mirrored): pin 42
bt = View(u5["x"] - 11, u5["y"] - 3, u5["x"] + 21, u5["y"] + 20, 40, BOT, "A2: U5 bottom side (seen from below, mirrored) - pin 42 to +5 V")
draw_board(bt)
body(bt, u5)
cx, cy = mid(cut2, 0.5 if math.hypot(cut2["x2"] - cut2["x1"], cut2["y2"] - cut2["y1"]) < 3 else
             (1.2 / math.hypot(cut2["x2"] - cut2["x1"], cut2["y2"] - cut2["y1"]) if near(cut2["x1"], cut2["y1"], via42["x"], via42["y"]) else
              1 - 1.2 / math.hypot(cut2["x2"] - cut2["x1"], cut2["y2"] - cut2["y1"])))
cut(bt, cx, cy, "CUT 2 (bottom): the trace leaving pin 42's via", at=(13.5, 3.2))
mark(bt, via42["x"], via42["y"], "pin 42's via", colour="#ffffff", dx=-20, dy=-22)
wire(bt, (via42["x"], via42["y"]), (via5["x"], via5["y"]), "WIRE 2: pin 42's via -> the +5 V via", at=(13.5, 17.5))
mark(bt, via5["x"], via5["y"], "+5 V via", colour="#3dff6e", dx=16, dy=-14)
views["u5_bottom"] = (bt, [("#ffe600", "cut the trace here"), ("#3dff6e", "add a wire"), ("#3f7fd8", "bottom copper (seen side)"),
                           ("#d0453f", "top copper (through the board)")])

# 4. the power entry: ground join, J3
x0 = min(gnd_d["x"], gnd_a["x"], b.elements["J3"]["x"]) - 8
x1 = max(gnd_d["x"], gnd_a["x"]) + 10
pw = View(x0, min(gnd_d["y"], gnd_a["y"], j3["1"]["y"], j3["5"]["y"]) - 10, x1, max(gnd_d["y"], gnd_a["y"]) + 8, 11, TOP,
          "B, C: power entry - join the grounds, J3's ground")
draw_board(pw, label_parts=("POWER_C1", "C4", "J3"))
wire(pw, (gnd_d["x"], gnd_d["y"]), (gnd_a["x"], gnd_a["y"]), "WIRE 3: POWER_C1 GND (digital) -> C4 pin 1 (analog)",
     at=(x0 + 1, max(gnd_d["y"], gnd_a["y"]) + 6))
mark(pw, gnd_a["x"], gnd_a["y"], "C4 pin 1", colour="#3dff6e", dx=-90, dy=-14)
for n in ("2", "4"):
    mark(pw, j3[n]["x"], j3[n]["y"], f"J3 pin {n}: to GND (check the module)", dx=18, dy=6)
views["power"] = (pw, [("#3dff6e", "add a wire (one star point)"), ("#ffe600", "J3 pins 2 and 4: only joined to each other")])

for name, (v, legend) in views.items():
    open(f"{out}/{name}.svg", "w", encoding="utf-8").write(v.svg(legend))
print("views:", ", ".join(views))
