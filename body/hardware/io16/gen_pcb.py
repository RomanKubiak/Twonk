#!/usr/bin/env python3
"""
gen_pcb.py place|finish -- twonk 16x16 jack board, the board

place    the parts at their places with the nets KiCad reads from the schematic, ground on both
         sides, and the file for the autorouter (Specctra DSN)
finish   the router's tracks (SES) in, ground stitched, the zones filled

Millimetres, seen from the front: the jacks' side, which faces the panel. Everything is on the
front but the eight ribbon headers, on the back.
"""
import re
import sys

import pcbnew

PROJECT = "twonk_io16"
LIBS = "/usr/share/kicad/footprints/"
W, H, RADIUS = 194.0, 122.0, 3.0
X1, PITCH = 17.0, 22.86                     # the first column of jacks, and the next
BLOCK = 61.0                                # inputs above, outputs the same below
JACK_Y, STRIP_Y, BAND_Y = (10.0, 51.0), (21.8, 39.2), 30.5
HOLES = [(4.5, 4.5), (W - 4.5, 4.5), (4.5, H - 4.5), (W - 4.5, H - 4.5)]
ORIGIN = (50.0, 50.0)                       # where the board's corner is on the sheet

mm = pcbnew.FromMM


def at(x, y):
    return pcbnew.VECTOR2I(mm(ORIGIN[0] + x), mm(ORIGIN[1] + y))


def sexpr(s):
    out, stack = None, []
    for tok in re.findall(r'"(?:\\.|[^"\\])*"|[()]|[^\s()]+', s):
        if tok == "(":
            stack.append([])
        elif tok == ")":
            done = stack.pop()
            if stack:
                stack[-1].append(done)
            else:
                out = done
        else:
            stack[-1].append(tok[1:-1] if tok[0] == '"' else tok)
    return out


def child(node, name):
    return next((c for c in node if isinstance(c, list) and c[0] == name), None)


def read_netlist(path):
    root = sexpr(open(path, encoding="utf-8").read())
    parts, nets = {}, {}
    for c in child(root, "components")[1:]:
        stamps = child(c, "tstamps")
        parts[child(c, "ref")[1]] = (child(c, "footprint")[1], child(c, "value")[1], stamps[1],
                                     (child(c, "description") or ["", ""])[1])
    for n in child(root, "nets")[1:]:
        name = child(n, "name")[1]
        for node in (x for x in n if isinstance(x, list) and x[0] == "node"):
            nets[(child(node, "ref")[1], child(node, "pin")[1])] = name
    return parts, nets


