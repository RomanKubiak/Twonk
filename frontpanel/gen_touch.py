#!/usr/bin/env python3
"""Capacitive touch surface for the groovecan FR4 front panel -- layout preview.

    python gen_touch.py   -> out/touch.svg, out/touch_art.svg, out/touch_map.txt,
                             out/touch_drill.nc [, out/touch.png]

The panel is 1.6 mm single-sided FR4, copper on the FRONT (user) face. The front face is sprayed
with black enamel, a laser ablates the paint everywhere the copper has to go, and the board is then
etched. So after etching:

    black  = paint on copper  -> conductor, and the visible graphic of the panel
    yellow = bare FR4         -> everything the laser cleared

The finger touches the painted copper directly, which is why a 1.6 mm panel works as a touch
surface without any dielectric overlay.

Layout (left to right): the 5" LCD lives in the left third (see gen_panel.py), the right two thirds
carry 16 channel strips in two groups of 8 -- a 16 step sequencer with two banks of eight, laid out
like the ARP 1601/1621: the banks sit high on the panel with the control section below them. Per
strip, top to bottom:

    hexagon touch button  ->  vertical touch slider

The whole panel follows the hexagonal design language of the RPi3B software (core/Widgets: a
pointy-top hexagon per step, a bottom-filled hexagon per slider). So the button is a pointy-top
hexagon pad, and the slider's light bar is a thin DASHED ZIG-ZAG slot -- a Z running the length of
the slider, milled with a fine tool -- instead of a few big windows. A 5 mm wide WS2812B-2020 strip
(160 LED/m) glued to the BACK of the panel shines through the slot, so each LED lights a run of the
zig-zag rather than a hard-edged window: a cleaner bargraph and dead on theme.

    black copper electrodes on the FRONT  |  2020 LED strip on the BACK  |  zig-zag lets the light out

NOTHING on the copper is powered. The front face carries only 48 electrodes and the four landing
headers -- no rails, no chain, no LED header, no decoupling.

The slider is a two-electrode wedge pair, one either side of the sieve lane: electrode A is wide at
the bottom and narrow at the top, electrode B is the complement, and A + B is constant with height.
Finger position = B / (A + B); finger pressure/area drops out of the ratio. Both wedges are tapped
at the bottom, so all three signals of a strip (A, B, button) leave downwards and fan into one
landing per four strips.

    4 strips = 4*2 slider electrodes + 4 buttons = 12 electrodes = exactly one MPR121,
    4 MPR121 on one I2C bus at 0x5A/0x5B/0x5C/0x5D = 48 electrodes = 16 strips.

The twelve signals of each MPR121 fan 90/45-degree into ONE compact 1x14, 1.27 mm landing header
(12 electrodes + a ground at each end). The MPR121 module is NOT on the copper face: the header is a
set of 1.27 mm mount holes, the board is soldered to those holes on the front, and a ribbon passes
under the FR4 to the module on the back. Single row, because the panel is single-sided (F.Cu only):
a two-row 1.27 mm field cannot be reached on one layer without jumpers.

Everything is on one layer, so nothing crosses: strip signals only ever go down, as vertical and 45
runs. Coordinates are mm, origin front-left of the panel, Y up, same as gen_panel.py.
"""
import math
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_panel as gp

# --- strip grid --------------------------------------------------------------------------------
GROUPS = 2
COLS = 8                 # strips per group
PITCH = 9.0              # strip pitch
GROUP_GAP = 7.0          # extra gap between the two groups
ZONE_X0 = 136.9          # left edge of strip 1, just right of the LCD cutout

# --- one strip, offsets from the strip's left edge ----------------------------------------------
SLIDER_X = 0.40          # left edge of the slider electrode pair
SLIDER_W = 7.20          # total width of the pair
SLIDER_H = 48.00         # length of the wedges
CHANNEL_X = 8.45         # the button's trace runs down here, between two sliders
WEDGE_NARROW = 0.25      # narrow end of a wedge as a fraction of its wide end
BTN_R_HEX = 3.20         # pointy-top hexagon button radius
BTN_Y0, BTN_Y1 = 143.5, 152.5   # kept for the map / vertical budget; hex is centred between them

# --- zig-zag light slot -------------------------------------------------------------------------
# No LED touches the copper. A 5 mm wide WS2812B-2020 strip at 160 LED/m is glued to the BACK of the
# panel behind each strip; its light escapes through a thin DASHED ZIG-ZAG slot milled through the
# FR4 with a fine tool -- a Z that runs the length of the slider. The slot sits in a lane down the
# middle of the slider, so the two wedge electrodes sit either side of it; the dash bridges keep the
# panel rigid. A short Z sits under each button LED.
BAND_W = 3.20            # width of the cleared lane the zig-zag runs down
ZIG_AMP = 1.15           # half-width of the zig-zag swing (slot stays inside the lane)
ZIG_V = 3.20             # vertical drop per half period of the zig-zag
DASH_LEN = 1.50          # milled dash length along the slot
DASH_GAP = 1.00          # bridge left between dashes
SIEVE_EDGE = 0.45        # keep the slot this far inside the band ends
LED_PITCH = 6.25         # 160 LED/m strip pitch, for the map's cut list
LED_N = 8               # lit LEDs down the slider bargraph
LED_SKIP = 1            # dark LED between the top of the slider and the button LED
LIGHT_CLEAR = 0.60       # copper pull-back from the milled lane

# the slider light lane and the button LED sit on one LED grid, counted down from the button so an
# LED lands dead centre of the button pad, and the slider is then centred on its own windows.
BTN_CY = (BTN_Y0 + BTN_Y1) / 2
SIEVE_Y_BOT = BTN_CY - (LED_SKIP + LED_N) * LED_PITCH + LED_PITCH / 2   # bottom of the sieve lane
SIEVE_Y_TOP = SIEVE_Y_BOT + (LED_N - 1) * LED_PITCH                     # top of the sieve lane
SLIDER_Y0 = (SIEVE_Y_BOT + SIEVE_Y_TOP) / 2 - SLIDER_H / 2
SLIDER_Y1 = SLIDER_Y0 + SLIDER_H

