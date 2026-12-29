-- 3630's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels", and
-- scripture/brain/cells/comp3630.md): the front of the Alesis unit - two channels side by side, each its
-- knobs in the unit's order under boxed legends, its switches, its GAIN REDUCTION and INPUT/OUTPUT
-- ladders and the gate's two lamps - in GLITCH's look: neon on a night sky, everything in square pixels.
--
-- With STEREO LINK channel A is the master and B's controls are dark, for they do nothing then. Along the
-- foot, the insert's own: INPUT, MIX, the value last touched, the levels. A knob is turned by dragging;
-- two quick taps put it back; a switch flips at a tap.

-- Its rack strip, on the kits in front of this file (src/CELLS/runtime/rack.lua); the full view below has its own
-- drawing and hides their names with its own.
do
  local side = "a"      -- the channel the knobs are for, while the two are not linked
  local function lamps(x, y, w, lit, c, name, falling)
    write(name, x, y + 10, 46, 2, white, -1)
    local each = (w - 50) / 12
    for i = 1, 12 do
      local on = max(0, min(1, lit - (falling and 12 - i or i - 1)))
      local colour = falling and red or i > 9 and red or i > 6 and yellow or c
      rect(x + 50 + (i - 1) * each, y, each - 4, 20, { colour = tint(colour, 0.15 + 0.85 * on), fill = true, glow = 7 * on })
    end
  end
  function onRack(w, h)
    front(w, h, cyan, "pins", function()
      camo(191, 0, 130, 420, 120, violet, 1)
      logo("3630", 24, 40, 270, 80, "ghost", hot, cyan)
      tag("COMPRESSOR, LIMITER, GATE", 26, 132, 270, 14, white)
      local linked = at("link") == 1
      if linked then side = "a" end
      flip("link", 26, 184, 104, 42, green, "LINK", { "DUAL", "LINKED" })
      for i, c in ipairs({ "a", "b" }) do
        local x, lit = 146 + (i - 1) * 62, side == c or linked
        if tap(x, 184, 56, 42) and not linked then side = c lit = true end
        rect(x, 184, 56, 42, { colour = lit and tint(i == 1 and cyan or hot, 0.92) or "#1d1a24", fill = true, glow = lit and 7 or 0 })
        rect(x, 184, 56, 42, { colour = lit and white or "#55505f", thick = 1.5 })
        write(c:upper(), x, 205, 56, 3, lit and coal or white, 0)
      end
      frameOf(336, 40, 320, 176, cyan)
      for i, c in ipairs({ "a", "b" }) do
        local y = 46 + (i - 1) * 86
        write(i == 1 and "A" or "B", 346, y + 30, 20, 3, i == 1 and cyan or hot, -1)
        lamps(376, y + 8, 270, meter.get("gr." .. c), green, "GR", true)
        lamps(376, y + 40, 270, meter.get("io." .. c), green, at(c .. ".meter") == 1 and "IN" or "OUT", false)
      end
      local function of(id) return side .. "." .. id end
      row({ of("thresh"), of("ratio"), of("attack"), of("release"), of("output") }, 726, 128, 100, 35, { cyan, violet, green, yellow, hot }, { "THRESHOLD", "RATIO", "ATTACK", "RELEASE", "OUTPUT" })
      row({ of("gate"), of("rate") }, 1230, 128, 96, 31, orange, { "GATE", "GATE RATE" })
      flip(of("knee"), 1384, 56, 72, 46, yellow, "KNEE", { "SOFT", "HARD" })
      flip(of("detector"), 1384, 150, 72, 46, green, "DETECT", { "RMS", "PEAK" })
      flip(of("bypass"), 1470, 56, 72, 46, red, "BYPASS")
      flip("power", 1470, 150, 72, 46, red, "POWER")
      kn("mix", 1594, 128, 31, white)
    end)
  end
end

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

