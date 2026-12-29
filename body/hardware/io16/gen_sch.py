#!/usr/bin/env python3
"""
gen_sch.py -- twonk 16x16 jack board, the schematic

Sixteen mono inputs and sixteen mono outputs for the two 8x8 audio boards of the mixer
(palmerr23/Teensy8x8AudioBoard Rev M). Writes the schematic, its symbol library, the project
and the parts list; gen_pcb.py makes the board from this schematic's net list.

  input   tip - 47R -+- 10u -  IDC INn+        output   IDC OUTn+ - 100u -+- 47R - tip
                    470k      IDC INn- - 10u - GND                       470k
                    GND                                  OUTn- open      GND
"""
import csv
import uuid

PROJECT = "twonk_io16"
LIB = "io16"
G = 2.54
NS = uuid.UUID("6f1c0b54-16f0-4c1e-9a16-101600000016")
_n = 0


def uid(key=None):
    """The same ids every run, so that a regenerated file only differs where the design does."""
    global _n
    _n += 1
    return str(uuid.uuid5(NS, key or f"item{_n}"))


ROOT = uid("root")
FP = {
    "R": "Resistor_SMD:R_1206_3216Metric_Pad1.30x1.75mm_HandSolder",
    "C10": "Capacitor_THT:CP_Radial_D5.0mm_P2.00mm",
    "C100": "Capacitor_THT:CP_Radial_D6.3mm_P2.50mm",
    "JACK": "Connector_Audio:Jack_6.35mm_Neutrik_NJ5FD-V_Vertical",   # also takes the mono NJ2FD-V
    "IDC": "Connector_IDC:IDC-Header_2x06_P2.54mm_Vertical",
    "TP": "TestPoint:TestPoint_THTPad_2.0x2.0mm_Drill1.0mm",
    "": "",
}

# ---- symbols: pins (number, name, x, y, angle), y up; the drawing ----------------------------
JACK = [("T", 2), ("TN", 1), ("R", 0), ("RN", -1), ("S", -2)]


def line(*pts, w=0.254):
    p = " ".join(f"(xy {x} {y})" for x, y in pts)
    return f"(polyline (pts {p}) (stroke (width {w}) (type default)) (fill (type none)))"


def rect(x1, y1, x2, y2, fill="none"):
    return f"(rectangle (start {x1} {y1}) (end {x2} {y2}) (stroke (width 0.254) (type default)) (fill (type {fill})))"


def jack(side):
    art = [rect(-5.08, 7.62, 5.08, -7.62, "background")]
    pins = []
    for name, k in JACK:
        pins.append((name, name, side * 7.62, k * G, 180 if side > 0 else 0))
    return pins, art, True