# --- fan-out and the MPR121 landing header ------------------------------------------------------
TRACE_W = 0.40
HDR_Y = 79.0             # tucked right under the slider ends, to free the whole lower panel
HDR_APPROACH = 2.0       # the 45 finishes this far above the pads; the last hop in is vertical
HDR_PITCH = 1.27         # compact 1.27 mm landing
HDR_DRILL, HDR_PAD = 0.70, 1.00   # 0.15 mm ring; adjacent pads 0.27 mm apart (a 1.27 mm header)
STRIPS_PER_MPR = 4
MPR_ADDR = ["0x5A", "0x5B", "0x5C", "0x5D"]
CTRL_ZONE = (138.0, 4.0, 290.0, 77.0)   # the encoder section, under the strips

# --- encoder section: 2 x 8 SMD encoders with push switch, a WS2812B 5050 beside each ------------
# The encoders sit on the FRONT face (a vertical SMD part's shaft points away from the face it is
# soldered to), their bodies under the knobs. Pads on the copper face, the paint lasered off them
# after the etch, tinned. The footprint below is the BNS "EC12 24 imp. + switch, SMD vertical"
# (12.7 x 13.4 mm body, pads on 2.54 mm) as far as it is known - MEASURE THE PART and correct the
# ENC_* values before the panel is cut: A, C, B in a row on one side, the two switch pins on the
# other, a mounting tab each side (soldered, tied to GND, for strength; epoxy under the body too).
ENC_COLS = 8
ENC_PITCH = 18.0
ENC_X0 = 149.0                  # centre of column 1
ENC_ROW_Y = (56.0, 22.0)        # upper row, lower row (the lower row is turned 180 degrees)
ENC_BODY = (12.7, 13.4)         # w, h
ENC_PIN_PITCH = 2.54
ENC_PAD_Y = 7.2                 # pad row centre from the body centre
ENC_PAD = (1.5, 2.5)            # w, h of a terminal pad
ENC_TAB_X = 6.95                # mounting tab pad centre from the body centre
ENC_TAB = (2.0, 3.5)
ENC_SIDE_GAP = 9.0              # the switch signal runs down the gap to the right of the body, here
ENC_KNOB_D = 15.0               # preview only
# WS2812B 5050: pins 1 VDD, 2 DOUT, 3 VSS, 4 DIN counter-clockwise from the marked corner (top left)
LED_DY = 11.7                   # LED centre from its encoder's centre, outward
LED_PADS = {"VDD": (-2.45, 1.65), "DOUT": (-2.45, -1.65), "VSS": (2.45, -1.65), "DIN": (2.45, 1.65)}
LED_PAD = (1.6, 1.0)
LED_RAIL_DY = 3.6               # the 5 V rail, outward of the LED row
RAIL_W = 1.0
ENC_TRACK_W = 0.40
LANE_PITCH = 0.95               # horizontal lanes in the channel between the rows
LANE_FIRST = 2.4                # first lane from the connector row
ENC_HDR_PITCH = 2.54
ENC_HDR_PAD, ENC_HDR_DRILL = 1.8, 1.0
ENC_GROUP = 4                   # encoder columns per connector (both rows: 8 encoders, 24 signals)
LED_HDR_X = 139.0
RISER_L = 136.0                 # 5 V up the left end to the upper rail
RISER_R_DX = 11.5               # LED data up the right end, from the last column

# --- second-tool work: the slot and the landing holes are too small for the 2 mm panel mill -------
THIN_BIT = 0.50          # fine end mill that cuts the zig-zag slot; panel mill is gp.TOOL_D = 2 mm
HDR_BIT = 0.70           # 1.27 mm landing holes
DRILL_RPM = 1000
THIN_FEED = 140          # mm/min along the slot
THIN_PLUNGE = 35         # mm/min, slow for the fine bit
DRILL_PLUNGE = 50        # mm/min for the landing holes
DRILL_PECK = 0.6         # retract height between pecks

# --- copper rules -------------------------------------------------------------------------------
CLEAR = 0.50             # ground pour pull-back from power, data and pads
ELE_CLEAR = 1.20         # ... and from anything carrying a touch signal, where stray C costs us
EDGE_CLEAR = 1.0         # copper to board edge
MIN_GAP = 0.25           # hard minimum between two different nets; laser-mask + etch holds this
                         # easily, and a 1.27 mm header's pads sit 0.27 mm apart by construction
EDGE_NET = "<board edge>"
LIGHT_NET = "<light window>"
TOUCH_ROLES = {"slider_a", "slider_b", "button", "sig"}

FR4, COPPER, PAGE = "#c6ae63", "#15161a", "#f4f4f4"
OUT = gp.OUT


# --- copper items -------------------------------------------------------------------------------
def poly(pts, net, role):
    return {"t": "poly", "pts": pts, "net": net, "role": role}


def track(pts, net, role, w=TRACE_W):
    return {"t": "track", "pts": pts, "w": w, "net": net, "role": role}


def pad(cx, cy, w, h, net, role, drill=0.0, ref=""):
    return {"t": "pad", "c": (cx, cy), "w": w, "h": h, "net": net, "role": role,
            "drill": drill, "ref": ref}


def strips():
    """(index, left edge x) of the 16 strips, left to right."""
    for g in range(GROUPS):
        for i in range(COLS):
            yield g * COLS + i, ZONE_X0 + g * (COLS * PITCH + GROUP_GAP) + i * PITCH


def hex_points(cx, cy, r):
    """Six corners of a pointy-top hexagon, same convention as core/Widgets/Common.cpp."""
    return [(cx + r * math.cos((i + 0.5) * math.pi / 3.0),
             cy + r * math.sin((i + 0.5) * math.pi / 3.0)) for i in range(6)] \
        + [(cx + r * math.cos(0.5 * math.pi / 3.0), cy + r * math.sin(0.5 * math.pi / 3.0))]


def wedge_geom(x0):
    """(left edge, right edge, widest wedge, narrowest wedge) for the strip starting at x0."""
    sx0 = x0 + SLIDER_X
    sx1 = sx0 + SLIDER_W
    wide = SLIDER_W / 2 - (BAND_W / 2 + LIGHT_CLEAR)
    return sx0, sx1, wide, WEDGE_NARROW * wide


def wedges(x0):
    """The two slider electrodes of the strip whose left edge is x0, A first (wide at the bottom)."""
    sx0, sx1, wide, narrow = wedge_geom(x0)
    y0, y1 = SLIDER_Y0, SLIDER_Y1
    a = [(sx0, y0), (sx0 + wide, y0), (sx0 + narrow, y1), (sx0, y1), (sx0, y0)]
    b = [(sx1 - narrow, y0), (sx1, y0), (sx1, y1), (sx1 - wide, y1), (sx1 - narrow, y0)]
    return a, b


