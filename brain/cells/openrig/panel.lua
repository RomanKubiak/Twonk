-- SPDX-License-Identifier: GPL-3.0-or-later
-- OPENRIG's panel: three stompboxes side by side in the order the sound goes through them, drawn
-- whole (no panel.json; see scripture/brain/cells.md, "Panels" and scripture/brain/cells/openrig.md).
--
-- The faces are after OpenRig FX's own: worn enamel with cream lettering, a light selector with an
-- orange mark, the name at the bottom. Each has its presets on top, its knobs, its choice and a
-- footswitch with its LED; a box that is off is darker. At the right: the board's input, mix, meters.

local floor, max, min, abs = math.floor, math.max, math.min, math.abs
local cream, orange, ink = "#ece6cf", "#f0a43c", "#0a0a0c"
local function tint(hex, a) return string.format("%s%02x", hex, floor(max(0, min(1, a)) * 255 + 0.5)) end
local function pick(id) return floor(param.get(id) + 0.5) end

-- TIGHT's rotation for a corner in hertz
local function turn(hz) return 100 * math.log(hz / 5) / math.log(140) end

-- The boxes. A preset's values stand in the order of `keys`, as OpenRig's own presets have them.
local boxes = {
  { id = "green", name = "GREEN", about = "MID-HUMP OVERDRIVE", plate = "#2e5a3a", rest = "#213e2a", wear = "#b9d0b0", marks = 16, seed = 3,
    knobs = { { "drive", "DRIVE" }, { "tone", "TONE" }, { "tight", "TIGHT" }, { "level", "LEVEL" } },
    choice = "voicing", names = { "CLASSIC", "FAT", "ASYMMETRIC" },
    keys = { "drive", "tone", "tight", "level", "voicing" },
    presets = {
      { "CLEAN PUSH", 0, 50, 0, 6, 0 }, { "TIGHT BOOST", 0, 55, turn(250), 9, 0 }, { "CLASSIC GREEN", 50, 50, 0, 0, 0 },
      { "LEAD HUMP", 80, 60, 0, 0, 0 }, { "FAT RHYTHM", 40, 40, 0, 0, 1 }, { "ASYMMETRIC CRUNCH", 70, 55, 0, -2, 2 },
    } },
  { id = "drive", name = "DRIVE", about = "FOUR CIRCUITS", plate = "#9a4d14", rest = "#5a3010", wear = "#f2cf9a", marks = 16, seed = 11,
    knobs = { { "drive", "DRIVE" }, { "tone", "TONE" }, { "bass", "BASS" }, { "level", "LEVEL" } },
    choice = "mode", names = { "BOOST", "OVERDRIVE", "DISTORTION", "FUZZ" },
    keys = { "mode", "drive", "tone", "bass", "level" },
    presets = {
      { "CLEAN BOOST", 0, 60, 55, 0, 0 }, { "EDGE OF BREAKUP", 1, 25, 55, 0, 2 }, { "MID LEAD", 1, 70, 60, -3, 0 },
      { "CRUNCH", 2, 45, 60, -2, 0 }, { "SATURATED LEAD", 2, 85, 45, 0, 0 }, { "WALL OF FUZZ", 3, 80, 50, 0, 0 },
    } },
  { id = "black", name = "BLACK", about = "HARD CLIPPING", plate = "#2b2b30", rest = "#17171a", wear = "#8f8f9a", marks = 10, seed = 7, brushed = true,
    knobs = { { "dist", "DIST" }, { "tone", "TONE" }, { "level", "LEVEL" } },
    choice = "diodes", names = { "SILICON", "LED", "NONE" },
    keys = { "dist", "tone", "level", "diodes" },
    presets = {
      { "GRIT", 30, 60, 0, 0 }, { "CLASSIC BLACK", 60, 50, 0, 0 }, { "WALL", 90, 40, -2, 0 },
      { "OPEN LED", 70, 55, 0, 1 }, { "RAW RAILS", 80, 35, 0, 2 },
    } },
}

-- the same scratches every time: where, how long, which way
for _, b in ipairs(boxes) do
  local s = b.seed
  local function next_()
    s = (s * 16807) % 2147483647
    return s / 2147483647
  end
  for _ = 1, 4 do next_() end
  b.scratches = {}
  for i = 1, b.marks do
    b.scratches[i] = { next_(), next_(), (next_() - 0.5) * 0.12, (next_() - 0.5) * 0.16, 0.1 + 0.25 * next_() }
  end
end

local last = {}   -- the preset each box was last given, for the arrows to go on from

-- which preset a box stands at now, or nil
local function presetOf(b)
  for i, p in ipairs(b.presets) do
    local same = true
    for k, key in ipairs(b.keys) do
      if abs(param.get(b.id .. "." .. key) - p[k + 1]) > 0.05 then same = false; break end
    end
    if same then return i end
  end