SYM = {
    "R_H": ([("1", "~", -3.81, 0, 0), ("2", "~", 3.81, 0, 180)], [rect(-2.54, 1.016, 2.54, -1.016)], False),
    "R_V": ([("1", "~", 0, 3.81, 270), ("2", "~", 0, -3.81, 90)], [rect(-1.016, 2.54, 1.016, -2.54)], False),
    # polarised: pin 1 is +, drawn on the right (C_PR) or on the left (C_PL)
    "C_PR": ([("1", "+", 3.81, 0, 180), ("2", "-", -3.81, 0, 0)],
             [rect(0.508, 1.778, 1.016, -1.778), rect(-1.016, 1.778, -0.508, -1.778, "outline"), line((-1.016, 0), (-1.27, 0)),
              line((1.016, 0), (1.27, 0)), line((1.27, 1.778), (2.286, 1.778)), line((1.778, 2.286), (1.778, 1.27))], False),
    "C_PL": ([("1", "+", -3.81, 0, 0), ("2", "-", 3.81, 0, 180)],
             [rect(-1.016, 1.778, -0.508, -1.778), rect(0.508, 1.778, 1.016, -1.778, "outline"), line((-1.016, 0), (-1.27, 0)),
              line((1.016, 0), (1.27, 0)), line((-2.286, 1.778), (-1.27, 1.778)), line((-1.778, 2.286), (-1.778, 1.27))], False),
    "JACK_R": jack(+1),
    "JACK_L": jack(-1),
    "IDC12": ([(str(p), str(p), -7.62 if p % 2 else 7.62, (2.5 - (p - 1) // 2) * G, 0 if p % 2 else 180) for p in range(1, 13)],
              [rect(-5.08, 7.62, 5.08, -7.62, "background")], True),
    "TP": ([("1", "~", 0, 2.54, 270)], ["(circle (center 0 -0.508) (radius 0.508) (stroke (width 0.254) (type default)) (fill (type none)))"], False),
    "GND": ([("1", "GND", 0, 0, 270)], [line((-1.27, -1.27), (1.27, -1.27)), line((-0.762, -1.778), (0.762, -1.778)),
                                        line((-0.254, -2.286), (0.254, -2.286)), line((0, 0), (0, -1.27))], False),
    "FLAG": ([("1", "~", 0, 0, 90)], [line((0, 0), (0, 1.27), (-1.016, 1.905), (0, 2.54), (1.016, 1.905), (0, 1.27))], False),
}
POWER = {"GND", "FLAG"}


def libsym(name, prefix=""):
    pins, art, names = SYM[name]
    power = name in POWER
    length = 0 if power else 1.27 if name[:2] in ("R_", "C_") else 2.54
    f = "(effects (font (size 1.27 1.27)))"
    hid = "(effects (font (size 1.27 1.27)) (hide yes))"
    out = [f'(symbol "{prefix}{name}"']
    if power:
        out.append("(power)")
    if power or name[:2] in ("R_", "C_", "JA") or name == "TP":
        out.append("(pin_numbers (hide yes))")
    out.append("(pin_names (offset 0.508))" if names and name != "IDC12" else "(pin_names (offset 0) (hide yes))")
    out.append(f'(exclude_from_sim no) (in_bom {"no" if power or name == "TP" else "yes"}) (on_board {"no" if power else "yes"})')
    out.append(f'(property "Reference" "{"#PWR" if power else name[0]}" (at 0 10.16 0) {hid if power else f})')
    out.append(f'(property "Value" "{name}" (at 0 -10.16 0) {f})')
    for p in ("Footprint", "Datasheet", "Description"):
        out.append(f'(property "{p}" "" (at 0 0 0) {hid})')
    out.append(f'(symbol "{name}_0_1" {" ".join(art)})')
    out.append(f'(symbol "{name}_1_1"')
    for num, pname, x, y, a in pins:
        kind = "power_in" if name == "GND" else "power_out" if name == "FLAG" else "passive"
        out.append(f'(pin {kind} line (at {x:g} {y:g} {a}) (length {length}) (name "{pname}" {f}) (number "{num}" {f}))')
    out.append(") (embedded_fonts no))")
    return "\n".join(out)


body, bom, used, at_point = [], [], set(), {}


def r(v):
    return round(v, 3)


def place(ref, sym, value, x, y, fp="", note="", refpos=None, valpos=None):
    """A part; returns where its pins are, by number."""
    used.add(sym)
    power = sym in POWER
    rx, ry = refpos or (0, -2.54)
    vx, vy = valpos or (0, 2.54)
    hide = " (hide yes)" if power else ""
    vhide = " (hide yes)" if sym in ("FLAG", "GND") else ""
    font = "(effects (font (size 1.27 1.27))"
    L = [f'(symbol (lib_id "{LIB}:{sym}") (at {r(x)} {r(y)} 0) (unit 1) (exclude_from_sim no) (in_bom {"no" if power or sym == "TP" else "yes"})'
         f' (on_board {"no" if power else "yes"}) (dnp no) (uuid "{uid("sym" + ref)}")',
         f'(property "Reference" "{ref}" (at {r(x + rx)} {r(y + ry)} 0) {font}{hide}))',
         f'(property "Value" "{value}" (at {r(x + vx)} {r(y + vy)} 0) {font}{vhide}))',
         f'(property "Footprint" "{FP[fp]}" (at {r(x)} {r(y)} 0) {font} (hide yes)))',
         f'(property "Datasheet" "" (at {r(x)} {r(y)} 0) {font} (hide yes)))',
         f'(property "Description" "{note}" (at {r(x)} {r(y)} 0) {font} (hide yes)))']
    pins = {}
    for num, _, dx, dy, _a in SYM[sym][0]:
        L.append(f'(pin "{num}" (uuid "{uid()}"))')
        p = (r(x + dx), r(y - dy))
        pins[num] = p
        if not power:
            at_point.setdefault(p, []).append(f"{ref}.{num}")
    L.append(f'(instances (project "{PROJECT}" (path "/{ROOT}" (reference "{ref}") (unit 1)))))')
    body.append("\n".join(L))
    if not power and sym != "TP":
        bom.append((ref, value, FP[fp], note))
    return pins


def wire(*pts):
    for a, b in zip(pts, pts[1:]):
        assert r(a[0]) == r(b[0]) or r(a[1]) == r(b[1]), (a, b)
        body.append(f'(wire (pts (xy {r(a[0])} {r(a[1])}) (xy {r(b[0])} {r(b[1])})) (stroke (width 0) (type default)) (uuid "{uid()}"))')


def junction(p):
    body.append(f'(junction (at {r(p[0])} {r(p[1])}) (diameter 0) (color 0 0 0 0) (uuid "{uid()}"))')


def label(net, p, left=False):
    j = "right" if left else "left"
    body.append(f'(label "{net}" (at {r(p[0])} {r(p[1])} {180 if left else 0}) (effects (font (size 1.27 1.27)) (justify {j} bottom)) (uuid "{uid()}"))')


def nc(p):
    body.append(f'(no_connect (at {r(p[0])} {r(p[1])}) (uuid "{uid()}"))')


_g = 0


def gnd(p):
    global _g
    _g += 1
    place(f"#PWR{_g:03d}", "GND", "GND", p[0], p[1])


def text(s, x, y, size=2.0, bold=False):
    b = " (bold yes)" if bold else ""
    body.append(f'(text "{s}" (exclude_from_sim no) (at {r(x)} {r(y)} 0) (effects (font (size {size} {size}){b}) (justify left)) (uuid "{uid()}"))')


# ---- an input ---------------------------------------------------------------------------------
JACK_NOTE = "Neutrik NJ2FD-V (mono). NJ5FD-V also fits"


def channel_in(n, x, y):
    j = place(f"J{n}", "JACK_R", f"IN {n}", x, y, "JACK", JACK_NOTE, (0, -9.398), (0, 9.398))
    t = j["T"]
    r1 = place(f"R{100 + n}", "R_H", "47", t[0] + 5 * G + 1.27, t[1], "R", "", (0, -2.286), (0, 2.54))
    wire(t, r1["1"])
    label(f"IN{n}_TIP", (t[0] + G, t[1]))
    node = (r1["2"][0] + G, t[1])
    r2 = place(f"R{200 + n}", "R_V", "470k", node[0], node[1] + 2.54 + 3.81, "R", "", (2.032, -1.27), (2.032, 1.27))
    body[-1] = body[-1].replace("(size 1.27 1.27)))", "(size 1.27 1.27)) (justify left))", 2)
    wire(r1["2"], node)
    wire(node, r2["1"])
    gnd(r2["2"])
    c1 = place(f"C{100 + n}", "C_PR", "10u", node[0] + 3 * G + 3.81, node[1], "C10", "16 V or more, 105 C; + to the codec", (0, -3.302), (0, 3.556))
    wire(node, c1["2"])
    junction(node)
    label(f"IN{n}_AC", node)
    end = (c1["1"][0] + G, c1["1"][1])
    wire(c1["1"], end)
    label(f"IN{n}+", end)
    # the codec's negative input: to ground for AC
    c2 = place(f"C{200 + n}", "C_PR", "10u", c1["1"][0] - 3.81, node[1] + 4 * G, "C10", "16 V or more, 105 C; + to the codec", (0, -3.302), (0, 3.556))
    end = (c2["1"][0] + G, c2["1"][1])
    wire(c2["1"], end)
    label(f"IN{n}-", end)
    corner = (c2["2"][0], c2["2"][1] + G)
    wire(c2["2"], corner)
    gnd(corner)
    # an unplugged input is grounded when the jack has a switch (NJ5FD-V); the mono one has no such pin
    col = (j["S"][0] + G, j["S"][1])
    wire(j["TN"], (col[0], j["TN"][1]), col)
    wire(j["S"], col)
    junction(col)
    wire(col, (col[0], col[1] + G))
    gnd((col[0], col[1] + G))
    nc(j["R"])
    nc(j["RN"])


def channel_out(n, x, y):
    ty = y - 2 * G
    start = (x, ty)
    c = place(f"C{300 + n}", "C_PL", "100u", x + G + 3.81, ty, "C100", "16 V or more, 105 C, at most 11 mm high; + to the codec", (0, -3.302), (0, 3.556))
    label(f"OUT{n}+", start, left=True)
    wire(start, c["1"])
    node = (c["2"][0] + 3 * G, ty)
    wire(c["2"], node)
    label(f"OUT{n}_AC", c["2"])
    r2 = place(f"R{400 + n}", "R_V", "470k", node[0], ty + 2.54 + 3.81, "R", "", (2.032, -1.27), (2.032, 1.27))
    body[-1] = body[-1].replace("(size 1.27 1.27)))", "(size 1.27 1.27)) (justify left))", 2)
    wire(node, r2["1"])
    gnd(r2["2"])
    r1 = place(f"R{300 + n}", "R_H", "47", node[0] + G + 3.81, ty, "R", "", (0, -2.286), (0, 2.54))
    wire(node, r1["1"])
    junction(node)
    j = place(f"J{100 + n}", "JACK_L", f"OUT {n}", r1["2"][0] + 4 * G + 7.62, y, "JACK", JACK_NOTE, (0, -9.398), (0, 9.398))
    wire(r1["2"], j["T"])
    label(f"OUT{n}_TIP", r1["2"])
    s = (j["S"][0], j["S"][1] + G)
    wire(j["S"], s)
    gnd(s)
    for p in ("TN", "R", "RN"):
        nc(j[p])


X0, Y0, ROW = 15 * G, 20 * G, 11 * G
text("INPUTS  (jack to audio board)", X0 - 2 * G, 12 * G, 3, True)
text("OUTPUTS  (audio board to jack)", X0 + 114 * G, 12 * G, 3, True)
for n in range(1, 17):
    col, row = (n - 1) // 8, (n - 1) % 8
    channel_in(n, X0 + col * 46 * G, Y0 + row * ROW)
    channel_out(n, X0 + (114 + col * 46) * G, Y0 + row * ROW)

# ---- the ribbon cables: the same pin numbers as on the 8x8 board, pin 1 to pin 1 ------------------
Yc = Y0 + 8 * ROW + 8 * G
text("RIBBON CABLES  (12-way IDC, one to one; 1 V+ and 2 V- of the audio board are not used)", X0 - 2 * G, Yc - 7 * G, 3, True)
for k in range(8):
    out, board, half = k >= 4, (k % 4) // 2 + 1, k % 2
    first = (k % 4) * 4 + 1
    kind = "OUT" if out else "IN"
    x = X0 + 6 * G + k * 25 * G
    p = place(f"P{k + 1}", "IDC12", f"BOARD {board} {kind} {4 * half + 1}-{4 * half + 4}", x, Yc + 3 * G, "IDC",
              f"2x6 box header, 2.54 mm; channels {first}-{first + 3}", (0, -9.398), (0, 9.398))
    nc(p["1"])
    nc(p["2"])
    for pair in range(4):
        ch = first + (3 - pair if out else pair)   # the audio board has its outputs the other way round
        label(f"{kind}{ch}+", p[str(3 + 2 * pair)], left=True)
        if out:
            nc(p[str(4 + 2 * pair)])
        else:
            label(f"{kind}{ch}-", p[str(4 + 2 * pair)])
    a, b = p["11"], p["12"]
    la, lb = (a[0] - G, a[1]), (b[0] + G, b[1])
    wire(a, la, (la[0], la[1] + G))
    gnd((la[0], la[1] + G))
    wire(b, lb, (lb[0], lb[1] + G))
    gnd((lb[0], lb[1] + G))

xt = X0 + 206 * G
tp = place("TP1", "TP", "CHASSIS", xt, Yc + 3 * G, "TP", "", (2.54, 0), (6.0, 2.54))
gp = (xt, tp["1"][1] - G)
wire(tp["1"], gp, (gp[0] + 3 * G, gp[1]), (gp[0] + 3 * G, gp[1] + G))
gnd((gp[0] + 3 * G, gp[1] + G))
place("#FLG01", "FLAG", "PWR_FLAG", gp[0], gp[1])

yn = Yc + 14 * G
for k, s in enumerate((
        "The electrolytics' + side faces the codec, whose pins sit at its bias voltage.",
        "C201-C216: the inputs run differential, so IN- goes to ground through 10u (mono_line_input.svg).",
        "OUT- stays open: grounding it would short the codec's second output (mono_line_output.svg).",
        "Too hot an input: fit R101-R116 = 10k and R201-R216 = 10k on that channel, a pad of about 8 dB.",
        "TP1: one wire to a metal panel, if it has no other ground.")):
    text(s, X0 - 2 * G, yn + k * 2 * G, 2)

clash = {k: v for k, v in at_point.items() if len(v) > 1}
assert not clash, clash

sch = [f'(kicad_sch (version 20250114) (generator "eeschema") (generator_version "9.0") (uuid "{ROOT}") (paper "A2")',
       f'(title_block (title "twonk 16x16 jack board") (date "2026-12-15") (rev "A") (comment 1 "For two Teensy8x8AudioBoard Rev M"))',
       "(lib_symbols", *[libsym(s, f"{LIB}:") for s in sorted(used)], ")", *body,
       '(sheet_instances (path "/" (page "1"))) (embedded_fonts no))']


def save(name, s):
    open(name, "w", newline="\n", encoding="utf-8").write(s)


save(f"{PROJECT}.kicad_sch", "\n".join(sch) + "\n")
save(f"{LIB}.kicad_sym", '(kicad_symbol_lib (version 20241209) (generator "kicad_symbol_editor") (generator_version "9.0")\n'
     + "\n".join(libsym(s) for s in sorted(used)) + "\n)\n")
save("sym-lib-table", f'(sym_lib_table\n\t(version 7)\n\t(lib (name "{LIB}") (type "KiCad") (uri "${{KIPRJMOD}}/{LIB}.kicad_sym") (options "") (descr ""))\n)\n')
save(f"{PROJECT}.kicad_pro", """{
  "board": {"design_settings": {"rules": {"min_clearance": 0.2, "min_track_width": 0.2, "min_via_diameter": 0.6,
    "min_through_hole_diameter": 0.3, "min_copper_edge_clearance": 0.5, "min_hole_to_hole": 0.25,
    "min_resolved_spokes": 1}}},
  "meta": {"filename": "%s.kicad_pro", "version": 3},
  "net_settings": {"classes": [{"name": "Default", "clearance": 0.25, "track_width": 0.3, "via_diameter": 0.6, "via_drill": 0.3,
    "microvia_diameter": 0.3, "microvia_drill": 0.1, "diff_pair_gap": 0.25, "diff_pair_width": 0.2, "wire_width": 6, "bus_width": 12}],
    "meta": {"version": 4}},
  "schematic": {}, "sheets": [["%s", "Root"]], "text_variables": {}
}
""" % (PROJECT, ROOT))

groups = {}
for ref, value, fp, note in bom:
    kind = "jack" if fp == FP["JACK"] else "idc" if fp == FP["IDC"] else value
    groups.setdefault((kind, fp, note if kind != "idc" else "2x6 box header, 2.54 mm, upright"), []).append(ref)
with open(f"{PROJECT}_bom.csv", "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f, lineterminator="\n")
    w.writerow(["Qty", "Value", "Footprint", "Note", "Refs"])
    for (kind, fp, note), refs in groups.items():
        value = {"jack": "6.35 mm jack, upright", "idc": "IDC 2x6"}.get(kind, kind)
        w.writerow([len(refs), value, fp, note, " ".join(refs)])
print(f"{len(bom)} parts")
