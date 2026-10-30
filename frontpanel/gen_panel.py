#!/usr/bin/env python3
"""FR4 front panel for the groovecan desktop case, routed on a 3018.

    python gen_panel.py          -> out/panel.svg, out/panel.dxf, out/panel_job1.nc [, out/panel_job2.nc]

panel.svg  top view: part, toolpaths, tabs, display module and case inserts behind the panel
panel.dxf  part geometry only (R12, mm) for use in other CAM software
panel.kicad_pcb  the panel as Edge.Cuts, for drawing touch electrodes (copper goes through pcb2gcode)
*.nc       GRBL G-code; job2 exists only when the panel is wider than the machine's X travel

Coordinates are mm. Origin is the front-left corner of the panel seen from the top, X along the
307 mm side, Y along the 163 mm side, Z0 on top of the stock.
"""
import math
import os
import sys

# --- case (estimated from the photos in case/, check with calipers before cutting) -------------
PANEL_W = 307.0
PANEL_H = 163.0
PANEL_R = 9.0                 # outer corner radius
INSERT_INSET = (11.5, 11.5)   # brass insert centre measured from the outer edges (x, y)
INSERT_HOLE_D = 3.4           # M3 clearance
INSERT_BOSS_D = 8.0           # preview only

# --- display: Waveshare 5inch HDMI LCD (B), 800x480, on the Pi 3B -------------------------------
LCD_MODULE = (121.00, 76.00)        # PCB without the ears, display/dimensions.jpg
LCD_EARS_H = 89.55                  # PCB height over the ears
LCD_HOLE_PITCH = (115.00, 84.00)    # ear holes, centred on the PCB
LCD_HOLE_D = 2.9                    # M2.5 clearance through the panel
LCD_GLASS = (120.70, 75.80)         # LCD + touch glass, standard 5" 800x480 outline; measure the unit
LCD_GLASS_OFFSET = (0.0, 0.0)       # glass centre relative to the PCB centre; measure the unit
LCD_ACTIVE = (108.00, 64.80)        # active area, standard 5" 800x480 panel
LCD_ACTIVE_OFFSET = (0.0, 0.0)      # active-area centre relative to the PCB centre; measure the unit
LCD_ON_INSERT = 2                   # put the top-left ear hole on this insert_points() entry (2 = top-left);
                                    # the ear is sandwiched under that screw or cut off. None = use LCD_LEFT/BOTTOM
LCD_LEFT = 20.0                     # PCB left edge
LCD_BOTTOM = None                   # PCB bottom edge, None = centred
LCD_MOUNT = "flush"                 # "flush": glass sits in a cutout, ears screwed to the back on spacers
                                    # "behind": window over the active area, module behind the panel
GLASS_CLEARANCE = 0.25              # flush cutout is this much larger than the glass on every side
WINDOW_MARGIN = 0.5                 # "behind" window is this much larger than the active area on every side
WINDOW_R = 1.5

# --- controls: add cutouts once the layout is known --------------------------------------------
#   ("hole", x, y, d)                     pot / encoder bushing (EC11 and 9 mm pots: d = 7.5)
#   ("slot", x, y, length, width, deg)    slide pot lever slot, length = travel + lever width
#   ("rect", x, y, w, h, r)               buttons, small displays, ...
CONTROLS = [
]

# --- machine / tool ----------------------------------------------------------------------------
MACHINE_X = 300.0       # usable travel of the 3018
MACHINE_Y = 180.0
TRAVEL_MARGIN = 2.0     # keep this far from the travel limits
TOOL_D = 2.0            # flat end mill or corn cob
STOCK_T = 1.6
CUT_THROUGH = 0.2       # into the spoil board
STEPDOWN = 0.3
FEED = 300              # mm/min
PLUNGE = 60
SPINDLE = 1000          # S word for full speed, match GRBL $30
SAFE_Z = 3.0
TAB_W = 5.0             # measured on the part edge
TAB_H = 0.6             # material left in the tabs
SPLIT_OVERLAP = 10.0    # outline overlap between job1 and job2
CLIMB = False           # False = conventional milling (spindle CW)
CHORD_TOL = 0.02

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
RT = TOOL_D / 2