def zigzag(cx, y0, y1, amp, v):
    """Vertices of a zig-zag that swings cx +/- amp as it drops from y1 down to y0, v per half period."""
    n = max(2, int(round((y1 - y0) / v)))
    return [(cx + (amp if i % 2 else -amp), y1 - (y1 - y0) * i / n) for i in range(n + 1)]


def dash_edges(pts, dash=DASH_LEN, gap=DASH_GAP):
    """Break a polyline into straight dash segments, each at most `dash` long, `gap` between them.
    Dashing per edge keeps every dash a straight slot (no bend at a vertex), which the fine tool likes."""
    segs = []
    for a, b in zip(pts, pts[1:]):
        L = math.dist(a, b)
        if L < 1e-6:
            continue
        ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        s = 0.0
        while s < L - 1e-6:
            e = min(s + dash, L)
            segs.append(((a[0] + ux * s, a[1] + uy * s), (a[0] + ux * e, a[1] + uy * e)))
            s = e + gap
    return segs


def slider_slot(x0):
    """The dashed zig-zag light slot of the strip starting at x0: the slider Z, then a short Z under
    the button LED."""
    cx = x0 + SLIDER_X + SLIDER_W / 2
    segs = dash_edges(zigzag(cx, SLIDER_Y0 + 1.0, SLIDER_Y1 - 1.0, ZIG_AMP, ZIG_V))
    segs += dash_edges(zigzag(cx, BTN_CY - 2.0, BTN_CY + 2.0, ZIG_AMP * 0.9, 2.0))
    return segs


def light_keepouts(x0):
    """What the copper is pulled back from: the slot lane runs between the two wedge electrodes, so
    copper is cleared off the whole lane (not just the slot) to leave no floating sliver that would
    couple A to B. The button Z sits inside ONE electrode, so it just cuts through the pad copper."""
    cx = x0 + SLIDER_X + SLIDER_W / 2
    h = SLIDER_Y1 - SLIDER_Y0
    return [gp.Shape("slot lane", cx, (SLIDER_Y0 + SLIDER_Y1) / 2, BAND_W, h, BAND_W / 2)]


def all_slots():
    return [s for _, x0 in strips() for s in slider_slot(x0)]


def all_keepouts():
    return [k for _, x0 in strips() for k in light_keepouts(x0)]


def gp_hdr_pins():
    return 3 * STRIPS_PER_MPR + 2     # 12 electrodes + a ground pin at each end


def header_x(sources):
    """Pad x of a 1x14 landing centred on the 12 signals that fan into it."""
    c = (min(sources) + max(sources)) / 2
    return [c + (k - (gp_hdr_pins() - 1) / 2) * HDR_PITCH for k in range(gp_hdr_pins())]


def fan(sx, sy, px):
    """A 90/45 run from source (sx, sy) down to pad (px, HDR_Y): vertical, one 45 segment, then a
    short vertical hop into the pad. All right-movers share slope -1 and all left-movers slope +1
    (parallel, never crossing), and the final hop keeps the crowded near-pad zone vertical-only so
    neighbours stay 1.27 mm apart. The sources (spread wide) funnel into the compact landing."""
    h = px - sx
    ytop = HDR_Y + HDR_APPROACH
    if abs(h) < 1e-6:
        return [(sx, sy), (sx, HDR_Y)]
    return [(sx, sy), (sx, ytop + abs(h)), (px, ytop), (px, HDR_Y)]