def place():
    parts, nets = read_netlist("build/io16.net")
    board = pcbnew.NewBoard(f"{PROJECT}.kicad_pcb")
    board.SetCopperLayerCount(2)
    tb = board.GetTitleBlock()
    tb.SetTitle("twonk 16x16 jack board")
    tb.SetRevision("A")
    tb.SetDate("2026-12-15")
    board.SetTitleBlock(tb)
    netinfo = {}
    for name in sorted(set(nets.values())):
        netinfo[name] = pcbnew.NETINFO_ITEM(board, name)
        board.Add(netinfo[name])
    todo = set(parts)

    def put(ref, x, y, angle=0, back=False):
        """By the middle of its courtyard."""
        fp, value, stamp, note = parts[ref]
        lib, name = fp.split(":")
        f = pcbnew.FootprintLoad(f"{LIBS}{lib}.pretty", name)
        f.SetFPID(pcbnew.LIB_ID(lib, name))
        f.SetReference(ref)
        f.SetValue(value)
        f.SetPath(pcbnew.KIID_PATH(f"/{stamp}"))
        f.GetField(pcbnew.FIELD_T_DESCRIPTION).SetText(note)
        board.Add(f)
        if back:
            f.Flip(f.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
        f.SetOrientationDegrees(angle)
        c = f.GetCourtyard(pcbnew.B_CrtYd if back else pcbnew.F_CrtYd)
        mid = c.BBox().Centre() if c.OutlineCount() else f.GetPosition()
        f.Move(at(x, y) - mid)
        for p in f.Pads():
            if (ref, p.GetNumber()) in nets:
                p.SetNet(netinfo[nets[(ref, p.GetNumber())]])
        f.Reference().SetVisible(False)     # on the assembly drawing; the silk has channels and values
        f.Value().SetVisible(False)
        todo.discard(ref)
        return f

    def text(s, x, y, size=1.0, layer=pcbnew.F_SilkS, angle=0, just=pcbnew.GR_TEXT_H_ALIGN_CENTER, thick=None):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(s)
        t.SetLayer(layer)
        t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
        t.SetTextThickness(mm(thick or size * 0.15))
        t.SetHorizJustify(just)
        t.SetPosition(at(x, y))
        t.SetTextAngleDegrees(angle)
        if layer == pcbnew.B_SilkS:
            t.SetMirrored(True)
        board.Add(t)

    right = pcbnew.GR_TEXT_H_ALIGN_RIGHT
    for out in (False, True):
        for n in range(1, 17):
            row, col = divmod(n - 1, 8)
            x, y0 = X1 + col * PITCH, BLOCK * out
            # the first row upside down, so that every tip is beside its own parts
            put(f"J{n + 100 * out}", x, y0 + JACK_Y[row], 0 if row else 180)
            y = y0 + STRIP_Y[row]
            rs, rp = (f"R{300 + n}", f"R{400 + n}") if out else (f"R{100 + n}", f"R{200 + n}")
            a, b = (1.35, -1.35) if row else (-1.35, 1.35)      # the 47R on the jack's side
            put(rs, x - 3.2, y + a, 180 if out else 0)
            put(rp, x - 3.2, y + b, 180)
            text("47", x - 6.0, y + a, 0.8, just=right)
            text("470k", x - 6.0, y + b, 0.8, just=right)
            if out:
                put(f"C{300 + n}", x + 3.2, y, 180)
                text("100u", x + 8.9, y, 0.9)
            else:
                put(f"C{100 + n}", x + 2.5, y, 180)
                put(f"C{200 + n}", x + 8.2, y, 0)
            text(f"{'OUT' if out else 'IN'} {n}", x - 10.0, y, 1.15, angle=90, thick=0.2)
        for k in range(4):                  # the ribbon headers, behind the channels they serve
            lower, half = divmod(k, 2)
            x = X1 + (1.5 + 4 * half) * PITCH + (13.0 if lower else -13.0)
            y = y0 + BAND_Y
            ref = f"P{k + 1 + 4 * out}"
            f = put(ref, x, y, 90, back=True)
            ends = [f.FindPadByNumber(p).GetPosition() for p in ("11", "12")]
            for layer in (pcbnew.F_Cu, pcbnew.B_Cu):    # the cable's two grounds, joined outright
                t = pcbnew.PCB_TRACK(board)
                t.SetStart(ends[0])
                t.SetEnd(ends[1])
                t.SetWidth(mm(0.8))
                t.SetLayer(layer)
                t.SetNet(netinfo["GND"])
                t.SetLocked(True)
                board.Add(t)
            first = 8 * lower + 4 * half + 1
            kind = "OUT" if out else "IN"
            text(f"{ref}  {kind} {first}-{first + 3}", x, y - 6.1, 1.3, pcbnew.B_SilkS, thick=0.2)
            text(f"BOARD {lower + 1}  {kind} {4 * half + 1}-{4 * half + 4}", x - 2.5, y + 6.1, 1.0, pcbnew.B_SilkS)
        for half in (0, 1):
            xm = X1 + (1.5 + 4 * half) * PITCH
            text("OUTPUTS" if out else "INPUTS", xm, y0 + BAND_Y + 3.4, 1.2, thick=0.2)
    text("twonk 16x16 jack board  rev A", W / 2, BLOCK + BAND_Y - 1.2, 1.3, thick=0.2)
    text("electrolytics 10 uF / 100 uF, 16 V", W / 2, BLOCK + BAND_Y + 1.4, 0.9)
    for k, (s, size) in enumerate((("twonk 16x16 jack board", 1.6), ("rev A  2026-12-15", 1.3))):
        text(s, W / 2, BAND_Y - 1.5 + 3 * k, size, pcbnew.B_SilkS, thick=size * 0.15)
    for k, s in enumerate(("ribbons one to one, pin 1 to pin 1", "BOARD 1 = mux 0x70", "BOARD 2 = mux 0x71")):
        text(s, W / 2, BLOCK + BAND_Y - 2.5 + 2.5 * k, 1.2, pcbnew.B_SilkS, thick=0.18)
    put("TP1", W - 4.5, BAND_Y)
    text("CHASSIS", W - 4.5, BAND_Y + 2.6, 0.9)
    assert not todo, todo

    for x, y in HOLES:
        f = pcbnew.FootprintLoad(f"{LIBS}MountingHole.pretty", "MountingHole_3.2mm_M3")
        f.SetFPID(pcbnew.LIB_ID("MountingHole", "MountingHole_3.2mm_M3"))
        f.SetReference(f"H{HOLES.index((x, y)) + 1}")
        f.SetAttributes(pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES | pcbnew.FP_BOARD_ONLY)
        f.Reference().SetVisible(False)
        f.Value().SetVisible(False)
        f.SetPosition(at(x, y))
        board.Add(f)

    edge = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_RECTANGLE)
    edge.SetStart(at(0, 0))
    edge.SetEnd(at(W, H))
    edge.SetCornerRadius(mm(RADIUS))
    edge.SetLayer(pcbnew.Edge_Cuts)
    edge.SetWidth(mm(0.1))
    board.Add(edge)

    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(board)
        z.SetLayer(layer)
        z.SetNet(netinfo["GND"])
        o = z.Outline()
        o.NewOutline()
        for x, y in ((0.6, 0.6), (W - 0.6, 0.6), (W - 0.6, H - 0.6), (0.6, H - 0.6)):
            o.Append(at(x, y))
        z.SetLocalClearance(mm(0.3))
        z.SetMinThickness(mm(0.25))
        z.SetThermalReliefGap(mm(0.3))
        z.SetThermalReliefSpokeWidth(mm(0.6))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        board.Add(z)
    board.BuildConnectivity()
    pcbnew.SaveBoard(f"{PROJECT}.kicad_pcb", board, True)   # the project file stays gen_sch.py's
    assert pcbnew.ExportSpecctraDSN(board, "build/io16.dsn")
    print(f"placed {len(parts)} parts on {W:g} x {H:g} mm")