local W, H = 1500, 660
local knobs = { { "thresh", "THRESHOLD", cyan }, { "ratio", "RATIO", violet }, { "attack", "ATTACK", green }, { "release", "RELEASE", yellow }, { "output", "OUTPUT", pink } }
local ioColours = { green, green, green, green, green, green, yellow, yellow, yellow, red, red, red }
local grNumbers = { "30", "25", "20", "15", "12", "9", "6", "5", "4", "3", "2", "1" }
local ioNumbers = { "-30", "-25", "-20", "-15", "-10", "-6", "-4", "-2", "0", "+2", "+4", "+6" }
local heat = 0

-- a legend as the unit prints them: dark letters in a lit box
local function legend(text, x, y, w, c, a)
  rect(x, y, w, 22, { colour = tint(c, 0.85 * a), fill = true, glow = 4 * a })
  write(text, x + 4, y + 11, w - 8, 2, a < 0.6 and tint(white, 0.7) or night, 0)
end
-- twelve lamps: `lit` of them, from the left, or (the reduction's) from the right
local function lamps(x, y, w, lit, colours, numbers, fromRight, name, c)
  rect(x, y, w, 34, { colour = "#05050f", fill = true })
  rect(x, y, w, 34, { colour = tint(c, 0.45), thick = 1.5 })
  local each = (w - 8) / 12
  for i = 1, 12 do
    local on = max(0, min(1, lit - (fromRight and 12 - i or i - 1)))
    local colour = colours[i]
    rect(x + 4 + (i - 1) * each + 3, y + 7, each - 6, 20, { colour = tint(colour, 0.14 + 0.86 * on), fill = true, glow = on > 0.3 and 9 * on or 0 })
    if i % 2 == (fromRight and 0 or 1) then write(numbers[i], x + 4 + (i - 1.5) * each, y + 46, each * 2, 2, tint(dim, 1), 0) end
  end
  write(name, x, y + 64, w, 2, tint(c, 0.95), 0)
end

local function channel(side, x, y)
  local w, h = 676, 426
  local slave = side == "b" and pick("link") == 1
  local rail = meter.get("rail")
  local a = slave and 0.32 or 1
  box(x, y, w, h, side == "a" and cyan or pink, false)
  local each = (w - 24) / 5
  for i, k in ipairs(knobs) do
    local kx = x + 12 + (i - 1) * each
    legend(k[2], kx + 3, y + 12, each - 6, k[3], a)
    knob(side .. "." .. k[1], kx + each * 0.5, y + 96, 40, k[3], 21, 150, a)
    write(param.text(side .. "." .. k[1]), kx + 2, y + 162, each - 4, 2.5, tint(white, a), 0)
    if i > 1 then line(kx, y + 14, kx, y + 172, tint(dim, 0.35), 1) end
  end
  -- the gate, then the four switches where the unit has them: PEAK, KNEE over INPUT, BYPASS
  local gy = y + 188
  for i, k in ipairs({ { "gate", "GATE THR", orange }, { "rate", "GATE RATE", orange } }) do
    local kx = x + 12 + (i - 1) * each
    legend(k[2], kx + 3, gy, each - 6, k[3], a)
    knob(side .. "." .. k[1], kx + each * 0.5, gy + 72, 31, k[3], 15, 150, a)
    write(param.text(side .. "." .. k[1]), kx + 2, gy + 126, each - 4, 2.5, tint(white, a), 0)
  end
  local sx, sw = x + 12 + 2 * each + 10, (3 * each - 20) / 2
  switch(side .. ".detector", "DETECTOR", sx, gy, sw, 58, green, "RMS", "PEAK", a)
  switch(side .. ".knee", "KNEE", sx + sw + 10, gy, sw, 58, yellow, "SOFT", "HARD", a)
  switch(side .. ".meter", "DISPLAY", sx, gy + 68, sw, 58, violet, "OUTPUT", "INPUT")   -- each its own, linked or not
  switch(side .. ".bypass", "COMP / BYPASS", sx + sw + 10, gy + 68, sw, 58, red, "COMP", "BYPASS", a)
  if slave then
    rect(x + 180, y + 78, w - 360, 36, { colour = tint(night, 0.92), fill = true })
    rect(x + 180, y + 78, w - 360, 36, { colour = tint(green, 0.9), thick = 2, glow = 6 })
    write("LINKED: A IS MASTER", x + 188, y + 96, w - 376, 2.5, green, 0)
  end
  -- the lamps
  local ly, lw = y + 338, (w - 24) * 0.42
  local reds = {}
  for i = 1, 12 do reds[i] = red end
  lamps(x + 12, ly, lw, meter.get("gr." .. side), reds, grNumbers, true, "GAIN REDUCTION DB", red)
  lamps(x + 20 + lw, ly, lw, meter.get("io." .. side), ioColours, ioNumbers, false, pick(side .. ".meter") == 1 and "INPUT DB" or "OUTPUT DB", green)
  local gx = x + 28 + 2 * lw
  local gw = x + w - 12 - gx
  for i, l in ipairs({ { "open.", "OPEN", green }, { "close.", "SHUT", red } }) do
    local on = min(1, meter.get(l[1] .. side))
    local at = gx + (i - 1) * gw * 0.5
    rect(at + 3, ly + 5, gw * 0.5 - 6, 24, { colour = tint(l[3], 0.14 + 0.86 * on), fill = true, glow = on > 0.3 and 9 * on or 0 })
    write(l[2], at, ly + 46, gw * 0.5, 2, tint(dim, 1), 0)
  end
  write("GATE", gx, ly + 64, gw, 2, tint(orange, 0.95), 0)
  write(side:upper(), x + w - 34, y + h - 14, 26, 3, tint(side == "a" and cyan or pink, 0.4 + 0.6 * rail), 1)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  local rail = meter.get("rail")
  local squeeze = min(1, max(meter.get("gr.a"), meter.get("gr.b")) / 10)
  heat = max(squeeze, heat * 0.9)
  sky(w, h, heat, { pink, cyan, violet, red })
  -- the rack's ears
  for _, x in ipairs({ 6, W - 40 }) do
    rect(x, 6, 34, H - 12, { colour = tint("#0c0a22", 0.9), fill = true })
    rect(x, 6, 34, H - 12, { colour = tint(violet, 0.6), thick = 2 })
    for _, y in ipairs({ 40, H - 62 }) do rect(x + 6, y, 22, 14, { colour = tint(violet, 0.8), thick = 2 }) end
  end
  -- the head
  title("3630", 58, 42, 190, 8, heat)
  write("DUAL CHANNEL COMPRESSOR", 268, 30, 330, 2, tint(dim, 1), -1)
  write("LIMITER WITH GATE", 268, 54, 330, 2, tint(dim, 1), -1)
  switch("link", "STEREO LINK", 610, 10, 196, 62, green, "DUAL MONO", "A IS MASTER")
  switch("sidechain", "SIDECHAIN", 818, 10, 196, 62, cyan, "INTERNAL", "EXTERNAL")
  switch("level", "LEVEL", 1026, 10, 196, 62, yellow, "+4 DBU", "-10 DBV")
  -- POWER, the rocker: its lamp goes as the rails do
  local on = pick("power") == 1
  if tap(1234, 10, 212, 62) then param.set("power", on and 0 or 1); touched = "power" end
  box(1234, 10, 212, 62, red, false)
  rect(1240, 16, 100, 50, { colour = tint(red, 0.10 + 0.75 * rail), fill = true, glow = 12 * rail })
  write(on and "ON" or "OFF", 1240, 41, 100, 3, white, 0)
  write("POWER", 1346, 41, 94, 2.5, tint(red, 0.95), 0)
  channel("a", 58, 88)
  channel("b", 766, 88)
  -- the insert's own
  local y = 528
  box(58, y, 676, 118, violet, false)
  bar("input", 74, y + 10, 310, 98, cyan)
  bar("mix", 408, y + 10, 310, 98, pink)
  readout(766, y, 330, 118, cyan, "TURN A KNOB")
  box(1108, y, 334, 118, green, false)
  ladder("in", "IN", 1122, y + 32, 306, cyan)
  ladder("out", "OUT", 1122, y + 70, 306, pink)
  scanlines(w, h)
end