def build():
    """All copper on F.Cu, plus the reference designators to print."""
    cu, nets = [], []
    cols = list(strips())

    for n, x0 in cols:
        a, b = wedges(x0)
        cu.append(poly(a, f"ELE_A{n + 1}", "slider_a"))
        cu.append(poly(b, f"ELE_B{n + 1}", "slider_b"))
        cx = x0 + SLIDER_X + SLIDER_W / 2
        cu.append(poly(hex_points(cx, BTN_CY, BTN_R_HEX), f"ELE_S{n + 1}", "button"))

    # --- strip signals: straight down, then one 45 into the landing -----------------------------
    for m in range(len(cols) // STRIPS_PER_MPR):
        group = cols[m * STRIPS_PER_MPR:(m + 1) * STRIPS_PER_MPR]
        sigs = []           # (source x, source y, net, head) in increasing x -> ELE0..ELE11
        for n, x0 in group:
            sx0, sx1, wide, narrow = wedge_geom(x0)
            cx = x0 + SLIDER_X + SLIDER_W / 2
            sigs.append((sx0 + wide / 2, SLIDER_Y0, f"ELE_A{n + 1}", []))
            sigs.append((sx1 - narrow / 2, SLIDER_Y0, f"ELE_B{n + 1}", []))
            # button: 45 out of the hexagon's lower vertex into the channel lane, then down
            bx = x0 + CHANNEL_X
            sigs.append((bx, BTN_CY - BTN_R_HEX - 2.2,
                         f"ELE_S{n + 1}", [(cx, BTN_CY - BTN_R_HEX),
                                           (cx + math.copysign(2.2, bx - cx), BTN_CY - BTN_R_HEX - 2.2)]))
        sigs.sort(key=lambda s: s[0])
        px = header_x([s[0] for s in sigs])
        for k, (sx, sy, net, head) in enumerate(sigs):
            cu.append(track(head + fan(sx, sy, px[k + 1]), net, "sig"))
        for k in range(gp_hdr_pins()):
            net = sigs[k - 1][2] if 0 < k <= len(sigs) else "GND"
            cu.append(pad(px[k], HDR_Y, HDR_PAD, HDR_PAD, net, "hdr", HDR_DRILL, f"J{m + 1}.{k + 1}"))
        nets.append((m, px, [s[2] for s in sigs]))

    enc_cu, conns, order = build_encoders()
    cu += enc_cu
    ENC_INFO.update(conns=conns, order=order)
    return cu, nets


ENC_INFO = {}


def enc_x(i):
    return ENC_X0 + i * ENC_PITCH


def enc_pads(cx, cy, flip):
    """(name, x, y) of an encoder's pads; flip = turned 180 degrees (the lower row)."""
    f = -1.0 if flip else 1.0
    pp, py = ENC_PIN_PITCH, ENC_PAD_Y
    return [("A", cx - f * pp, cy - f * py), ("C", cx, cy - f * py), ("B", cx + f * pp, cy - f * py),
            ("SW", cx + pp, cy + f * py), ("SWG", cx - pp, cy + f * py),
            ("TABL", cx - ENC_TAB_X, cy), ("TABR", cx + ENC_TAB_X, cy)]


def led_pads(cx, cy, flip):
    f = -1.0 if flip else 1.0
    return {k: (cx + f * dx, cy + f * dy) for k, (dx, dy) in LED_PADS.items()}


def build_encoders():
    """The encoder section: pads, the channel routing into two 1x26 connectors, the LED chain and
    its 5 V rails. Returns (copper, connector map, LED order)."""
    cu, conns = [], []
    yA, yB = ENC_ROW_Y
    yH = (yA + yB) / 2                       # the connector row, mid channel
    for row, (cy, flip) in enumerate(((yA, False), (yB, True))):
        for i in range(ENC_COLS):
            n = row * ENC_COLS + i + 1
            for name, x, y in enc_pads(enc_x(i), cy, flip):
                tab = name.startswith("TAB")
                net = "GND" if name in ("C", "SWG") or tab else f"ENC{n}_{name}"
                w, h = ENC_TAB if tab else ENC_PAD
                cu.append(pad(x, y, w, h, net, "enc", 0.0, f"E{n}.{name}"))
    # --- signals: A and B straight towards the channel, SW round the right side; each to a lane,
    # along it to its connector pin, into the pin. Upstream signals take the lanes nearest the
    # connector, so on the one copper layer nothing crosses.
    for g in range(ENC_COLS // ENC_GROUP):
        srcs = []                              # (x, row, net, head points)
        for row, (cy, flip) in enumerate(((yA, False), (yB, True))):
            f = -1.0 if flip else 1.0          # towards the channel is -f
            for i in range(g * ENC_GROUP, (g + 1) * ENC_GROUP):
                n = row * ENC_COLS + i + 1
                pads = {nm: (x, y) for nm, x, y in enc_pads(enc_x(i), cy, flip)}
                for nm in ("A", "B"):
                    x, y = pads[nm]
                    srcs.append((x, row, f"ENC{n}_{nm}", [(x, y)]))
                sx, sy = pads["SW"]
                gx = enc_x(i) + ENC_SIDE_GAP
                srcs.append((gx, row, f"ENC{n}_SW", [(sx, sy), (gx, sy)]))
        srcs.sort(key=lambda t: (t[0], t[1]))
        npins = len(srcs) + 2
        cxg = (enc_x(g * ENC_GROUP) + enc_x((g + 1) * ENC_GROUP - 1)) / 2 + ENC_SIDE_GAP / 3
        px = [cxg + (k - (npins - 1) / 2) * ENC_HDR_PITCH for k in range(npins)]
        pin_of = {t[2]: px[k + 1] for k, t in enumerate(srcs)}
        for row in (0, 1):
            sign = 1.0 if row == 0 else -1.0   # the upper row's lanes above the connector row
            mine = [t for t in srcs if t[1] == row]
            lane = {}
            right = sorted([t for t in mine if pin_of[t[2]] > t[0] + 1e-6], key=lambda t: t[0])
            left = sorted([t for t in mine if pin_of[t[2]] < t[0] - 1e-6], key=lambda t: -t[0])
            near = ENC_TRACK_W + MIN_GAP + 0.35   # closer than this counts as passing over it
            for group, overlaps in ((right, lambda a, b: pin_of[a[2]] > b[0] - near), (left, lambda a, b: pin_of[a[2]] < b[0] + near)):
                done = []
                for t in group:
                    k = max([lane[d[2]] + 1 for d in done if overlaps(d, t)] or [0])
                    lane[t[2]] = k
                    done.append(t)
            for x, _, net, head in mine:
                p = pin_of[net]
                if abs(p - x) < 1e-6:
                    pts = head + [(x, yH)]
                else:
                    ly = yH + sign * (LANE_FIRST + lane[net] * LANE_PITCH)
                    pts = head + [(x, ly), (p, ly), (p, yH)]
                cu.append(track(pts, net, "enc_sig", ENC_TRACK_W))
        for k in range(npins):
            net = srcs[k - 1][2] if 0 < k <= len(srcs) else "GND"
            cu.append(pad(px[k], yH, ENC_HDR_PAD, ENC_HDR_PAD, net, "hdr_enc", ENC_HDR_DRILL, f"J{5 + g}.{k + 1}"))
        conns.append((5 + g, px, [t[2] for t in srcs]))

    # --- the LEDs: lower row left to right, up the right end, upper row right to left -------------
    order = []
    yLA, yLB = yA + LED_DY, yB - LED_DY
    led = {}
    for row, (cy, flip) in enumerate(((yLA, False), (yLB, True))):
        for i in range(ENC_COLS):
            pads = led_pads(enc_x(i), cy, flip)
            led[(row, i)] = pads
            for nm, (x, y) in pads.items():
                net = "GND" if nm == "VSS" else ("+5V" if nm == "VDD" else f"LED_{row}_{i}_{nm}")
                cu.append(pad(x, y, LED_PAD[0], LED_PAD[1], net, "led", 0.0, f"L{row}{i}.{nm}"))
    railA, railB = yLA + LED_RAIL_DY, yLB - LED_RAIL_DY
    xR = enc_x(ENC_COLS - 1) + RISER_R_DX
    # 5 V: the connector's pin into the lower rail, up the left end into the upper rail, a spur to each VDD
    hy5 = railB
    cu.append(track([(LED_HDR_X, hy5), (enc_x(ENC_COLS - 1) + 2.45, railB)], "+5V", "power", RAIL_W))
    cu.append(track([(LED_HDR_X, hy5), (RISER_L, hy5), (RISER_L, railA), (enc_x(ENC_COLS - 1) - 2.45, railA)], "+5V", "power", RAIL_W))
    for i in range(ENC_COLS):
        vx, vy = led[(0, i)]["VDD"]
        cu.append(track([(vx, vy), (vx, railA)], "+5V", "power", 0.6))
        vx, vy = led[(1, i)]["VDD"]
        cu.append(track([(vx, vy), (vx, railB)], "+5V", "power", 0.6))
    # data: connector -> lower LED 1 ... lower LED 8 -> riser -> upper LED 8 ... upper LED 1
    din_y = hy5 + ENC_HDR_PITCH
    x1, y1 = led[(1, 0)]["DIN"]
    mid = (LED_HDR_X + x1) / 2
    cu.append(track([(LED_HDR_X, din_y), (mid, din_y), (mid, y1), (x1, y1)], "LED_DIN", "led_sig", ENC_TRACK_W))
    prev = "LED_DIN"
    for i in range(ENC_COLS):
        order.append(f"lower {i + 1}")
        cu.append(track([led[(1, i)]["DIN"], led[(1, i)]["DIN"]], prev, "led_sig", ENC_TRACK_W))
        a = led[(1, i)]["DOUT"]
        net = f"LED_L{i + 1}_OUT"
        if i + 1 < ENC_COLS:
            b = led[(1, i + 1)]["DIN"]
            m = (a[0] + b[0]) / 2
            cu.append(track([a, (m, a[1]), (m, b[1]), b], net, "led_sig", ENC_TRACK_W))
        else:
            b = led[(0, ENC_COLS - 1)]["DIN"]
            cu.append(track([a, (xR, a[1]), (xR, b[1]), b], net, "led_sig", ENC_TRACK_W))
        prev = net
    for i in range(ENC_COLS - 1, -1, -1):
        order.append(f"upper {i + 1}")
        if i > 0:
            a, b = led[(0, i)]["DOUT"], led[(0, i - 1)]["DIN"]
            m = (a[0] + b[0]) / 2
            cu.append(track([a, (m, a[1]), (m, b[1]), b], f"LED_U{i + 1}_OUT", "led_sig", ENC_TRACK_W))
    # the LED pads take their chain nets (the generic names above were placeholders)
    for it in cu:
        if it["t"] == "pad" and it["role"] == "led" and it["net"].startswith("LED_"):
            _, row, i, nm = it["net"].split("_")
            row, i = int(row), int(i)
            if nm == "DIN":
                if row == 1:
                    it["net"] = "LED_DIN" if i == 0 else f"LED_L{i}_OUT"
                else:
                    it["net"] = f"LED_L{ENC_COLS}_OUT" if i == ENC_COLS - 1 else f"LED_U{i + 2}_OUT"
            else:   # DOUT
                it["net"] = f"LED_L{i + 1}_OUT" if row == 1 else (f"LED_U{i + 1}_OUT" if i > 0 else "LED_END")
    cu = [it for it in cu if not (it["t"] == "track" and len(it["pts"]) == 2 and it["pts"][0] == it["pts"][1])]
    # the LED connector: 5V, DIN, GND upwards at the left end
    for k, net in enumerate(("+5V", "LED_DIN", "GND")):
        cu.append(pad(LED_HDR_X, hy5 + k * ENC_HDR_PITCH, ENC_HDR_PAD, ENC_HDR_PAD, net, "hdr_enc", ENC_HDR_DRILL, f"J7.{k + 1}"))
    return cu, conns, order


# --- clearance check ----------------------------------------------------------------------------
def segments(it):
    if it["t"] == "pad":
        (cx, cy), w, h = it["c"], it["w"], it["h"]
        p = [(cx - w / 2, cy - h / 2), (cx + w / 2, cy - h / 2), (cx + w / 2, cy + h / 2),
             (cx - w / 2, cy + h / 2), (cx - w / 2, cy - h / 2)]
        return list(zip(p, p[1:])), 0.0
    w = it.get("w", 0.0)
    return list(zip(it["pts"], it["pts"][1:])), w


def seg_dist(a, b, c, d):
    def pt_seg(p, q, r):
        dx, dy = r[0] - q[0], r[1] - q[1]
        L2 = dx * dx + dy * dy
        t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((p[0] - q[0]) * dx + (p[1] - q[1]) * dy) / L2))
        return math.dist(p, (q[0] + t * dx, q[1] + t * dy))

    def side(p, q, r):
        return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
    if (side(a, b, c) > 0) != (side(a, b, d) > 0) and (side(c, d, a) > 0) != (side(c, d, b) > 0):
        return 0.0
    return min(pt_seg(a, c, d), pt_seg(b, c, d), pt_seg(c, a, b), pt_seg(d, a, b))