# --- geometry ----------------------------------------------------------------------------------
class Shape:
    """Rounded rectangle centred on (cx, cy), rotated by deg. Circles and slots are special cases."""

    def __init__(self, name, cx, cy, w, h, r, deg=0.0, inside=True, tabs=()):
        self.name, self.cx, self.cy, self.w, self.h = name, cx, cy, w, h
        self.r, self.deg, self.inside, self.tabs = min(r, w / 2, h / 2), deg, inside, list(tabs)

    def is_circle(self):
        return abs(self.w - self.h) < 1e-9 and abs(self.r - self.w / 2) < 1e-9

    def outline(self, offset=0.0, r=None):
        """Closed CCW polyline of the shape grown by offset (negative shrinks)."""
        r = self.r if r is None else r
        ax, ay, R = self.w / 2 - r, self.h / 2 - r, r + offset
        pts = [(0.0, -ay - R)]
        for ux, uy, a0 in ((ax, -ay, -90), (ax, ay, 0), (-ax, ay, 90), (-ax, -ay, 180)):
            n = arc_steps(R, 90)
            for k in range(n + 1):
                a = math.radians(a0 + 90 * k / n)
                pts.append((ux + R * math.cos(a), uy + R * math.sin(a)))
        pts.append(pts[0])
        return dedupe([self.place(p) for p in pts])

    def place(self, p):
        c, s = math.cos(math.radians(self.deg)), math.sin(math.radians(self.deg))
        return (self.cx + p[0] * c - p[1] * s, self.cy + p[0] * s + p[1] * c)

    def toolpath(self):
        if self.inside:
            if min(self.w, self.h) < TOOL_D - 1e-9:
                sys.exit(f"{self.name}: {min(self.w, self.h):.2f} mm is narrower than the {TOOL_D} mm tool")
            r = max(self.r, RT)
            if r > self.r + 1e-9 and not self.is_circle():
                warn(f"{self.name}: corner radius {self.r} grows to the tool radius {RT}")
            if self.is_circle() and self.w / 2 - RT < 0.05:
                return {"name": self.name, "kind": "drill", "pts": [(self.cx, self.cy)]}
            pts = self.outline(-RT, r)
            ccw = not CLIMB
        else:
            pts = self.outline(RT)
            ccw = CLIMB
        if not ccw:
            pts = pts[::-1]
        return {"name": self.name, "kind": "profile", "pts": pts, "closed": True, "tabs": self.tabs}


def arc_steps(R, deg):
    if R < 1e-9:
        return 1
    step = 2 * math.acos(max(-1.0, 1 - CHORD_TOL / R))
    return max(2, math.ceil(math.radians(deg) / step))


def dedupe(pts):
    out = [pts[0]]
    for p in pts[1:]:
        if math.dist(p, out[-1]) > 1e-6:
            out.append(p)
    return out


def cumlen(pts):
    s = [0.0]
    for a, b in zip(pts, pts[1:]):
        s.append(s[-1] + math.dist(a, b))
    return s


def project(pts, S, p):
    """(distance, arclength) of the point on the polyline nearest to p."""
    best = (float("inf"), 0.0)
    for i, (a, b) in enumerate(zip(pts, pts[1:])):
        dx, dy = b[0] - a[0], b[1] - a[1]
        L2 = dx * dx + dy * dy
        t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / L2))
        d = math.dist(p, (a[0] + t * dx, a[1] + t * dy))
        if d < best[0]:
            best = (d, S[i] + t * math.sqrt(L2))
    return best


def insert_breaks(pts, S, breaks):
    out = [pts[0]]
    br = sorted(b for b in breaks if 0 < b < S[-1])
    j = 0
    for i, (a, b) in enumerate(zip(pts, pts[1:])):
        while j < len(br) and br[j] < S[i + 1]:
            t = (br[j] - S[i]) / (S[i + 1] - S[i])
            out.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])))
            j += 1
        out.append(b)
    return dedupe(out)