def finish():
    board = pcbnew.LoadBoard(f"{PROJECT}.kicad_pcb")
    assert pcbnew.ImportSpecctraSES(board, "build/io16.ses")
    board.BuildConnectivity()
    gnd = board.FindNet("GND")
    # ground stitched wherever there is room, so that the two sides are one plane
    others = [p for f in board.GetFootprints() for p in f.Pads()] + list(board.GetTracks())
    added = 0
    dia, drill = mm(0.6), mm(0.3)
    step = 7.0
    for ix in range(int(W // step) + 1):
        for iy in range(int(H // step) + 1):
            for dx, dy in ((0, 0), (1.5, 0), (0, 1.5), (-1.5, 0), (0, -1.5)):
                x, y = 3.5 + ix * step + dx, 4.0 + iy * step + dy
                if not (1.5 < x < W - 1.5 and 1.5 < y < H - 1.5) or any((x - a) ** 2 + (y - b) ** 2 < 4.5 ** 2 for a, b in HOLES):
                    continue
                p = at(x, y)
                c = pcbnew.SHAPE_CIRCLE(p, dia // 2)
                if any(o.GetEffectiveShape(la).Collide(c, mm(0.35)) for o in others for la in (pcbnew.F_Cu, pcbnew.B_Cu)
                       if o.IsOnLayer(la) or getattr(o, "HasHole", lambda: False)()):
                    continue
                v = pcbnew.PCB_VIA(board)
                v.SetPosition(p)
                v.SetWidth(dia)
                v.SetDrill(drill)
                v.SetNet(gnd)
                board.Add(v)
                others.append(v)
                added += 1
                break
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())
    for v in [v for v in others if isinstance(v, pcbnew.PCB_VIA) and v.GetNetname() == "GND"]:
        if not all(z.HitTestFilledArea(z.GetLayer(), v.GetPosition()) for z in board.Zones()):
            board.Delete(v)                 # a side without ground there: the via joins nothing
            added -= 1
    filler.Fill(board.Zones())
    board.BuildConnectivity()
    pcbnew.SaveBoard(f"{PROJECT}.kicad_pcb", board, True)
    tracks = [t for t in board.GetTracks() if t.GetClass() != "PCB_VIA"]
    longest = {}
    for t in tracks:
        longest[t.GetNetname()] = longest.get(t.GetNetname(), 0) + pcbnew.ToMM(t.GetLength())
    print(f"{len(tracks)} tracks, {len(board.GetTracks()) - len(tracks)} vias ({added} for ground), "
          f"unrouted {board.GetConnectivity().GetUnconnectedCount(False)}, longest net "
          + "%s %.0f mm" % max(longest.items(), key=lambda kv: kv[1]))
    # the panel's holes: the jacks' axes from the board's top left corner
    with open(f"{PROJECT}_panel.csv", "w", newline="\n") as f:
        f.write("what,x_mm,y_mm\n")
        for out in (False, True):
            for n in range(1, 17):
                row, col = divmod(n - 1, 8)
                f.write(f"{'OUT' if out else 'IN'} {n},{X1 + col * PITCH:.2f},{BLOCK * out + JACK_Y[row]:.2f}\n")
        for k, (x, y) in enumerate(HOLES):
            f.write(f"M3 hole {k + 1},{x:.2f},{y:.2f}\n")


{"place": place, "finish": finish}[sys.argv[1]]()