def check(cu):
    """Report the tightest gaps between different nets, and between copper and the board edge."""
    BIN, MARGIN = 6.0, max(MIN_GAP, EDGE_CLEAR, LIGHT_CLEAR)
    bins = {}

    def add(seg, half, net, clr):
        m = half + MARGIN
        lo = int(math.floor((min(seg[0][0], seg[1][0]) - m) / BIN))
        hi = int(math.floor((max(seg[0][0], seg[1][0]) + m) / BIN))
        for b in range(lo, hi + 1):
            bins.setdefault(b, []).append((seg, half, net, clr))

    for it in cu:
        segs, w = segments(it)
        for s in segs:
            add(s, w / 2, it["net"], MIN_GAP)
    for sh, net, clr in ([(s, EDGE_NET, EDGE_CLEAR) for s in gp.build()]
                         + [(w, LIGHT_NET, LIGHT_CLEAR) for w in all_keepouts()]):
        pts = sh.outline()
        for a, b in zip(pts, pts[1:]):
            add((a, b), 0.0, net, clr)

    worst = {}
    for items in bins.values():
        for i, (sa, ha, na, ca) in enumerate(items):
            for sb, hb, nb, cb in items[i + 1:]:
                if na == nb:
                    continue
                req = max(ca, cb)
                m = ha + hb + req
                if (min(sa[0][1], sa[1][1]) - m > max(sb[0][1], sb[1][1])
                        or min(sb[0][1], sb[1][1]) - m > max(sa[0][1], sa[1][1])):
                    continue
                g = seg_dist(*sa, *sb) - ha - hb
                if g < req - 1e-6:
                    key = (na, nb) if na < nb else (nb, na)
                    worst[key] = min(worst.get(key, 9e9), g)
    for (a, b), g in sorted(worst.items(), key=lambda kv: kv[1])[:12]:
        gp.warn(f"gap {g:.2f} mm between {a} and {b}")
    if len(worst) > 12:
        gp.warn(f"... and {len(worst) - 12} more pairs too close")
    return worst