def clip_x(tp, xmin, xmax):
    """Pieces of a closed toolpath with xmin <= x <= xmax, as open toolpaths in path order."""
    pts = tp["pts"]
    if all(xmin <= p[0] <= xmax for p in pts):
        return [tp]
    pieces = []
    for a, b in zip(pts, pts[1:]):
        dx = b[0] - a[0]
        if abs(dx) < 1e-12:
            t0, t1 = (0.0, 1.0) if xmin <= a[0] <= xmax else (1.0, 0.0)
        else:
            ta, tb = (xmin - a[0]) / dx, (xmax - a[0]) / dx
            t0, t1 = max(0.0, min(ta, tb)), min(1.0, max(ta, tb))
        if t1 - t0 < 1e-12:
            continue
        p0 = (a[0] + t0 * dx, a[1] + t0 * (b[1] - a[1]))
        p1 = (a[0] + t1 * dx, a[1] + t1 * (b[1] - a[1]))
        if pieces and math.dist(pieces[-1][-1], p0) < 1e-9:
            pieces[-1].append(p1)
        else:
            pieces.append([p0, p1])
    if len(pieces) > 1 and math.dist(pieces[-1][-1], pieces[0][0]) < 1e-9:
        pieces[0] = pieces.pop() + pieces[0][1:]
    return [dict(tp, pts=dedupe(p), closed=False) for p in pieces]


def shifted(tp, ox, oy):
    return dict(tp, pts=[(x - ox, y - oy) for x, y in tp["pts"]],
                tabs=[(x - ox, y - oy) for x, y in tp.get("tabs", [])])


def warn(msg):
    print("warning:", msg, file=sys.stderr)


# --- panel -------------------------------------------------------------------------------------
def lcd_rects():
    mw, mh = LCD_MODULE
    if LCD_ON_INSERT is not None:
        x, y = insert_points()[LCD_ON_INSERT]
        mcx, mcy = x + LCD_HOLE_PITCH[0] / 2, y - LCD_HOLE_PITCH[1] / 2
    else:
        bottom = (PANEL_H - mh) / 2 if LCD_BOTTOM is None else LCD_BOTTOM
        mcx, mcy = LCD_LEFT + mw / 2, bottom + mh / 2
    acx, acy = mcx + LCD_ACTIVE_OFFSET[0], mcy + LCD_ACTIVE_OFFSET[1]
    return (mcx, mcy, mw, mh), (acx, acy, LCD_ACTIVE[0], LCD_ACTIVE[1])


def lcd_glass():
    (mcx, mcy, _, _), _ = lcd_rects()
    return mcx + LCD_GLASS_OFFSET[0], mcy + LCD_GLASS_OFFSET[1], LCD_GLASS[0], LCD_GLASS[1]


def lcd_holes():
    (mcx, mcy, _, _), _ = lcd_rects()
    px, py = LCD_HOLE_PITCH[0] / 2, LCD_HOLE_PITCH[1] / 2
    return [(mcx - px, mcy - py), (mcx + px, mcy - py), (mcx - px, mcy + py), (mcx + px, mcy + py)]


def lcd_ears():
    """Ear rectangles (cx, cy, w, h), preview only. Ear width from the 148.90 gap between the top ears."""
    (_, mcy, mw, mh), _ = lcd_rects()
    w, h = mw - LCD_HOLE_PITCH[0], (LCD_EARS_H - mh) / 2
    return [(x, mcy + math.copysign(mh / 2 + h / 2, y - mcy), w, h) for x, y in lcd_holes()]


def insert_points():
    ix, iy = INSERT_INSET
    return [(ix, iy), (PANEL_W - ix, iy), (ix, PANEL_H - iy), (PANEL_W - ix, PANEL_H - iy)]


