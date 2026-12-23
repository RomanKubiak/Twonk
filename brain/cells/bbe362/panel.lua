-- BBE 362's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels", and
-- scripture/brain/cells/bbe362.md): the unit's front - the end caps' bars thinning towards the middle,
-- CLIP A, LO CONTOUR, PROCESS, CLIP B, the red FUNCTION button and its lamp, POWER, each knob in its nine
-- dots - in GLITCH's look: neon on a night sky, everything in square pixels.
--
-- The caps' bars burn with what the unit does: how far its detector opens the high band, the left cap
-- for channel A, the right for B. Along the foot, the insert's own: INPUT, OUTPUT, the value last
-- touched, the levels. A knob is turned by dragging; two quick taps put it back.

local floor, max, min, abs, sin, cos, sqrt, rad, log = math.floor, math.max, math.min, math.abs, math.sin, math.cos, math.sqrt, math.rad, math.log

local night, white, dim = "#070714", "#f4f0ff", "#8a86b8"
local pink, cyan, blue, violet = "#ff2bd6", "#21e6ff", "#3d7dff", "#8a5bff"
local red, orange, yellow, green = "#ff2e55", "#ff8a1f", "#ffe234", "#3dff6e"

-- a colour with its alpha, in 64 steps so that each is made once
local tints = {}
local function tint(hex, a)
  local of = tints[hex]
  if not of then of = {}; tints[hex] = of end
  local k = floor((a < 0 and 0 or a > 1 and 1 or a) * 63 + 0.5)
  local t = of[k]
  if not t then t = string.format("%s%02x", hex, floor(k * 255 / 63 + 0.5)); of[k] = t end
  return t
end