# --- second-tool G-code: mill the zig-zag slot, then drill the landing holes ---------------------
def write_drill(path, segs, hdr_pts, enc_pts=()):
    """Mill the zig-zag slot dashes (THIN_BIT) then, after a tool change, peck-drill the landing holes
    (HDR_BIT). One setup: everything sits in the right-hand third of the panel, inside the machine's X
    travel from the panel origin. Z0 = top of stock, XY0 = panel front-left corner, same as panel_job1."""
    total = gp.STOCK_T + gp.CUT_THROUGH
    passes = math.ceil(total / gp.STEPDOWN - 1e-9)
    depths = [-total * k / passes for k in range(1, passes + 1)]
    xs = [p[0] for ab in segs for p in ab] + [p[0] for p in hdr_pts]
    if max(xs) - min(xs) > gp.MACHINE_X - gp.TRAVEL_MARGIN:
        gp.warn("touch_drill.nc exceeds the machine X travel -- split needed")

    def mill(L, segments):
        # sort by (x column, then y) to keep rapids short
        for a, b in sorted(segments, key=lambda s: (round(min(s[0][0], s[1][0]), 0),
                                                    min(s[0][1], s[1][1]))):
            L.append(f"G0 Z{gp.SAFE_Z:.2f}")
            L.append(f"G0 X{a[0]:.3f} Y{a[1]:.3f}")
            cur, far = a, b
            for d in depths:                         # plunge at one end, cut to the other, alternate
                L.append(f"G1 Z{d:.3f} F{THIN_PLUNGE}")
                L.append(f"G1 X{far[0]:.3f} Y{far[1]:.3f} F{THIN_FEED}")
                cur, far = far, cur
            L.append(f"G0 Z{gp.SAFE_Z:.2f}")

    def peck(L, pts):
        for x, y in sorted(pts, key=lambda p: (round(p[0], 1), p[1])):
            L.append(f"G0 Z{gp.SAFE_Z:.2f}")
            L.append(f"G0 X{x:.3f} Y{y:.3f}")
            for d in depths:
                L.append(f"G0 Z{DRILL_PECK:.2f}")
                L.append(f"G1 Z{d:.3f} F{DRILL_PLUNGE}")
            L.append(f"G0 Z{gp.SAFE_Z:.2f}")

    L = [f"( groovecan touch panel: {len(segs)} slot dashes + {len(hdr_pts)} landing holes, two bits )",
         "( Z0 = top of stock, XY0 = front-left corner of the panel, same as panel_job1 )",
         "G21 G90 G17 G94",
         f"( tool 1: {THIN_BIT} mm end mill -- zig-zag light slot, feed {THIN_FEED}, plunge {THIN_PLUNGE} )",
         f"M3 S{DRILL_RPM}", "G4 P2"]
    mill(L, segs)
    L += [f"G0 Z{gp.SAFE_Z + 7:.2f}", "M5",
          f"( change to the {HDR_BIT} mm drill for the {len(hdr_pts)} landing holes, then resume )",
          "M0",
          f"( tool 2: {HDR_BIT} mm drill -- peck, plunge {DRILL_PLUNGE}, retract {DRILL_PECK} )",
          f"M3 S{DRILL_RPM}", "G4 P2"]
    peck(L, hdr_pts)
    if enc_pts:
        L += [f"G0 Z{gp.SAFE_Z + 7:.2f}", "M5",
              f"( change to the {ENC_HDR_DRILL} mm drill for the {len(enc_pts)} encoder / LED landing holes, then resume )",
              "M0", f"M3 S{DRILL_RPM}", "G4 P2"]
        peck(L, list(enc_pts))
    L += [f"G0 Z{gp.SAFE_Z + 7:.2f}", "M5", "G0 X0 Y0", "M2"]
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(L) + "\n")


# --- SVG ----------------------------------------------------------------------------------------
def svg_path(pts, close=False):
    """Panel coordinates are Y-up, SVG is Y-down, so every point is mirrored here."""
    return "M" + " L".join(f"{x:.3f},{-y:.3f}" for x, y in pts) + ("Z" if close else "")


def copper_svg(cu, grow=False, fill=COPPER, gnd=True):
    """Every copper item. With grow=True each item is painted at its clearance size instead of its
    real size -- painting that in FR4 colour first is what makes the pour pull back."""
    out = []
    for it in cu:
        if not gnd and it["net"] == "GND":
            continue
        g = (ELE_CLEAR if it["role"] in TOUCH_ROLES else CLEAR) if grow else 0.0
        s = f' stroke="{fill}" stroke-width="{2 * g:.3f}" stroke-linejoin="round"' if g else ""
        if it["t"] == "poly":
            out.append(f'<path d="{svg_path(it["pts"], True)}" fill="{fill}"{s}/>')
        elif it["t"] == "track":
            out.append(f'<path d="{svg_path(it["pts"])}" fill="none" stroke="{fill}" '
                       f'stroke-width="{it["w"] + 2 * g:.3f}" stroke-linejoin="round" '
                       f'stroke-linecap="round"/>')
        else:
            (cx, cy), w, h = it["c"], it["w"], it["h"]
            r = min(w, h) / 2 if it["role"] in ("hdr", "hdr_enc") else (0.25 if it["role"] in ("enc", "led") else 0.0)
            out.append(f'<rect x="{cx - w / 2 - g:.3f}" y="{-cy - h / 2 - g:.3f}" '
                       f'width="{w + 2 * g:.3f}" height="{h + 2 * g:.3f}" rx="{r + g:.3f}" '
                       f'fill="{fill}"/>')
    return out