def build():
    shapes = []
    for i, (x, y) in enumerate(insert_points()):
        shapes.append(Shape(f"insert hole {i + 1}", x, y, INSERT_HOLE_D, INSERT_HOLE_D, INSERT_HOLE_D / 2))
    for i, c in enumerate(CONTROLS):
        kind, x, y, *a = c
        if kind == "hole":
            shapes.append(Shape(f"control {i + 1} hole", x, y, a[0], a[0], a[0] / 2))
        elif kind == "slot":
            length, width, deg = a
            shapes.append(Shape(f"control {i + 1} slot", x, y, length, width, width / 2, deg))
        elif kind == "rect":
            shapes.append(Shape(f"control {i + 1} rect", x, y, *a))
        else:
            sys.exit(f"unknown control kind {kind!r}")
    for i, (x, y) in enumerate(lcd_holes()):
        if any(math.dist((x, y), p) < 1e-6 for p in insert_points()):
            continue        # sits on a case insert, that hole serves both
        shapes.append(Shape(f"LCD ear hole {i + 1}", x, y, LCD_HOLE_D, LCD_HOLE_D, LCD_HOLE_D / 2))
    if LCD_MOUNT == "flush":
        # the glass has square corners: plunge the tool into each corner so the R(tool) fillet clears it
        cx, cy, w, h = lcd_glass()
        w, h, r = w + 2 * GLASS_CLEARANCE, h + 2 * GLASS_CLEARANCE, RT
        for i, (sx, sy) in enumerate(((-1, -1), (1, -1), (-1, 1), (1, 1))):
            d = RT * (1 - 1 / math.sqrt(2))
            shapes.append(Shape(f"display corner relief {i + 1}", cx + sx * (w / 2 - RT + d), cy + sy * (h / 2 - RT + d),
                                TOOL_D, TOOL_D, RT))
    elif LCD_MOUNT == "behind":
        _, (cx, cy, aw, ah) = lcd_rects()
        w, h, r = aw + 2 * WINDOW_MARGIN, ah + 2 * WINDOW_MARGIN, WINDOW_R
    else:
        sys.exit(f"unknown LCD_MOUNT {LCD_MOUNT!r}")
    shapes.append(Shape("display window", cx, cy, w, h, r, tabs=[
        (cx - w / 4, cy - h / 2), (cx + w / 4, cy + h / 2), (cx - w / 2, cy), (cx + w / 2, cy)]))
    shapes.append(Shape("outline", PANEL_W / 2, PANEL_H / 2, PANEL_W, PANEL_H, PANEL_R, inside=False, tabs=[
        (70, 0), (PANEL_W - 70, 0), (70, PANEL_H), (PANEL_W - 70, PANEL_H), (0, PANEL_H / 2),
        (PANEL_W, PANEL_H / 2)]))
    return shapes


def plan_jobs(shapes):
    """Split the work into setups that fit the machine travel. Returns (jobs, ref point)."""
    tps = [s.toolpath() for s in shapes]
    outline = tps.pop()
    span = lambda tp: (min(p[0] for p in tp["pts"]), max(p[0] for p in tp["pts"]))
    usable = MACHINE_X - TRAVEL_MARGIN
    x0 = span(outline)[0]
    if span(outline)[1] - x0 <= usable:
        return [tps + [outline]], None
    x1max = x0 + usable
    ref = insert_points()[3]
    job1, job2 = [], []
    for tp in tps:
        (job1 if span(tp)[1] <= x1max else job2).append(tp)
    if any(tp["name"] == "insert hole 4" for tp in job2):
        sys.exit("the reference hole (insert hole 4) does not fit in job1, reduce INSERT_INSET or the margins")
    job1 += clip_x(outline, -1e9, x1max)
    job2 += clip_x(outline, x1max - SPLIT_OVERLAP, 1e9)
    return [job1, [shifted(tp, *ref) for tp in job2]], ref


# --- G-code ------------------------------------------------------------------------------------
class GCode:
    def __init__(self):
        self.lines, self.x, self.y, self.z = [], None, None, None
        self.ext = [float("inf"), float("inf"), -float("inf"), -float("inf")]

    def emit(self, s):
        self.lines.append(s)

    def move(self, x=None, y=None, z=None, rapid=False, f=None):
        words = []
        for axis, v, cur in (("X", x, self.x), ("Y", y, self.y), ("Z", z, self.z)):
            if v is not None and (cur is None or abs(v - cur) > 1e-6):
                words.append(f"{axis}{v:.3f}")
        if not words:
            return
        self.x, self.y, self.z = (self.x if x is None else x), (self.y if y is None else y), (self.z if z is None else z)
        if x is not None or y is not None:
            self.ext = [min(self.ext[0], self.x), min(self.ext[1], self.y),
                        max(self.ext[2], self.x), max(self.ext[3], self.y)]
        self.emit(("G0 " if rapid else "G1 ") + " ".join(words) + ("" if rapid or f is None else f" F{f}"))