end

local function load_(b, i)
  for k, key in ipairs(b.keys) do param.set(b.id .. "." .. key, b.presets[i][k + 1]) end
  last[b.id] = i
end

local function screw(x, y, r, turned)
  draw.circle(x, y, r, { colour = "#8c8c90", fill = true })
  draw.circle(x, y, r, { colour = "#00000090", thick = 1 })
  local c, s = math.cos(turned) * r * 0.75, math.sin(turned) * r * 0.75
  draw.line(x - c, y - s, x + c, y + s, { colour = "#202022", thick = max(1, r * 0.3) })
end

local function arrow(x, y, s, way, colour)
  local o = { colour = colour, thick = max(1.5, s * 0.28) }
  draw.line(x - way * s * 0.5, y - s, x + way * s * 0.5, y, o)
  draw.line(x - way * s * 0.5, y + s, x + way * s * 0.5, y, o)
end

local function box(b, x, y, w, h, tap)
  local on = param.get(b.id .. ".on") > 0.5
  local round, edge = h * 0.035, h * 0.03
  local lit = on and 1 or 0.6
  draw.rect(x, y, w, h, { colour = on and b.plate or b.rest, fill = true, round = round })
  -- brushed, or scratched; worn along the rim
  if b.brushed then
    local n = floor(h / 5)
    for i = 1, n - 1 do
      local a = 0.02 + 0.045 * abs(math.sin(i * 12.9898))
      draw.line(x + 2, y + i * h / n, x + w - 2, y + i * h / n, { colour = tint("#ffffff", a), thick = 1 })
    end
  end
  for _, s in ipairs(b.scratches) do
    local x0, y0 = x + (0.05 + 0.9 * s[1]) * w, y + (0.08 + 0.84 * s[2]) * h
    local x1, y1 = max(x + 3, min(x + w - 3, x0 + s[3] * w)), max(y + 3, min(y + h - 3, y0 + s[4] * h))
    draw.line(x0, y0, x1, y1, { colour = tint(b.wear, s[5] * lit), thick = 1 })
  end
  draw.rect(x + 1, y + 1, w - 2, h - 2, { colour = tint(b.wear, 0.4 * lit), round = round, thick = 1.5 })
  local r = h * 0.013
  screw(x + edge, y + edge, r, 0.6)
  screw(x + w - edge, y + edge, r, 2.1)
  screw(x + edge, y + h - edge, r, 1.2)
  screw(x + w - edge, y + h - edge, r, 2.7)

  local letter = max(10, min(h * 0.042, w * 0.034))

  -- the presets: a dark window between two arrows, each half of it a step
  do
    local px, py, pw, ph = x + w * 0.09, y + h * 0.045, w * 0.82, h * 0.1
    local at = presetOf(b)
    if tap(px, py, pw, ph) then
      local mx = draw.pointer()
      local way, from = mx < px + pw * 0.5 and -1 or 1, at or last[b.id]
      local i = from and (from - 1 + way) % #b.presets + 1 or (way > 0 and 1 or #b.presets)
      load_(b, i)
      at = i
    end
    draw.rect(px, py, pw, ph, { colour = ink, fill = true, round = ph * 0.2 })
    draw.rect(px, py, pw, ph, { colour = "#00000080", round = ph * 0.2, thick = 1 })
    arrow(px + ph * 0.55, py + ph * 0.5, ph * 0.2, -1, cream)
    arrow(px + pw - ph * 0.55, py + ph * 0.5, ph * 0.2, 1, cream)
    draw.text(at and b.presets[at][1] or "MANUAL", px + ph, py, { w = pw - 2 * ph, h = ph, size = letter * 1.1, colour = at and orange or "#a09a88", align = "center" })
  end

  -- the knobs
  do
    local ky, kh = y + h * 0.175, h * 0.4
    local n = #b.knobs
    local cw = (w - 2 * edge) / n
    local kw = min(cw * 0.98, kh * 0.98)
    for i, k in ipairs(b.knobs) do
      draw.widget(b.id .. "." .. k[1], x + edge + cw * (i - 0.5) - kw * 0.5, ky, kw, kh, { widget = "knob", label = k[2], dark = true })
    end
  end

  -- the choice: light keys, the one chosen raised with an orange mark under it
  do
    local id = b.id .. "." .. b.choice
    local sx, sy, sw, sh = x + w * 0.05, y + h * 0.6, w * 0.9, h * 0.115
    local n, chosen = #b.names, pick(id)
    local cw = sw / n
    draw.rect(sx, sy, sw, sh, { colour = on and "#e9e6dd" or "#b4b1a8", fill = true, round = sh * 0.14 })
    local size = min(letter, cw * 0.15)
    for i, name in ipairs(b.names) do
      local cx = sx + (i - 1) * cw
      if tap(cx, sy, cw, sh) then param.set(id, i - 1); chosen = i - 1 end
      if chosen == i - 1 then
        draw.rect(cx + 2, sy + 2, cw - 4, sh - 4, { colour = "#ffffff", fill = true, round = sh * 0.12 })
        draw.rect(cx + 2, sy + 2, cw - 4, sh - 4, { colour = "#00000040", round = sh * 0.12, thick = 1 })
        draw.rect(cx + cw * 0.3, sy + sh * 0.82, cw * 0.4, max(2, sh * 0.07), { colour = "#c8780c", fill = true })
      end
      draw.text(name, cx, sy, { w = cw, h = sh, size = size, colour = chosen == i - 1 and "#17171a" or "#5c5a55", align = "center" })
    end
  end

  -- the name, spaced out, and what it is; the LED and the footswitch, which answers a good way round it
  local fy, fr = y + h * 0.865, h * 0.075
  local big, space = min(h * 0.1, w * 0.078), min(h * 0.1, w * 0.078) * 0.92
  for i = 1, #b.name do
    draw.text(b.name:sub(i, i), x + w * 0.055 + (i - 1) * space, y + h * 0.775, { w = space, h = big * 1.2, size = big, colour = tint(cream, on and 1 or 0.65), align = "center" })
  end
  draw.text(b.about, x + w * 0.065, y + h * 0.775 + big * 1.25, { w = w * 0.5, h = letter * 1.4, size = letter * 0.95, colour = tint(cream, on and 0.75 or 0.55) })
  local fx = x + w * 0.83
  if tap(fx - w * 0.15, y + h * 0.745, w * 0.3, h * 0.24) then param.set(b.id .. ".on", on and 0 or 1) end
  local lx, lr = fx - fr * 2.1, h * 0.019
  if on then draw.rect(lx - lr, fy - lr, lr * 2, lr * 2, { colour = "#7dff6a", fill = true, round = lr, glow = lr * 1.6 })
  else draw.circle(lx, fy, lr, { colour = "#16301a", fill = true }) end
  draw.circle(lx, fy, lr * 1.35, { colour = "#000000a0", thick = max(1, lr * 0.3) })
  draw.circle(fx, fy, fr * 1.22, { colour = "#0000005a", fill = true })
  draw.circle(fx, fy, fr * 1.08, { colour = "#6e6f74", fill = true })
  draw.circle(fx, fy, fr * 0.94, { colour = "#3b3c40", thick = max(1, fr * 0.08) })
  draw.circle(fx, fy, fr * 0.78, { colour = on and "#b9bac0" or "#cfd0d5", fill = true })
  draw.circle(fx - fr * 0.18, fy - fr * 0.2, fr * 0.36, { colour = "#ffffff48", fill = true })
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  local px, py, _, pressed = draw.pointer()
  local function tap(x, y, tw, th) return pressed and px >= x and px < x + tw and py >= y and py < y + th end
  local side = min(w * 0.11, h * 0.36)
  local gap = max(8, w * 0.012)
  local bw = (w - side - 3 * gap) / 3

  draw.rect(0, 0, w, h, { colour = "#0d0d10", fill = true, round = h * 0.02 })
  -- the leads between the boxes
  for i = 1, 3 do
    local x = i * bw + (i - 1) * gap
    draw.line(x - 2, h * 0.5, x + gap + 2, h * 0.5, { colour = "#5a5e6e", thick = max(2, h * 0.012) })
  end
  for i, b in ipairs(boxes) do box(b, (i - 1) * (bw + gap), 0, bw, h, tap) end

  -- the board: how hard it is played, how much of it, and the levels
  local sx = w - side
  draw.rect(sx, 0, side, h, { colour = "#1a1b20", fill = true, round = h * 0.035 })
  draw.rect(sx + 1, 1, side - 2, h - 2, { colour = "#f0a43c70", round = h * 0.035, thick = 1.5 })
  local kh = h * 0.31
  local kw = min(side * 0.9, kh)
  draw.widget("input", sx + (side - kw) * 0.5, h * 0.03, kw, kh, { widget = "knob", label = "INPUT", dark = true })
  draw.widget("mix", sx + (side - kw) * 0.5, h * 0.36, kw, kh, { widget = "knob", label = "MIX", dark = true })
  local mw = side * 0.36
  draw.meter("in", sx + side * 0.1, h * 0.7, mw, h * 0.27, { label = "IN", dark = true })
  draw.meter("out", sx + side * 0.54, h * 0.7, mw, h * 0.27, { label = "OUT", dark = true })
end