def render(path, cu, nets, annotate):
    """Draw the panel as it comes out of the etch tank, then the zig-zag slot milled on top."""
    shapes = [s for s in gp.build() if "relief" not in s.name]
    pad_mm, top = 14, 22 if annotate else 14
    W, H = gp.PANEL_W + 2 * pad_mm, gp.PANEL_H + pad_mm + top
    part = " ".join(svg_path(s.outline(), True) for s in shapes)
    pour = " ".join(svg_path(s.outline(EDGE_CLEAR if s.inside else -EDGE_CLEAR), True)
                    for s in shapes)
    el = [f'<rect x="{-pad_mm}" y="{-(gp.PANEL_H + top)}" width="{W}" height="{H}" '
          f'fill="{PAGE if annotate else "#ffffff"}"/>',
          f'<path d="{part}" fill="{FR4}" fill-rule="evenodd"/>',
          f'<path d="{pour}" fill="{COPPER}" fill-rule="evenodd"/>']
    el += copper_svg(cu, True, FR4, gnd=False)
    el += copper_svg(cu)
    # the slot lane is cleared of copper, then the zig-zag dashes are milled through everything
    el.append(f'<path d="{" ".join(svg_path(k.outline(LIGHT_CLEAR), True) for k in all_keepouts())}"'
              f' fill="{FR4}"/>')
    hole = PAGE if annotate else "#ffffff"
    for a, b in all_slots():
        el.append(f'<path d="{svg_path([a, b])}" fill="none" stroke="{hole}" '
                  f'stroke-width="{THIN_BIT:.2f}" stroke-linecap="round"/>')

    if annotate:
        T = lambda x, y, s, sz=3.0, c="#e9e6dd", a="middle", w="normal": el.append(
            f'<text x="{x:.2f}" y="{-y:.2f}" font-size="{sz}" fill="{c}" text-anchor="{a}" '
            f'font-family="sans-serif" font-weight="{w}">{s}</text>')
        for n, x0 in strips():
            T(x0 + SLIDER_X + SLIDER_W / 2, BTN_CY - 0.9, f"{n + 1}", 2.6, "#e9e6dd", w="bold")
            if n in (0, COLS):
                sx0, sx1, wide, narrow = wedge_geom(x0)
                T(sx0 + wide / 2, SLIDER_Y0 + 4, "A", 2.4, "#8d8578")
                T(sx1 - wide / 2, SLIDER_Y1 - 6, "B", 2.4, "#8d8578")
        for g in range(GROUPS):
            x0 = list(strips())[g * COLS][1]
            T(x0 + (COLS * PITCH) / 2, BTN_Y1 + 4.0,
              f"BANK {'AB'[g]} &#183; steps {g * COLS + 1}&#8211;{(g + 1) * COLS}",
              3.0, "#8d8578", w="bold")
        for m, px, sig in nets:
            T((px[0] + px[-1]) / 2, HDR_Y - 4.2,
              f"J{m + 1} &#183; {MPR_ADDR[m]} &#183; {m * STRIPS_PER_MPR + 1}&#8211;"
              f"{(m + 1) * STRIPS_PER_MPR}", 2.5)
        # the encoder section: bodies and knobs (dashed, they sit on the face), numbers, connectors
        for row, cy in enumerate(ENC_ROW_Y):
            for i in range(ENC_COLS):
                x = enc_x(i)
                bw, bh = ENC_BODY
                el.append(f'<rect x="{x - bw / 2:.2f}" y="{-cy - bh / 2:.2f}" width="{bw}" height="{bh}" rx="0.6" '
                          f'fill="none" stroke="#8d8578" stroke-width="0.25" stroke-dasharray="0.8 0.6"/>')
                el.append(f'<circle cx="{x:.2f}" cy="{-cy:.2f}" r="{ENC_KNOB_D / 2}" fill="none" stroke="#6d6453" '
                          f'stroke-width="0.2" stroke-dasharray="0.5 0.8"/>')
                T(x, cy - 0.9, f"{row * ENC_COLS + i + 1}", 2.6, "#e9e6dd", w="bold")
        for j, px, sig in ENC_INFO["conns"]:
            T(px[0] - 1.4, (ENC_ROW_Y[0] + ENC_ROW_Y[1]) / 2 - 0.7, f"J{j}", 2.0, "#e9e6dd", "end", "bold")
        T(LED_HDR_X - 2.2, ENC_ROW_Y[1] - LED_DY - LED_RAIL_DY + 1.0, "J7 LED", 1.9, "#e9e6dd", "end")
        T(69.0, 109.5, "5\" LCD cutout", 4.2, "#6d6453")
        T(gp.PANEL_W / 2, gp.PANEL_H + 11, "groovecan front panel &#8212; capacitive touch surface",
          4.4, "#15161a", w="bold")
        T(gp.PANEL_W / 2, gp.PANEL_H + 6,
          f"{GROUPS}&#215;{COLS} strips at {PITCH} mm &#183; hex button + wedge-pair slider &#183; "
          f"48 electrodes on 4&#215;MPR121 &#183; dashed zig-zag light slot ({THIN_BIT} mm mill) "
          f"&#183; F.Cu only, {gp.STOCK_T} mm FR4", 2.8, "#444444")
        for k, (c, label) in enumerate([(COPPER, "copper = black enamel left by the laser"),
                                        (FR4, "bare FR4 = paint ablated, copper etched away"),
                                        (PAGE, "zig-zag light slot = milled through, LED strip behind")]):
            x = 6 + k * 105
            el.append(f'<rect x="{x}" y="{-(gp.PANEL_H + 17.4)}" width="5" height="2.8" fill="{c}" '
                      f'stroke="#999" stroke-width="0.1"/>')
            el.append(f'<text x="{x + 7}" y="{-(gp.PANEL_H + 15.2)}" font-size="2.6" '
                      f'fill="#444444" font-family="sans-serif">{label}</text>')
    with open(path, "w", newline="\n") as f:
        f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W * 4:.0f}" height="{H * 4:.0f}" '
                f'viewBox="{-pad_mm} {-(gp.PANEL_H + top)} {W:.3f} {H:.3f}">\n'
                + "\n".join(el) + "\n</svg>\n")