def depths():
    total = STOCK_T + CUT_THROUGH
    n = math.ceil(total / STEPDOWN - 1e-9)
    return [-total * k / n for k in range(1, n + 1)]


def tab_intervals(tp, pts, S):
    out = []
    for p in tp.get("tabs", []):
        d, s = project(pts, S, p)
        if d > RT + 0.5:
            continue
        a, b = s - TAB_W / 2 - RT, s + TAB_W / 2 + RT
        if a > 0 and b < S[-1]:
            out.append((a, b))
        elif tp["closed"]:
            warn(f"{tp['name']}: tab at {p} crosses the path start, skipped")
    return out


def emit_toolpath(g, tp):
    g.emit(f"( {tp['name']} )")
    if tp["kind"] == "drill":
        x, y = tp["pts"][0]
        g.move(z=SAFE_Z, rapid=True)
        g.move(x, y, rapid=True)
        for d in depths():
            g.move(z=0.5, rapid=True)
            g.move(z=d, f=PLUNGE)
        g.move(z=SAFE_Z, rapid=True)
        return
    pts = tp["pts"]
    S = cumlen(pts)
    tabs = tab_intervals(tp, pts, S)
    pts = insert_breaks(pts, S, [v for ab in tabs for v in ab])
    S = cumlen(pts)
    in_tab = [any(a - 1e-6 <= (S[i] + S[i + 1]) / 2 <= b + 1e-6 for a, b in tabs) for i in range(len(pts) - 1)]
    tab_z = -(STOCK_T - TAB_H)

    g.move(z=SAFE_Z, rapid=True)
    g.move(*pts[0], rapid=True)
    g.move(z=0.5, rapid=True)
    seq, flags = pts, in_tab
    for d in depths():
        for i, (p, t) in enumerate(zip(seq[1:], flags)):
            z = max(d, tab_z) if t else d
            if abs(z - g.z) > 1e-6:
                g.move(z=z, f=PLUNGE)
            g.move(*p, f=FEED)
        if not tp["closed"]:
            seq, flags = seq[::-1], flags[::-1]
    g.move(z=SAFE_Z, rapid=True)


def write_job(path, tps, header):
    g = GCode()
    for line in header:
        g.emit(f"( {line} )")
    g.emit("G21 G90 G17 G94")
    g.emit(f"M3 S{SPINDLE}")
    g.emit("G4 P3")
    for tp in tps:
        emit_toolpath(g, tp)
    g.move(z=SAFE_Z + 7, rapid=True)
    g.emit("M5")
    g.move(0, 0, rapid=True)
    g.emit("M2")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(g.lines) + "\n")
    return g.ext


# --- DXF / SVG ---------------------------------------------------------------------------------
def primitives(s):
    """Exact part geometry: ("circle", c, r), ("line", a, b) and CCW ("arc", c, r, deg0, deg1)."""
    if s.is_circle():
        yield "circle", (s.cx, s.cy), s.r
        return
    ax, ay, r = s.w / 2 - s.r, s.h / 2 - s.r, s.r
    corners = [(ax, -ay, -90), (ax, ay, 0), (-ax, ay, 90), (-ax, -ay, 180)]
    for k, (ux, uy, a0) in enumerate(corners):
        nx, ny, n0 = corners[(k + 1) % 4]
        a1 = math.radians(a0 + 90)
        p0 = s.place((ux + r * math.cos(a1), uy + r * math.sin(a1)))
        p1 = s.place((nx + r * math.cos(math.radians(n0)), ny + r * math.sin(math.radians(n0))))
        if r > 1e-9:
            yield "arc", s.place((ux, uy)), r, a0 + s.deg, a0 + 90 + s.deg
        if math.dist(p0, p1) > 1e-6:
            yield "line", p0, p1