-- letters of five by five pixels, a hexadecimal pair a row (GLITCH's, and the colon)
local font = {
  A = "0E111F1111", B = "1E111E111E", C = "0F1010100F", D = "1E1111111E", E = "1F101E101F", F = "1F101E1010", G = "0F1013110F",
  H = "11111F1111", I = "0E0404040E", J = "070202120C", K = "11121C1211", L = "101010101F", M = "111B151111", N = "1119151311",
  O = "0E1111110E", P = "1E111E1010", Q = "0E1115120D", R = "1E111E1211", S = "0F100E011E", T = "1F04040404", U = "111111110E",
  V = "1111110A04", W = "1111151B11", X = "110A040A11", Y = "110A040404", Z = "1F0204081F",
  ["0"] = "0E1315190E", ["1"] = "040C04040E", ["2"] = "1E010E101F", ["3"] = "1E010E011E", ["4"] = "11111F0101", ["5"] = "1F101E011E",
  ["6"] = "0E101E110E", ["7"] = "1F01020408", ["8"] = "0E110E110E", ["9"] = "0E110F010E",
  ["-"] = "00000E0000", ["+"] = "00040E0400", ["/"] = "0102040810", ["."] = "0000000004", ["%"] = "1902041013", ["<"] = "0204080402",
  [">"] = "0804020408", ["#"] = "0A1F0A1F0A", [":"] = "0004000400",
}

-- a word as the rows draw.pixels takes, and its width in pixels; kept, as most come every frame
local words, kept = {}, 0
local function word(text)
  local w = words[text]
  if w then return w[1], w[2] end
  local rows = { {}, {}, {}, {}, {} }
  local upper = text:upper()
  for i = 1, #upper do
    local glyph = font[upper:sub(i, i)]
    for r = 1, 5 do
      local bits = glyph and tonumber(glyph:sub(r * 2 - 1, r * 2), 16) or 0
      for b = 4, 0, -1 do rows[r][#rows[r] + 1] = (bits >> b) & 1 == 1 and "1" or " " end
      rows[r][#rows[r] + 1] = " "
    end
  end
  for r = 1, 5 do rows[r] = table.concat(rows[r]) end
  if kept > 500 then words, kept = {}, 0 end
  kept = kept + 1
  words[text] = { table.concat(rows, "\n"), max(1, #upper * 6 - 1) }
  return words[text][1], words[text][2]
end

-- text in x..x+w, its letters dot-sized pixels or less to fit; align -1 left, 0 centre, 1 right
local function letters(text, x, y, w, dot, colour, align, glow)
  if text == "" then return end
  local rows, wide = word(text)
  if wide * dot > w then dot = w / wide end
  if dot >= 2 then dot = floor(dot) end
  draw.pixels(rows, floor(x + (w - wide * dot) * ((align or -1) + 1) * 0.5), floor(y), dot, { colour = colour, glow = glow or 0 })
end

local px, py, down, pressed = -1, -1, false, false
local s, ox, oy = 1, 0, 0              -- the drawing's unit in pixels, and where it begins
local frame = 0
local touched = nil                    -- the value last taken hold of: shown large
local grab = nil                       -- the bar dragged: { id, x, value, moved }
local last = { id = "", at = -100 }    -- the last control tapped, and when
local infos = {}
local function infoOf(id)
  if not infos[id] then infos[id] = param.info(id) end
  return infos[id]
end
local function pick(id) return floor(param.get(id) + 0.5) end
local function share(k)                -- 0..1, the same for the same k
  local x = sin(k * 12.9898) * 43758.5453
  return x - floor(x)
end

-- the drawing's own coordinates, W by H, fitted to what there is
local function rect(x, y, w, h, o)
  if o.thick then o.thick = max(1, o.thick * s) end
  if o.glow then o.glow = o.glow * s end
  draw.rect(ox + x * s, oy + y * s, w * s, h * s, o)
end
local function line(x1, y1, x2, y2, colour, thick, glow)
  draw.line(ox + x1 * s, oy + y1 * s, ox + x2 * s, oy + y2 * s, { colour = colour, thick = max(1, (thick or 2) * s), glow = (glow or 0) * s })
end
-- text in x..x+w, its middle at y
local function write(text, x, y, w, dot, colour, align, glow)
  local d = max(2, floor(dot * s + 0.5))   -- never one: letters five pixels high cannot be read
  letters(text, ox + x * s, oy + y * s - 2.5 * d, w * s, d, colour, align, (glow or 0) * s)
end
local function over(x, y, w, h) return px >= ox + x * s and px < ox + (x + w) * s and py >= oy + y * s and py < oy + (y + h) * s end
local function tap(x, y, w, h) return pressed and over(x, y, w, h) end

local function box(x, y, w, h, c, lit)
  rect(x, y, w, h, { colour = tint("#0c0a22", 0.80), fill = true })
  if lit then rect(x, y, w, h, { colour = tint(c, 0.30), fill = true, glow = 10 }) end
  rect(x, y, w, h, { colour = tint(c, lit and 1 or 0.55), thick = 2 })
end
-- a switch of two: its name over what it is set to; a tap turns it over
local function switch(id, name, x, y, w, h, c, first, second, alpha)
  local on = pick(id) == 1
  if tap(x, y, w, h) then param.set(id, on and 0 or 1); on = not on; touched = id end
  local a = alpha or 1
  rect(x, y, w, h, { colour = tint("#0c0a22", 0.80), fill = true })
  if on then rect(x, y, w, h, { colour = tint(c, 0.28 * a), fill = true, glow = 8 * a }) end
  rect(x, y, w, h, { colour = tint(c, (on and 1 or 0.5) * a), thick = 2 })
  write(name, x + 6, y + h * 0.28, w - 12, 2, tint(c, 0.95 * a), 0)
  write(on and second or first, x + 6, y + h * 0.70, w - 12, 2.5, tint(white, (on and 1 or 0.75) * a), 0)
end

-- a level in cells, -60..0 dB
local function ladder(id, name, x, y, w, c)
  local t = max(0, min(1, 1 + log(max(meter.get(id), 1e-5), 10) / 3))
  write(name, x, y + 8, 48, 2, tint(c, 0.95), -1)
  local n, from = 24, x + 54
  local cw = (w - 54) / n
  for k = 0, n - 1 do
    local lit = (k + 0.5) / n <= t
    rect(from + k * cw, y, cw - 3, 16, { colour = tint(k > 21 and red or k > 17 and yellow or green, lit and 0.95 or 0.13), fill = true })
  end
end

-- a bar: dragged sideways, its whole width its whole range; two quick taps put it back
local function bar(id, x, y, w, h, c)
  local info, v = infoOf(id), param.get(id)
  local held = grab and grab.id == id
  write(info.label, x, y + 9, w * 0.5, 2.5, held and white or c)
  write(param.text(id), x + w * 0.45, y + 9, w * 0.55, 2.5, white, 1)
  local n, by, bh = 24, y + 26, h - 30
  local t = (v - info.min) / (info.max - info.min)
  local zero = info.min < 0 and -info.min / (info.max - info.min) or 0
  for i = 0, n - 1 do
    local at = (i + 0.5) / n
    local lit = at >= min(zero, t) and at <= max(zero, t)
    rect(x + i * w / n, by, w / n - 3, bh, { colour = tint(c, lit and (held and 1 or 0.85) or 0.13), fill = true, glow = lit and i % 2 == 0 and 5 or 0 })
  end
  rect(x + t * (w - 5), by - 3, 5, bh + 6, { colour = white, fill = true })
  if tap(x, y, w, h) then
    touched = id
    if last.id == id and frame - last.at < 25 then param.set(id, info.default); last.at = -100
    else grab = { id = id, x = px, value = v, moved = false }; last.id, last.at = id, frame end
  elseif held and down then
    if abs(px - grab.x) > 4 then grab.moved = true end
    if grab.moved then
      last.at = -100
      local to = max(info.min, min(info.max, grab.value + (px - grab.x) / (w * s) * (info.max - info.min)))
      if to ~= v then param.set(id, to) end
    end
  end
end

-- a knob of square pixels, the core's own under it doing the dragging: `marks` lamps round it over
-- `sweep` degrees each way, lit up to where it stands, and a pointer; two quick taps put it back
local function knob(id, x, y, r, c, marks, sweep, alpha)
  if tap(x - r * 1.35, y - r * 1.35, r * 2.7, r * 2.7) then
    touched = id
    if last.id == id and frame - last.at < 25 then param.set(id, infoOf(id).default); last.at = -100
    else last.id, last.at = id, frame end
  end
  draw.knob(id, ox + x * s, oy + y * s, r * s, { band = "#00000000", cap = "#00000000", colour = "#00000000" })
  local info, a = infoOf(id), alpha or 1
  local t = (param.get(id) - info.min) / (info.max - info.min)
  local p = r / 7   -- a pixel of its cap, fifteen across
  for j = -7, 7 do   -- the cap, a row at a time
    local half = floor(sqrt(56 - j * j) + 0.5)
    rect(x - (half + 0.5) * p, y + (j - 0.5) * p, (2 * half + 1) * p, p + 0.6, { colour = tint(c, (abs(j) == 7 and 0.85 or 0.20 + 0.14 * (7 - j) / 14) * a), fill = true })
    if abs(j) < 7 then
      for _, side in ipairs({ -1, 1 }) do rect(x + (side * half - 0.5) * p, y + (j - 0.5) * p, p, p + 0.6, { colour = tint(c, 0.85 * a), fill = true }) end
    end
  end
  for i = 0, marks - 1 do
    local at = i / (marks - 1)
    local angle = rad(-sweep + 2 * sweep * at)
    local on = at <= t + 1e-6
    local size = p * 0.95
    rect(x + sin(angle) * r * 1.34 - size / 2, y - cos(angle) * r * 1.34 - size / 2, size, size,
      { colour = tint(on and c or dim, (on and 1 or 0.40) * a), fill = true, glow = on and 5 * a or 0 })
  end
  local angle = rad(-sweep + 2 * sweep * t)
  for i = 2, 6 do   -- the pointer
    rect(x + sin(angle) * i * p - p * 0.6, y - cos(angle) * i * p - p * 0.6, p * 1.2, p * 1.2, { colour = tint(white, a), fill = true, glow = i > 4 and 5 * a or 0 })
  end
end

-- the night, the sun's grid at the foot, and streaks that burn with `heat`
local function sky(w, h, heat, colours)
  draw.rect(0, 0, w, h, { colour = night, fill = true })
  local horizon = h * 0.62
  for i = 0, 8 do
    local y = horizon + (h - horizon) * (i / 8) ^ 2
    draw.line(0, y, w, y, { colour = tint(pink, 0.10 + 0.012 * i), thick = 1 })
  end
  for i = -12, 12 do draw.line(w * 0.5 + i * w * 0.035, horizon, w * 0.5 + i * w * 0.16, h, { colour = tint(pink, 0.13), thick = 1 }) end
  for k = 1, 12 do
    local x, y, long = w * share(k + 40), h * (0.1 + 0.95 * share(k + 60)), h * (0.12 + 0.4 * share(k + 20))
    draw.line(x, y, x + long * 0.6, y - long, { colour = tint(colours[k % #colours + 1], 0.16 + 0.6 * heat * share(k + 7)), thick = max(1, s * (1 + 3 * share(k + 80))), glow = 8 * s * (0.5 + heat) })
  end
end
-- the name, torn in two colours as `heat` rises
local function title(text, x, y, w, dot, heat)
  local tear = heat > 0.1 and floor(heat * 5 * (share(floor(frame / 3) % 17) - 0.4)) * 3 or 0
  write(text, x - 3 - tear, y, w, dot, tint(pink, 0.9), -1, 10)
  write(text, x + 3 + tear, y + 2, w, dot, tint(cyan, 0.8), -1)
  write(text, x, y, w, dot, white, -1)
end
-- the last value touched, large
local function readout(x, y, w, h, c, idle)
  box(x, y, w, h, c, false)
  if touched then
    local side = touched:match("^([ab])%.")
    write((side and side:upper() .. " " or "") .. infoOf(touched).label, x + 12, y + 17, w - 24, 2.5, c, -1)
    write(param.text(touched), x + 12, y + h - 24, w - 24, 4.5, white, -1, 5)
  else write(idle, x + 12, y + h * 0.5, w - 24, 2.5, tint(dim, 0.9), 0) end
end
local function begin(w, h, W, H)
  frame = frame + 1
  local x, y, d, p = draw.pointer()
  px, py, down, pressed = x or -1, y or -1, d or false, p or false
  if not down then grab = nil end
  s = min(w / W, h / H)
  ox, oy = (w - W * s) * 0.5, (h - H * s) * 0.5
end
local function scanlines(w, h)
  local shade = { colour = "#00000040" }
  for y = 0, h, max(4, floor(5 * s)) do draw.line(0, y, w, y, shade) end   -- an old tube's lines
end

local W, H = 1500, 440
local heat = 0

-- an end cap: sixteen bars, thick at the plate's end and thin inside, ending on a stair, lit with `high`
local function cap(x, w, mirrored, high)
  for i = 0, 15 do
    local long = w * (i < 6 and 1 or i < 9 and 0.94 or 0.86)
    local n = 14
    for k = 0, n - 1 do
      local u = k / n
      local thick = 17 * (0.80 - 0.68 * u)
      local at = mirrored and x + w - long * (u + 1 / n) or x + long * u
      local burn = max(0, min(1, high * 1.5 - u * 0.9))
      local c = burn > 0.55 and cyan or blue
      rect(at, 14 + i * 18.4 + (17 - thick) * 0.5, long / n - 2, thick, { colour = tint(c, 0.42 + 0.58 * burn), fill = true, glow = burn > 0.4 and k % 3 == 0 and 7 * burn or 0 })
    end
  end
end
local function lamp(x, y, name, side)
  local on = min(1, meter.get("clip." .. side))
  write("CLIP", x - 40, y - 34, 80, 2, tint(dim, 1), 0)
  rect(x - 13, y - 13, 26, 26, { colour = tint(red, 0.16 + 0.84 * on), fill = true, glow = 14 * on })
  rect(x - 13, y - 13, 26, 26, { colour = tint(red, 0.7), thick = 2 })
  write(name, x - 20, y + 34, 40, 3, white, 0)
end
local function dial(id, name, x, y, c)
  knob(id, x, y, 70, c, 9, 120)
  write("MIN", x - 112, y + 72, 50, 2, tint(dim, 1), 0)
  write("MAX", x + 62, y + 72, 50, 2, tint(dim, 1), 0)
  write(param.text(id), x - 40, y + 92, 80, 3, white, 0)
  write(name, x - 110, y + 132, 220, 3, c, 0, 4)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  local rail = meter.get("rail")
  local ha, hb = min(1, meter.get("high.a")), min(1, meter.get("high.b"))
  local works = pick("function") == 1 and param.get("process") or 0
  heat = max(max(ha, hb) * works, heat * 0.92)
  sky(w, h, heat, { cyan, blue, pink })
  rect(6, 6, W - 12, 304, { colour = tint("#0a0918", 0.86), fill = true })
  cap(12, 270, false, ha * works)
  cap(W - 282, 270, true, hb * works)
  rect(6, 6, W - 12, 304, { colour = tint(cyan, 0.6), thick = 2 })
  -- the caps' lettering
  rect(24, 104, 206, 104, { colour = tint(night, 0.88), fill = true })
  title("362", 40, 136, 180, 9, heat)
  write("SONIC MAXIMIZER", 34, 188, 188, 2, white, 0)
  rect(W - 224, 112, 180, 84, { colour = tint(night, 0.88), fill = true })
  title("BBE", W - 210, 154, 160, 9, heat)
  -- the plate, in the unit's order
  lamp(352, 142, "A", "a")
  dial("lo", "LO CONTOUR", 500, 130, green)
  dial("process", "PROCESS", 752, 130, cyan)
  lamp(900, 142, "B", "b")
  -- FUNCTION: in, the process, its lamp green; out, bypassed, red
  local inside = pick("function") == 1
  if tap(950, 40, 130, 250) then param.set("function", inside and 0 or 1); touched = "function" end
  local fc = inside and green or red
  rect(1002, 52, 26, 26, { colour = tint(fc, 0.15 + 0.85 * rail), fill = true, glow = 14 * rail })
  local size = inside and 72 or 84   -- pushed in, it stands lower
  rect(1015 - 46, 104, 92, 92, { colour = tint(red, 0.7), thick = 2 })
  rect(1015 - size / 2, 150 - size / 2, size, size, { colour = tint(red, inside and 0.95 or 0.45), fill = true, glow = inside and 10 or 0 })
  write(inside and "IN" or "OUT", 1015 - 40, 150, 80, 3, white, 0)
  write(inside and "PROCESS" or "BYPASS", 1015 - 62, 222, 124, 2, tint(dim, 1), 0)
  write("FUNCTION", 1015 - 66, 262, 132, 2.5, tint(red, 0.95), 0, 4)
  -- POWER, a rocker, lit as long as the rails stand
  local on = pick("power") == 1
  if tap(1096, 40, 112, 250) then param.set("power", on and 0 or 1); touched = "power" end
  rect(1108, 88, 88, 124, { colour = "#05050f", fill = true })
  rect(1108, 88, 88, 124, { colour = tint(orange, 0.7), thick = 2 })
  rect(1116, on and 96 or 152, 72, 52, { colour = tint(orange, 0.25 + 0.7 * rail), fill = true, glow = 12 * rail })
  write(on and "ON" or "OFF", 1116, on and 122 or 178, 72, 3, white, 0)
  write("POWER", 1096, 262, 112, 2.5, tint(orange, 0.95), 0, 4)
  -- the rule under it all, a tick up at each control
  line(352, 298, 1152, 298, tint(dim, 0.6), 2)
  for _, x in ipairs({ 352, 500, 752, 900, 1015, 1152 }) do line(x, 288, x, 298, tint(dim, 0.6), 2) end
  -- the insert's own
  local y = 322
  box(6, y, 720, 108, violet, false)
  bar("input", 22, y + 8, 332, 92, cyan)
  bar("output", 378, y + 8, 332, 92, pink)
  readout(738, y, 360, 108, cyan, "TURN A KNOB")
  box(1110, y, W - 1116, 108, green, false)
  ladder("in", "IN", 1124, y + 28, W - 1144, cyan)
  ladder("out", "OUT", 1124, y + 64, W - 1144, pink)
  scanlines(w, h)
end