def write_map(path, nets, segs):
    per_strip = len(slider_slot(list(strips())[0][1]))
    rows = ["groovecan front panel -- touch surface signal map", "",
            "4x MPR121 on one I2C bus, 12 electrodes each; one 1x14, 1.27 mm landing per device.",
            "Header pin 1 and 14 are GND, pins 2..13 are ELE0..ELE11. The MPR121 breakout mounts",
            "on the BACK: solder to these 1.27 mm holes on the front and pass a ribbon under the FR4.", ""]
    for m, px, sig in nets:
        rows.append(f"J{m + 1}  MPR121 @ {MPR_ADDR[m]}   strips "
                    f"{m * STRIPS_PER_MPR + 1}..{(m + 1) * STRIPS_PER_MPR}   "
                    f"pad 1 at X{px[0]:.2f} Y{HDR_Y:.2f}, {HDR_PITCH} mm pitch, 1x14")
        for k, net in enumerate(sig):
            n = int(net[5:])
            what = {"A": "slider wedge A (wide at the bottom)", "B": "slider wedge B (wide at the top)",
                    "S": "hexagon button"}[net[4]]
            rows.append(f"    pin {k + 2:>2}  ELE{k:<2}  strip {n:>2}  {what}")
        rows.append("")
    rows += ["Sliders %.0f mm tall, Y%.2f..%.2f; hex buttons r%.1f at Y%.1f; bank A = steps 1-8, "
             "bank B = steps 9-16." % (SLIDER_H, SLIDER_Y0, SLIDER_Y1, BTN_R_HEX, BTN_CY),
             "Each wedge is %.2f mm wide at its wide end and %.2f mm at its narrow end."
             % wedge_geom(0)[2:],
             "Everything below Y%.0f is free for the control section." % CTRL_ZONE[3], "",
             "ZIG-ZAG LIGHT SLOT -- no LED touches the copper.", "",
             "  A thin dashed zig-zag (a Z running the slider) is milled through the FR4: it swings",
             "  +/-%.2f mm inside a %.1f mm cleared lane, %.1f mm per half period, in %.1f mm dashes"
             % (ZIG_AMP, BAND_W, ZIG_V, DASH_LEN),
             "  %.1f mm apart (the bridges keep the panel rigid), plus a short Z under each button LED:"
             % DASH_GAP,
             "    %d dashes per strip x %d strips = %d dashes total."
             % (per_strip, GROUPS * COLS, len(segs)),
             "  Copper is pulled %.2f mm off the whole lane, not just the slot, so no floating"
             % LIGHT_CLEAR,
             "  sliver is left between the two wedges.", "",
             "  TOOLING (out/touch_drill.nc, a separate setup from the 2 mm panel mill):",
             "    tool 1  %.1f mm end mill  -- the zig-zag light slot" % THIN_BIT,
             "    tool 2  %.1f mm drill     -- the %d landing holes (1.27 mm pitch, %.2f mm ring)"
             % (HDR_BIT, gp_hdr_pins() * (GROUPS * COLS // STRIPS_PER_MPR), (HDR_PAD - HDR_BIT) / 2),
             "  The main panel (gen_panel.py) uses the %.1f mm end mill." % gp.TOOL_D, "",
             "  One 5 mm wide WS2812B-2020 strip at 160 LED/m (%.2f mm pitch) per strip, glued to"
             % LED_PITCH,
             "  the BACK of the panel behind the slot, cut into 16 lengths of %d:" % (LED_N + LED_SKIP + 1),
             "    LED 1..%d  slider bargraph, bottom to top, lighting the zig-zag" % LED_N,
             "    LED %d     between slider and button, no slot -- leave it black" % (LED_N + 1),
             "    LED %d    button indicator, lighting the button Z" % (LED_N + LED_SKIP + 1),
             "  %d LEDs total = %.2f m of strip; chain the 16 columns left to right."
             % ((LED_N + LED_SKIP + 1) * GROUPS * COLS,
                (LED_N + LED_SKIP + 1) * GROUPS * COLS * LED_PITCH / 1000), "",
             "Slider position = B / (A + B). Press = A + B over the idle baseline.", "",
             "ENCODER SECTION -- 2 x 8 SMD encoders with push switch, on the front face.", "",
             "  Every encoder's C, the second switch pin and both mounting tabs are on the GND pour.",
             "  A, B and SW of each go to a 1x26, 2.54 mm landing in the channel between the rows",
             "  (pins 1 and 26 GND), drilled %.1f mm, to be wired to the MCP23017s from the back." % ENC_HDR_DRILL,
             "  Use the chips' pull-ups (GPPU) or 10k to 3.3 V, plus 10k / 10nF RC on A and B.", ""]
    for j, px, sig in ENC_INFO["conns"]:
        rows.append(f"J{j}  1x{len(px)}, 2.54 mm, pad 1 at X{px[0]:.2f} Y{(ENC_ROW_Y[0] + ENC_ROW_Y[1]) / 2:.2f}")
        rows.append("    pin  1  GND")
        for k, net in enumerate(sig):
            rows.append(f"    pin {k + 2:>2}  encoder {net.split('_')[0][3:]:>2}  {net.split('_')[1]}")
        rows.append(f"    pin {len(px):>2}  GND")
        rows.append("")
    rows += ["J7  1x3, 2.54 mm, at X%.2f: pin 1 +5V, pin 2 LED DIN, pin 3 GND" % LED_HDR_X,
             "    WS2812B 5050 chain (feed DIN through a 74AHCT125 from the Pi's 3.3 V), in order:",
             "    " + ", ".join(ENC_INFO["order"]),
             "    16 LEDs x 60 mA = ~1 A at full white: +5V rails are %.1f mm wide; the strip LEDs" % RAIL_W,
             "    behind the panel are a separate chain."]
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(rows) + "\n")


def main():
    os.makedirs(OUT, exist_ok=True)
    cu, nets = build()
    check(cu)
    render(os.path.join(OUT, "touch.svg"), cu, nets, annotate=True)
    render(os.path.join(OUT, "touch_art.svg"), cu, nets, annotate=False)
    segs = all_slots()
    hdr_pts = [it["c"] for it in cu if it["t"] == "pad" and it["role"] == "hdr"]
    enc_pts = [it["c"] for it in cu if it["t"] == "pad" and it["role"] == "hdr_enc"]
    write_map(os.path.join(OUT, "touch_map.txt"), nets, segs)
    write_drill(os.path.join(OUT, "touch_drill.nc"), segs, hdr_pts, enc_pts)
    src, png = os.path.join(OUT, "touch.svg"), os.path.join(OUT, "touch.png")
    ok = False
    for cmd in (["rsvg-convert", "-w", "3400", "-b", "white", "-o", png, src],
                ["convert", "-density", "160", "-background", "white", src, "-strip", png]):
        try:
            subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            ok = True
            break
        except (OSError, subprocess.CalledProcessError):
            continue
    print(f"{len(cu)} copper items, {sum(1 for i in cu if i['t'] == 'pad')} pads, "
          f"{len(segs)} slot dashes ({THIN_BIT} mm mill) + "
          f"{len(hdr_pts)} landing holes ({HDR_BIT} mm drill) + {len(enc_pts)} ({ENC_HDR_DRILL} mm drill)")
    print("written to", OUT, "(touch.svg, touch_art.svg, touch_map.txt, touch_drill.nc"
          + (", touch.png)" if ok else ")"))


if __name__ == "__main__":
    main()