def write_dxf(path, shapes):
    ents = []
    for s in shapes:
        layer = "OUTLINE" if not s.inside else "CUTOUTS"
        for kind, *a in primitives(s):
            if kind == "circle":
                (x, y), r = a
                ents.append(f"0\nCIRCLE\n8\n{layer}\n10\n{x:.4f}\n20\n{y:.4f}\n40\n{r:.4f}")
            elif kind == "line":
                (x0, y0), (x1, y1) = a
                ents.append(f"0\nLINE\n8\n{layer}\n10\n{x0:.4f}\n20\n{y0:.4f}\n11\n{x1:.4f}\n21\n{y1:.4f}")
            else:
                (x, y), r, d0, d1 = a
                ents.append(f"0\nARC\n8\n{layer}\n10\n{x:.4f}\n20\n{y:.4f}\n40\n{r:.4f}\n"
                            f"50\n{d0 % 360:.4f}\n51\n{d1 % 360:.4f}")
    with open(path, "w", newline="\n") as f:
        f.write("0\nSECTION\n2\nENTITIES\n" + "\n".join(ents) + "\n0\nENDSEC\n0\nEOF\n")


def write_kicad(path, shapes):
    """Board with the panel as Edge.Cuts, for drawing touch electrodes. The aux (drill/place) origin is
    the panel origin, so gerbers plotted with "use drill/place file origin" match the G-code coordinates."""
    kx0, ky0 = 100.0, 100.0 + PANEL_H
    K = lambda p: f"{kx0 + p[0]:.4f} {ky0 - p[1]:.4f}"
    stroke = '(stroke (width {w}) (type {t})) (layer "{l}")'
    items = []
    for s in shapes:
        st = stroke.format(w=0.1, t="solid", l="Edge.Cuts")
        for kind, *a in primitives(s):
            if kind == "circle":
                c, r = a
                items.append(f"(gr_circle (center {K(c)}) (end {K((c[0] + r, c[1]))}) {st} (fill none))")
            elif kind == "line":
                items.append(f"(gr_line (start {K(a[0])}) (end {K(a[1])}) {st})")
            else:
                c, r, d0, d1 = a
                pt = lambda d: (c[0] + r * math.cos(math.radians(d)), c[1] + r * math.sin(math.radians(d)))
                items.append(f"(gr_arc (start {K(pt(d0))}) (mid {K(pt((d0 + d1) / 2))}) (end {K(pt(d1))}) {st})")
    st = stroke.format(w=0.15, t="dash", l="Dwgs.User")
    (mcx, mcy, mw, mh), (acx, acy, aw, ah) = lcd_rects()
    zx0, zx1 = lcd_rects()[0][0] + LCD_MODULE[0] / 2 + 8, PANEL_W - 18
    for cx, cy, w, h in [(mcx, mcy, mw, mh), lcd_glass(), (acx, acy, aw, ah), *lcd_ears(),
                         ((zx0 + zx1) / 2, PANEL_H / 2, zx1 - zx0, PANEL_H - 36)]:
        items.append(f"(gr_rect (start {K((cx - w / 2, cy + h / 2))}) (end {K((cx + w / 2, cy - h / 2))}) {st} (fill none))")
    for x, y in insert_points():
        items.append(f"(gr_circle (center {K((x, y))}) (end {K((x + INSERT_BOSS_D / 2, y))}) {st} (fill none))")
    layers = [(0, "F.Cu", "signal"), (31, "B.Cu", "signal"), (36, "B.SilkS", "user", "B.Silkscreen"),
              (37, "F.SilkS", "user", "F.Silkscreen"), (38, "B.Mask", "user"), (39, "F.Mask", "user"),
              (40, "Dwgs.User", "user", "User.Drawings"), (44, "Edge.Cuts", "user"),
              (46, "B.CrtYd", "user", "B.Courtyard"), (47, "F.CrtYd", "user", "F.Courtyard"),
              (48, "B.Fab", "user"), (49, "F.Fab", "user")]
    layer_txt = "\n".join("    (" + " ".join([str(l[0])] + [f'"{v}"' if i != 1 else v for i, v in enumerate(l[1:])]) + ")"
                          for l in layers)
    with open(path, "w", newline="\n") as f:
        f.write(f'(kicad_pcb (version 20240108) (generator "gen_panel") (generator_version "8.0")\n'
                f'  (general (thickness {STOCK_T}) (legacy_teardrops no))\n  (paper "A3")\n'
                f"  (layers\n{layer_txt}\n  )\n"
                f"  (setup (pad_to_mask_clearance 0) (aux_axis_origin {kx0} {ky0}) (grid_origin {kx0} {ky0}))\n"
                f'  (net 0 "")\n  ' + "\n  ".join(items) + "\n)\n")


