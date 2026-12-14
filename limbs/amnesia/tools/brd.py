"""Read an Eagle 7 .brd (XML): parts with their pads placed on the board, signals with their
copper. Used by rework.py."""
import math
import xml.etree.ElementTree as ET


def rot_of(r):
    """'MR90' -> (mirrored, degrees)."""
    r = r or "R0"
    mirror = "M" in r
    deg = float(r.replace("M", "").replace("S", "").replace("R", "") or 0)
    return mirror, deg


def place(x, y, ex, ey, rot):
    mirror, deg = rot_of(rot)
    if mirror:
        x = -x
    a = math.radians(deg)
    return ex + x * math.cos(a) - y * math.sin(a), ey + x * math.sin(a) + y * math.cos(a)


class Board:
    def __init__(self, path):
        root = ET.parse(path).getroot()
        board = root.find("drawing/board")
        self.packages = {}
        for lib in board.findall("libraries/library"):
            for pkg in lib.findall("packages/package"):
                pads = []
                for p in pkg.findall("pad"):
                    d = float(p.get("diameter", 0) or 0) or float(p.get("drill")) * 1.8
                    pads.append(dict(name=p.get("name"), x=float(p.get("x")), y=float(p.get("y")), dx=d, dy=d, rot=p.get("rot", "R0"),
                                     smd=False, layer=1, round=True))
                for p in pkg.findall("smd"):
                    pads.append(dict(name=p.get("name"), x=float(p.get("x")), y=float(p.get("y")), dx=float(p.get("dx")), dy=float(p.get("dy")),
                                     rot=p.get("rot", "R0"), smd=True, layer=int(p.get("layer", 1)), round=False))
                outline = []
                for w in pkg.findall("wire"):
                    if w.get("layer") in ("21", "22"):
                        outline.append((float(w.get("x1")), float(w.get("y1")), float(w.get("x2")), float(w.get("y2")), int(w.get("layer"))))
                self.packages[(lib.get("name"), pkg.get("name"))] = dict(pads=pads, outline=outline)
        self.elements = {}
        for e in board.findall("elements/element"):
            pkg = self.packages.get((e.get("library"), e.get("package")), dict(pads=[], outline=[]))
            ex, ey, rot = float(e.get("x")), float(e.get("y")), e.get("rot", "R0")
            mirror, deg = rot_of(rot)
            pads = {}
            for p in pkg["pads"]:
                px, py = place(p["x"], p["y"], ex, ey, rot)
                _, pdeg = rot_of(p["rot"])
                layer = p["layer"]
                if p["smd"] and mirror:
                    layer = 16 if layer == 1 else 1
                pads[p["name"]] = dict(p, x=px, y=py, layer=layer if p["smd"] else 0, deg=(deg + pdeg) % 360)
            outline = []
            for (x1, y1, x2, y2, layer) in pkg["outline"]:
                a = place(x1, y1, ex, ey, rot)
                b = place(x2, y2, ex, ey, rot)
                outline.append((a[0], a[1], b[0], b[1], (22 if layer == 21 else 21) if mirror else layer))
            self.elements[e.get("name")] = dict(name=e.get("name"), value=e.get("value"), package=e.get("package"), x=ex, y=ey, rot=rot,
                                                mirror=mirror, pads=pads, outline=outline)
        self.signals = {}
        self.pad_net = {}
        for s in board.findall("signals/signal"):
            name = s.get("name")
            wires = [dict(x1=float(w.get("x1")), y1=float(w.get("y1")), x2=float(w.get("x2")), y2=float(w.get("y2")), w=float(w.get("width")),
                          layer=int(w.get("layer"))) for w in s.findall("wire")]
            vias = [dict(x=float(v.get("x")), y=float(v.get("y")), d=float(v.get("diameter", 0) or 0) or float(v.get("drill")) * 2,
                         drill=float(v.get("drill"))) for v in s.findall("via")]
            polys = []
            for p in s.findall("polygon"):
                polys.append(dict(layer=int(p.get("layer")), pts=[(float(v.get("x")), float(v.get("y"))) for v in p.findall("vertex")]))
            refs = [(c.get("element"), c.get("pad")) for c in s.findall("contactref")]
            self.signals[name] = dict(name=name, wires=wires, vias=vias, polys=polys, refs=refs)
            for r in refs:
                self.pad_net[r] = name
        self.outline = []
        for w in board.findall("plain/wire"):
            if w.get("layer") == "20":
                self.outline.append((float(w.get("x1")), float(w.get("y1")), float(w.get("x2")), float(w.get("y2"))))

    def pad(self, element, pad):
        return self.elements[element]["pads"][pad]