def write_svg(path, shapes, jobs, ref):
    pad = 14
    W, H = PANEL_W + 2 * pad, PANEL_H + 2 * pad + 10
    P = lambda p: f"{p[0] + pad:.3f},{PANEL_H - p[1] + pad:.3f}"
    poly = lambda pts: "M" + " L".join(P(p) for p in pts)
    rect = lambda cx, cy, w, h: poly([(cx - w / 2, cy - h / 2), (cx + w / 2, cy - h / 2), (cx + w / 2, cy + h / 2),
                                       (cx - w / 2, cy + h / 2), (cx - w / 2, cy - h / 2)])
    el = []
    part = " ".join(poly(s.outline()) + "Z" for s in shapes)
    el.append(f'<path d="{part}" fill="#c9d6a3" fill-rule="evenodd" stroke="#222" stroke-width="0.3"/>')
    (mcx, mcy, mw, mh), (acx, acy, aw, ah) = lcd_rects()
    for r in [(mcx, mcy, mw, mh), *lcd_ears()]:
        el.append(f'<path d="{rect(*r)}" fill="none" stroke="#3366cc" stroke-width="0.3" stroke-dasharray="2 1.2"/>')
    el.append(f'<path d="{rect(*lcd_glass())}" fill="none" stroke="#3366cc" stroke-width="0.2"/>')
    el.append(f'<path d="{rect(acx, acy, aw, ah)}" fill="none" stroke="#3366cc" stroke-width="0.2" stroke-dasharray="0.6 0.6"/>')
    for x, y in insert_points():
        el.append(f'<circle cx="{x + pad}" cy="{PANEL_H - y + pad}" r="{INSERT_BOSS_D / 2}" fill="none" '
                  f'stroke="#996600" stroke-width="0.25" stroke-dasharray="1 0.6"/>')
    zx0, zx1 = lcd_rects()[0][0] + LCD_MODULE[0] / 2 + 8, PANEL_W - 18
    el.append(f'<path d="{rect((zx0 + zx1) / 2, PANEL_H / 2, zx1 - zx0, PANEL_H - 36)}" fill="none" stroke="#2a8a2a" '
              f'stroke-width="0.3" stroke-dasharray="3 1.5"/>')
    txt = lambda x, y, s, size=3.2, c="#222", anchor="middle": el.append(
        f'<text x="{x + pad:.2f}" y="{PANEL_H - y + pad:.2f}" font-size="{size}" fill="{c}" text-anchor="{anchor}" '
        f'font-family="sans-serif">{s}</text>')
    txt((zx0 + zx1) / 2, PANEL_H / 2, "controls zone (TBD)", 4, "#2a8a2a")
    txt((zx0 + zx1) / 2, PANEL_H / 2 - 6, f"{zx1 - zx0:.0f} x {PANEL_H - 36:.0f}", 3, "#2a8a2a")
    txt(mcx, mcy + mh / 2 + 2, f"LCD PCB {mw} x {mh}, ear holes {LCD_HOLE_PITCH[0]} x {LCD_HOLE_PITCH[1]} "
        f"(behind panel)", 2.6, "#3366cc")
    win = shapes[-2]
    txt(acx, acy, f"window {win.w:.2f} x {win.h:.2f}", 4)
    txt(acx, acy - 6, f"centre X{acx:.2f} Y{acy:.2f}, active {aw} x {ah}", 3)
    txt(PANEL_W / 2, -7, f"{PANEL_W} x {PANEL_H}, R{PANEL_R}, FR4 {STOCK_T} mm, tool {TOOL_D} mm", 3.6)
    ix, iy = INSERT_INSET
    txt(ix + 6, iy + 5, f"M3 {INSERT_HOLE_D} @ {ix},{iy} from edges", 2.4, "#996600", "start")
    colors = ["#0050ff", "#e03000"]
    tab_z_pts = []
    for j, job in enumerate(jobs):
        ox, oy = ref if (ref and j == 1) else (0, 0)
        for tp in job:
            pts = [(x + ox, y + oy) for x, y in tp["pts"]]
            if tp["kind"] == "drill":
                el.append(f'<circle cx="{pts[0][0] + pad}" cy="{PANEL_H - pts[0][1] + pad}" r="0.4" fill="{colors[j]}"/>')
                continue
            el.append(f'<path d="{poly(pts)}" fill="none" stroke="{colors[j]}" stroke-width="0.2" opacity="0.8"/>')
            S = cumlen(pts)
            for a, b in tab_intervals(dict(tp, tabs=[(x + ox, y + oy) for x, y in tp.get("tabs", [])]), pts, S):
                seg = insert_breaks(pts, S, [a, b])
                S2 = cumlen(seg)
                tab_z_pts.append([p for p, s in zip(seg, S2) if a - 1e-6 <= s <= b + 1e-6])
    for t in tab_z_pts:
        el.append(f'<path d="{poly(t)}" fill="none" stroke="#ff9900" stroke-width="1.2"/>')
    if ref:
        el.append(f'<circle cx="{ref[0] + pad}" cy="{PANEL_H - ref[1] + pad}" r="2.6" fill="none" stroke="#e03000" stroke-width="0.4"/>')
        txt(ref[0] - 4, ref[1] + 1, "job2 zero", 2.6, "#e03000", "end")
    legend = [("#0050ff", "job1 toolpath"), ("#e03000", "job2 toolpath"), ("#ff9900", "tabs"),
              ("#3366cc", "LCD module / active area"), ("#996600", "case insert bosses")]
    for k, (c, label) in enumerate(legend):
        x = 4 + k * 62
        el.append(f'<rect x="{x + pad}" y="{H - 7}" width="5" height="2" fill="{c}"/>')
        el.append(f'<text x="{x + pad + 7}" y="{H - 5.2}" font-size="2.8" font-family="sans-serif">{label}</text>')
    with open(path, "w", newline="\n") as f:
        f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W * 4:.0f}" height="{H * 4:.0f}" '
                f'viewBox="0 0 {W:.3f} {H:.3f}">\n<rect width="100%" height="100%" fill="#fff"/>\n'
                + "\n".join(el) + "\n</svg>\n")


# --- main --------------------------------------------------------------------------------------
def main():
    os.makedirs(OUT, exist_ok=True)
    shapes = build()
    jobs, ref = plan_jobs(shapes)
    common = [f"groovecan front panel, FR4 {STOCK_T} mm, {TOOL_D} mm end mill, feed {FEED}, plunge {PLUNGE}",
              f"cut depth {STOCK_T + CUT_THROUGH:.2f} in {len(depths())} passes, tabs {TAB_H} mm"]
    for j, job in enumerate(jobs):
        name = f"panel_job{j + 1}.nc"
        if j == 0:
            hdr = common + ["Z0 = top of stock. XY0 = front-left corner of the panel.",
                            "Stock edge against a fence parallel to X."]
            if ref:
                hdr.append("Outline is finished in job2 (panel wider than X travel).")
        else:
            hdr = common + ["Slide the stock left along the fence until the right edge is in reach.",
                            f"Then set XY0 on the centre of insert hole 4 (panel X{ref[0]} Y{ref[1]}), Z0 on top.",
                            f"Jog to X0 Y{insert_points()[1][1] - ref[1]:.1f} to check the rotation "
                            "against insert hole 2."]
        ext = write_job(os.path.join(OUT, name), job, hdr)
        print(f"{name}: X {ext[0]:.2f}..{ext[2]:.2f} ({ext[2] - ext[0]:.2f}), "
              f"Y {ext[1]:.2f}..{ext[3]:.2f} ({ext[3] - ext[1]:.2f}), "
              f"{', '.join(tp['name'] for tp in job)}")
        if ext[2] - ext[0] > MACHINE_X - TRAVEL_MARGIN or ext[3] - ext[1] > MACHINE_Y - TRAVEL_MARGIN:
            warn(f"{name} exceeds the machine travel")
    write_dxf(os.path.join(OUT, "panel.dxf"), shapes)
    write_kicad(os.path.join(OUT, "panel.kicad_pcb"), shapes)
    write_svg(os.path.join(OUT, "panel.svg"), shapes, jobs, ref)
    print("written to", OUT)


if __name__ == "__main__":
    main()
