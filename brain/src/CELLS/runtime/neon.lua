-- The neon panels' kit: GLITCH's look - a night sky, everything in square pixels, five by five letters -
-- as functions a cell's panel.lua finds in front of it (twonk_cell's LIB, brain/CMakeLists.txt). The
-- drawing's own coordinates are W by H, fitted to the room there is by begin(). What is dragged is a value
-- of the cell's: one that follows the program (cell::addFollowing) is shown where it stands, is lit once
-- it is changed, and goes back to the program with two quick taps.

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
  ["("] = "0408080804", [")"] = "0402020204", ["="] = "000E000E00", ["'"] = "0404000000", ["!"] = "0404040004", ["&"] = "0C120C150E", ["~"] = "0008150200",
  ["*"] = "150E1F0E15", ["_"] = "000000001F", ["?"] = "0E11060004", [","] = "0000000408",
  ["|"] = "0404040404", ["\2"] = "070414140C", ["\3"] = "0C020C100E",   -- the root, the small two
  ["\1"] = "071E081E07",               -- the euro sign: word() has it as one character
}

-- a word as the rows draw.pixels takes, and its width in pixels; kept, as most come every frame
local words, kept = {}, 0
local function word(text)
  local w = words[text]
  if w then return w[1], w[2] end
  local rows = { {}, {}, {}, {}, {} }
  local upper = text:gsub("€", "\1"):gsub("√", "\2"):gsub("²", "\3"):upper()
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
-- where a value stands, its own range, and whether the user has it rather than the program
local ranges = {}                      -- id -> { low, high, curve, true for one that follows and is no whole number }: set by the panel; curve > 1 opens up the low end, "log" for hertz
local function rangeOf(id)
  local info, r = infoOf(id), ranges[id]
  local low = info.follows and info.min + 1 or info.min
  return r and r[1] or low, r and r[2] or info.max, r and r[3] or 1
end
local function changed(id) local info = infoOf(id); return info.follows and param.get(id) > info.min + 0.5 end
local function shareOf(id)             -- 0..1 of its range
  local low, high, curve = rangeOf(id)
  local v = max(low, min(high, param.at(id)))
  if high <= low then return 0 end
  if curve == "log" then return log(v / low) / log(high / low) end
  return ((v - low) / (high - low)) ^ (1 / curve)
end
local function place(id, t)            -- set to 0..1 of its range
  local info = infoOf(id)
  local low, high, curve = rangeOf(id)
  t = max(0, min(1, t))
  local v = curve == "log" and low * (high / low) ^ t or low + (high - low) * t ^ curve
  if info.follows and not (ranges[id] and ranges[id][4]) or info.kind == "option" then v = floor(v + 0.5) end
  if v ~= param.get(id) then param.set(id, v) end
end
local function letGo(id) param.set(id, infoOf(id).default) end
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
-- every finger on the panel has a grab of its own. `px, py, down, pressed, grab` are the first one's, until a tap or a
-- drag of another is found: then that one's, up to the next question
-- (one table: a chunk has room for 200 locals, and the 99€ rack's has them all)
local hands = {
  touches = {},   -- { id, x, y, pressed } each
  grabs = {},     -- by a finger's id
  keys = {},      -- by id: those that went down on the keys
  at = 1,         -- which of `touches` the five are about
  one = false,    -- a panel whose drags are its own sets it: one finger for all but the keys, the first that is not on them
  lead = nil,     -- that finger's id
}
function hands.use(i)
  local touches, grabs = hands.touches, hands.grabs
  if hands.one or i == hands.at or not touches[i] then return end
  grabs[touches[hands.at][1]] = grab
  hands.at = i
  local t = touches[i]
  px, py, pressed, down, grab = t[2], t[3], t[4], true, grabs[t[1]]
end
local function tap(x, y, w, h)
  local touches = hands.touches
  if hands.one or #touches < 2 then return pressed and over(x, y, w, h) end
  for i = 1, #touches do
    local t = touches[i]
    if t[4] and t[2] >= ox + x * s and t[2] < ox + (x + w) * s and t[3] >= oy + y * s and t[3] < oy + (y + h) * s then hands.use(i) return true end
  end
  hands.use(1)
  return false
end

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

-- took hold of: a drag on this control began now, or two quick taps let it go
local function seize(id, x, y, w, h)
  if not tap(x, y, w, h) then return false end
  touched = id
  if last.id == id and frame - last.at < 25 then letGo(id); last.at = -100
  else grab = { id = id, x = px, y = py, value = shareOf(id), moved = false }; last.id, last.at = id, frame end
  return true
end
local function held(id)
  if down and grab and grab.id == id then return true end
  for i = 1, hands.one and 0 or #hands.touches do
    local g = i ~= hands.at and hands.grabs[hands.touches[i][1]]
    if g and g.id == id then hands.use(i) return true end
  end
  hands.use(1)
  return false
end
-- how far it was dragged, in the drawing's units; nil before it has moved
local function dragged()
  if not grab.moved and abs(px - grab.x) + abs(py - grab.y) > 5 * s then grab.moved = true; last.at = -100 end
  if grab.moved then return (px - grab.x) / s, (py - grab.y) / s end
end

-- a bar: dragged sideways, its whole width its whole range
local function bar(id, x, y, w, h, c, name)
  seize(id, x, y, w, h)
  local mine = held(id)
  if mine then local dx = dragged(); if dx then place(id, grab.value + dx / w) end end
  write(name or infoOf(id).label, x, y + 9, w * 0.45, 2, mine and white or c)
  write(param.text(id), x + w * 0.42, y + 9, w * 0.58, 2, white, 1)
  local n, by, bh = 18, y + 24, h - 28
  local info, t = infoOf(id), shareOf(id)
  local zero = info.min < 0 and not info.follows and -info.min / (info.max - info.min) or 0
  for i = 0, n - 1 do
    local at = (i + 0.5) / n
    local lit = at >= min(zero, t) and at <= max(zero, t)
    rect(x + i * w / n, by, w / n - 3, bh, { colour = tint(c, lit and (mine and 1 or 0.85) or 0.13), fill = true })
  end
  rect(x + t * (w - 5), by - 3, 5, bh + 6, { colour = white, fill = true })
end

-- a knob of square pixels: turned by dragging up or right
local function knob(id, x, y, r, c, alpha)
  seize(id, x - r * 1.45, y - r * 1.45, r * 2.9, r * 2.9)
  local mine = held(id)
  if mine then local dx, dy = dragged(); if dx then place(id, grab.value + (dx - dy) / 320) end end
  local a, t, own = alpha or 1, shareOf(id), not infoOf(id).follows or changed(id)
  local p = r / 7   -- a pixel of its cap, fifteen across
  for j = -7, 7 do  -- the cap, a row at a time
    local half = floor(sqrt(56 - j * j) + 0.5)
    rect(x - (half + 0.5) * p, y + (j - 0.5) * p, (2 * half + 1) * p, p + 0.6, { colour = tint(c, (abs(j) == 7 and 0.85 or (own and 0.24 or 0.10) + 0.14 * (7 - j) / 14) * a), fill = true })
    if abs(j) < 7 then
      for side = -1, 1, 2 do rect(x + (side * half - 0.5) * p, y + (j - 0.5) * p, p, p + 0.6, { colour = tint(c, (own and 0.95 or 0.6) * a), fill = true }) end
    end
  end
  for i = 0, 14 do
    local at = i / 14
    local angle = rad(-150 + 300 * at)
    local on = at <= t + 1e-6
    rect(x + sin(angle) * r * 1.34 - p / 2, y - cos(angle) * r * 1.34 - p / 2, p, p, { colour = tint(on and c or dim, (on and 1 or 0.35) * a), fill = true, glow = on and own and 4 * a or 0 })
  end
  local angle = rad(-150 + 300 * t)
  for i = 2, 6, 2 do   -- the pointer
    rect(x + sin(angle) * i * p - p * 0.7, y - cos(angle) * i * p - p * 0.7, p * 1.4, p * 1.4, { colour = tint(mine and white or "#dcd6ff", a), fill = true })
  end
end
-- a knob with its name in a lit box over it and its value under it, in a cell w by h
local function dial(id, x, y, w, h, c, name)
  local r = min(w / 3.1, (h - 52) / 2.9)
  local own = changed(id)
  rect(x + 3, y, w - 6, 20, { colour = tint(c, own and 0.95 or 0.45), fill = true, glow = own and 5 or 0 })
  write(name or infoOf(id).label, x + 6, y + 10, w - 12, 2, own and night or white, 0)
  knob(id, x + w / 2, y + 26 + r * 1.42, r, c)
  write(param.text(id), x + 2, y + h - 12, w - 4, 2, white, 0)
end
-- dials in rows: as many across as gives them the most room
local function dials(ids, x, y, w, h, c)
  local n = #ids
  if n == 0 then return end
  local rows = (n > 4 and h > 230) and 2 or 1
  if n > 14 then rows = 3 end
  local across = math.ceil(n / rows)
  local cw, ch = min(w / across, 190), (h - (rows - 1) * 8) / rows
  for i, id in ipairs(ids) do
    local row, col = (i - 1) // across, (i - 1) % across
    dial(id, x + col * cw, y + row * (ch + 8), cw, ch, type(c) == "function" and c(id) or c)
  end
end
-- one of a few, all in sight: `names` for its values from `first`; a tap picks, a tap on the lit one lets it go
local function choice(id, x, y, w, h, c, names, first, name)
  first = first or 0
  local v, own = floor(param.at(id) + 0.5), changed(id)
  write(name or infoOf(id).label, x + 2, y + 7, w - 4, 2, tint(c, 0.95), -1)
  if own then rect(x + w - 10, y + 3, 7, 7, { colour = c, fill = true, glow = 4 }) end
  local each = w / #names
  for i, text in ipairs(names) do
    local value, bx = first + i - 1, x + (i - 1) * each
    local lit = v == value
    if tap(bx, y + 16, each, h - 16) then
      touched = id
      if lit and own then letGo(id) else param.set(id, value) end
    end
    rect(bx + 1, y + 16, each - 3, h - 16, { colour = lit and tint(c, 0.85) or tint("#0c0a22", 0.85), fill = true, glow = lit and 6 or 0 })
    rect(bx + 1, y + 16, each - 3, h - 16, { colour = tint(c, lit and 1 or 0.45), thick = 1.5 })
    write(text, bx + 4, y + 16 + (h - 16) / 2, each - 8, 2, lit and night or tint(white, 0.85), 0)
  end
end
-- choices side by side, each as wide as its names ask: { id, names, colour, first, name }
local function choices(list, x, y, w, h)
  local all = 0
  for _, o in ipairs(list) do all = all + #o[2] end
  local each = min(150, (w - (#list - 1) * 14) / max(1, all))
  for _, o in ipairs(list) do
    choice(o[1], x, y, each * #o[2], h, o[3], o[2], o[4], o[5])
    x = x + each * #o[2] + 14
  end
end
-- a fader standing up, dragged up and down; from the middle, or from its 0 if it has one, where `middle` says
local function fader(id, x, y, w, h, c, name, middle)
  seize(id, x, y, w, h)
  local mine = held(id)
  if mine then local dx, dy = dragged(); if dy then place(id, grab.value - dy / (h - 60)) end end
  local t, own, n, top, tall = shareOf(id), changed(id) or not infoOf(id).follows, 14, y + 24, h - 52
  local info, zero = infoOf(id), 0.5
  if not info.follows and not ranges[id] and info.min < 0 and info.max > 0 then zero = -info.min / (info.max - info.min) end
  write(name or info.label, x, y + 9, w, 2, own and c or tint(white, 0.75), 0)
  for i = 0, n - 1 do
    local at = (i + 0.5) / n
    local lit = middle and at >= min(zero, t) and at <= max(zero, t) or not middle and at <= t
    rect(x + w * 0.18, top + tall * (1 - (i + 1) / n), w * 0.64, tall / n - 3, { colour = tint(c, lit and (own and 0.95 or 0.55) or 0.12), fill = true, glow = lit and own and i % 3 == 0 and 4 or 0 })
  end
  rect(x + w * 0.10, top + tall * (1 - t) - 3, w * 0.80, 6, { colour = white, fill = true })
  write(param.text(id), x, y + h - 12, w, 2, white, 0)
end
-- a button held down: 1 while it is
local function pad(id, x, y, w, h, c, name)
  local on = held(id)
  if tap(x, y, w, h) then grab = { id = id, x = px, y = py, value = 0, moved = false }; on = true; touched = nil end
  if (param.get(id) > 0.5) ~= on then param.set(id, on and 1 or 0) end
  box(x, y, w, h, c, on)
  write(name, x + 8, y + h / 2, w - 16, 3, on and night or white, 0, on and 0 or 4)
end
-- a line through points given in the drawing's coordinates; `base`: filled down to there
local function path(points, colour, thick, glow, base, shade)
  local to = {}
  for i = 1, #points, 2 do to[i], to[i + 1] = ox + points[i] * s, oy + points[i + 1] * s end
  draw.path(to, { colour = colour, thick = max(1, (thick or 2) * s), glow = (glow or 0) * s, base = base and oy + base * s or nil, shade = shade })
end

-- where a value stands, as a whole number
local function at(id) return floor(param.at(id) + 0.5) end

-- a dark screen with its grid
local function screen(x, y, w, h, c)
  rect(x, y, w, h, { colour = "#05050f", fill = true })
  for i = 1, 7 do line(x + w * i / 8, y, x + w * i / 8, y + h, tint(c, 0.10), 1) end
  for i = 1, 3 do line(x, y + h * i / 4, x + w, y + h * i / 4, tint(c, 0.10), 1) end
  rect(x, y, w, h, { colour = tint(c, 0.55), thick = 2 })
end

-- a value picked along a strip: its text large, minus and plus at the ends
local function strip(id, x, y, w, h, c, list)
  local v, n = at(id), list and #list or infoOf(id).max + 1
  local index = v
  if list then index = 0 for i, t in ipairs(list) do if t >= v then index = i - 1 break end if i == #list then index = i - 1 end end end
  local function to(i) i = max(0, min(n - 1, floor(i + 0.5))) param.set(id, list and list[i + 1] or i) end
  if tap(x, y, 40, h) then touched = id to(index - 1)
  elseif tap(x + w - 40, y, 40, h) then touched = id to(index + 1)
  elseif seize(id, x + 40, y, w - 80, h) and grab then grab.value = index end
  if held(id) then local dx = dragged() if dx then to(grab.value + dx / (w - 80) * min(n, 60)) end end
  local own = changed(id)
  rect(x, y, w, h, { colour = tint("#0c0a22", 0.85), fill = true })
  rect(x + 40, y + h - 5, (w - 80) * index / max(1, n - 1), 5, { colour = tint(c, own and 1 or 0.5), fill = true })
  rect(x, y, w, h, { colour = tint(c, own and 1 or 0.45), thick = 1.5 })
  write("-", x, y + h / 2, 40, 3, c, 0) write("+", x + w - 40, y + h / 2, 40, 3, c, 0)
  write(param.text(id), x + 42, y + h / 2 - 1, w - 84, 2.5, own and white or tint(white, 0.75), 0)
end

local function button(name, x, y, w, h, c) box(x, y, w, h, c, false) write(name, x, y + h / 2, w, 4, c, 0) return tap(x, y, w, h) end

-- an envelope, drawn and dragged. `steps` in their order: { time = id, level = id }, either may be missing (no
-- time: where it begins; no level: down to nothing, or to the middle); the key is let go after step `hold`. A handle goes sideways
-- for its time and up and down for its level; two quick taps give both back to the program. `ghosts`: other
-- envelopes' steps with their colours, thin behind it; `middle`: its levels go both ways from there; `words`: the
-- times are written under it; a step that is `full` goes all the way up; `slope`: a value that lets the held level
-- rise or fall, its middle none (a ghost's own is its third)
local function envelope(steps, hold, x, y, w, h, c, o)
  o = o or {}
  local n = 0
  for _, p in ipairs(steps) do if p.time then n = n + 1 end end
  local gap, foot = w * 0.09, y + h - (o.words and 34 or 14)
  local each, tall = (w - 32 - gap) / n, foot - y - 16
  local function points(list, slope)
    local at, to, line = x + 16, {}, {}
    for i, p in ipairs(list) do
      if p.time then
        if #line == 0 then line[1], line[2] = at, o.middle and foot - tall / 2 or foot end
        at = at + 3 + shareOf(p.time) * (each - 3)
      end
      local up = foot - (p.level and shareOf(p.level) or p.full and 1 or o.middle and 0.5 or 0) * tall
      to[i] = { at, up }
      line[#line + 1], line[#line + 2] = at, up
      if i == hold then at = at + gap up = slope and max(foot - tall, min(foot, up - (shareOf(slope) - 64 / 127) * 2 * tall)) or up line[#line + 1], line[#line + 2] = at, up end
    end
    return to, line
  end
  screen(x, y, w, h, c)
  if o.middle then line(x, foot - tall / 2, x + w, foot - tall / 2, tint(c, 0.4), 1) end
  for _, g in ipairs(o.ghosts or {}) do
    local _, l = points(g[1], g[3])
    path(l, tint(g[2], 0.45), 1.5)
  end
  local to, l = points(steps, o.slope)
  local off = to[hold][1] + gap
  for k = 0, 9 do rect(off - 1, y + 8 + k * (foot - y - 8) / 10, 2, (foot - y - 8) / 20, { colour = tint(white, 0.35), fill = true }) end
  if h > 120 then write("KEY OFF", off - 40, y + 12, 80, 2, tint(white, 0.45), 0) end
  path(l, c, 3, 7, o.middle and foot - tall / 2 or foot, tint(c, 0.16))
  if tap(x, y, w, h) then
    local near, best = nil, 120
    for i, p in ipairs(to) do
      local d = abs((px - ox) / s - p[1]) + 0.4 * abs((py - oy) / s - p[2])
      if d < best and (steps[i].time or steps[i].level) then near, best = i, d end
    end
    if near then
      local p = steps[near]
      local id = "env:" .. (p.time or p.level)
      touched = p.level or p.time
      if last.id == id and frame - last.at < 25 then
        if p.time then letGo(p.time) end
        if p.level then letGo(p.level) end
        last.at = -100
      else
        grab = { id = id, x = px, y = py, value = 0, moved = false, time = p.time and shareOf(p.time), level = p.level and shareOf(p.level) }
        last.id, last.at = id, frame
      end
    end
  end
  for i, p in ipairs(steps) do
    local mine = held("env:" .. (p.time or p.level))
    if mine then
      local dx, dy = dragged()
      if dx then
        if p.time then place(p.time, grab.time + dx / (each - 3)) end
        if p.level then place(p.level, grab.level - dy / tall) end
        touched = p.level and (abs(dy) >= abs(dx) or not p.time) and p.level or p.time
      end
    end
    local hx, hy, own = to[i][1], to[i][2], p.time and changed(p.time) or p.level and changed(p.level)
    rect(hx - 9, hy - 9, 18, 18, { colour = tint(own and c or "#dcd6ff", mine and 1 or 0.85), fill = true, glow = (mine or own) and 10 or 0 })
    rect(hx - 9, hy - 9, 18, 18, { colour = night, thick = 2 })
    if mine then
      local words = (p.time and param.text(p.time) or "") .. (p.time and p.level and " / " or "") .. (p.level and param.text(p.level) or "")
      write(words, max(x + 4, min(x + w - 124, hx - 60)), max(y + 14, hy - 26), 120, 3, white, 0, 6)
    end
    if o.words and p.time then write("T" .. param.text(p.time), x + 16 + (i - (steps[1].time and 1 or 2)) * (w - 32) / n, foot + 20, (w - 32) / n, 2, tint(c, 0.9), 0) end
  end
end

-- three octaves of keys, every finger on them a note; the lowest is the C under the value `note`, < and > move it
local function keyboard(x, y, w, h)
  local first = floor(pick("note") / 12) * 12
  local function octave(text, at, by)
    local to = first + by
    local can = to >= 0 and to <= 96
    if tap(at, y, 44, h) and can then param.set("note", to) end
    rect(at, y, 44, h, { colour = tint(cyan, 0.14), fill = true })
    rect(at, y, 44, h, { colour = tint(cyan, can and 0.8 or 0.25), thick = 2 })
    write(text, at, y + h / 2, 44, 5, tint(white, can and 1 or 0.3), 0)
  end
  octave("<", x, -12) octave(">", x + w - 44, 12)
  x, w = x + 50, w - 100
  local white1, n, held, list = { 0, 2, 4, 5, 7, 9, 11 }, 21, {}, {}
  local each = w / n
  local function under(fx, fy)         -- the key at a place of the canvas
    local kx, ky = ((fx - ox) / s - x) / each, ((fy - oy) / s - y) / h
    if kx < 0 or kx >= n or ky < 0 or ky >= 1 then return nil end
    local i = floor(kx - 0.68)
    if ky < 0.6 and i >= 0 and i % 7 ~= 2 and i % 7 ~= 6 and kx - 0.68 - i < 0.64 then return first + 12 * (i // 7) + white1[i % 7 + 1] + 1 end   -- a black one
    i = floor(kx)
    return first + 12 * (i // 7) + white1[i % 7 + 1]
  end
  local function hold(fx, fy)
    local k = under(fx, fy)
    if k and k <= 127 and not held[k] then held[k] = true list[#list + 1] = k end
  end
  hands.use(1)
  local touches, still = hands.touches, {}
  for i = 1, #touches do
    local id, fx, fy, new = touches[i][1], touches[i][2], touches[i][3], touches[i][4]
    if new and under(fx, fy) and (i ~= hands.at or pressed and not grab) or not new and hands.keys[id] then still[id] = true hold(fx, fy) end
  end
  hands.keys = still
  core.keys(list, pick("velocity"))
  for i = 0, n - 1 do
    local k = first + 12 * (i // 7) + white1[i % 7 + 1]
    rect(x + i * each, y, each - 4, h, { colour = tint(held[k] and pink or white, held[k] and 0.9 or 0.16), fill = true, glow = held[k] and 12 or 0 })
    rect(x + i * each, y, each - 4, h, { colour = tint(pink, 0.7), thick = 2 })
    if i % 7 == 0 then write("C" .. k // 12 - 1, x + i * each, y + h - 16, each - 4, 2, tint(white, 0.7), 0) end
  end
  for i = 0, n - 1 do
    if i % 7 ~= 2 and i % 7 ~= 6 then
      local k = first + 12 * (i // 7) + white1[i % 7 + 1] + 1
      rect(x + (i + 0.68) * each, y, each * 0.62, h * 0.6, { colour = held[k] and cyan or night, fill = true, glow = held[k] and 12 or 0 })
      rect(x + (i + 0.68) * each, y, each * 0.62, h * 0.6, { colour = tint(cyan, 0.8), thick = 2 })
    end
  end
end

-- a name typed on keys of its own: `it` is { text = "" }; says "save" or "cancel" when that is tapped. Over a name in
-- `taken` (names as keys) SAVE says so
local function typing(it, x, y, w, h, c, taken)
  local said, kh, gap = nil, (h - 24) / 6, 8
  for key in draw.typed():gmatch("[%w%-%.%+/ \b\n\27]") do   -- a computer's keyboard, when there is one
    if key == "\b" then it.text = it.text:sub(1, -2)
    elseif key == "\27" then said = "cancel"
    elseif key == "\n" then said = it.text:find("%S") and "save" or said
    elseif #it.text < 24 and (key ~= " " or it.text ~= "") then it.text = it.text .. key:upper() end
  end
  local name = it.text:gsub("%s+$", "")
  if said == "save" then it.text = name end
  rect(x, y, w, h, { colour = "#070716", fill = true })
  rect(x, y, w, h, { colour = c, thick = 2 })
  local bw = 210
  rect(x + 10, y + 10, w - 2 * bw - 36, kh - gap, { colour = tint(c, 0.2), fill = true })
  write(it.text .. (frame % 60 < 30 and "_" or " "), x + 22, y + 10 + (kh - gap) / 2, w - 2 * bw - 60, 5, white, -1, 5)
  local ok = name ~= ""
  if button(taken[name] and "SAVE OVER" or "SAVE", x + w - 2 * bw - 16, y + 10, bw, kh - gap, ok and green or dim) and ok then it.text = name said = "save" end
  if button("CANCEL", x + w - bw - 8, y + 10, bw - 2, kh - gap, red) then said = "cancel" end
  local kw = (w - 20) / 10
  for r, keys in ipairs({ "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM.+/" }) do
    for k = 1, 10 do
      local key, kx, ky = keys:sub(k, k), x + 10 + (k - 1) * kw, y + 10 + r * kh
      if button(key, kx, ky, kw - gap, kh - gap, c) and #it.text < 24 then it.text = it.text .. key end
    end
  end
  local ky = y + 10 + 5 * kh
  if button("SPACE", x + 10, ky, kw * 7 - gap, kh - gap, c) and it.text ~= "" and #it.text < 24 then it.text = it.text .. " " end
  if button("< DEL", x + 10 + kw * 7, ky, kw * 3 - gap, kh - gap, orange) then it.text = it.text:sub(1, -2) end
  return said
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
local nameOf                           -- the panel's own words for a value, when it has them
local function readout(x, y, w, h, c, idle)
  box(x, y, w, h, c, false)
  if touched then
    local info = infoOf(touched)
    write((nameOf and nameOf(touched) or info.group .. " " .. info.label) .. (info.follows and not changed(touched) and "  (PROGRAM)" or ""), x + 12, y + 17, w - 24, 2.5, c, -1)
    write(param.text(touched), x + 12, y + h - 24, w - 24, 4.5, white, -1, 5)
  else write(idle, x + 12, y + h * 0.5, w - 24, 2.5, tint(dim, 0.9), 0) end
end
local function begin(w, h, W, H)
  frame = frame + 1
  local x, y, d, p = draw.pointer()
  px, py, down, pressed = x or -1, y or -1, d or false, p or false
  local grabs, touches = hands.grabs, hands.touches
  if touches[hands.at] then grabs[touches[hands.at][1]] = grab end
  local all, kept = draw.touches(), {}
  touches, hands.at = {}, 1
  for i = 1, #all, 4 do
    touches[#touches + 1] = { all[i], all[i + 1], all[i + 2], all[i + 3] }
    if not all[i + 3] then kept[all[i]] = grabs[all[i]] end   -- a finger that is new holds nothing yet
  end
  hands.touches, hands.grabs = touches, kept
  if hands.one then
    local at, new = 0, 0
    for i = #touches, 1, -1 do
      local t = touches[i]
      if t[4] then new = i elseif t[1] == hands.lead and not hands.keys[t[1]] then at = i end
    end
    if at == 0 then at = new end
    local t = touches[at]
    hands.at, hands.lead = at, t and t[1]
    px, py, down, pressed = t and t[2] or -1, t and t[3] or -1, t ~= nil, t and t[4] or false
  end
  local t = touches[hands.at]
  grab = down and t and kept[t[1]] or nil
  s = min(w / W, h / H)
  ox, oy = (w - W * s) * 0.5, (h - H * s) * 0.5
end
local function scanlines(w, h)
  local shade = { colour = "#00000040" }
  for y = 0, h, max(4, floor(5 * s)) do draw.line(0, y, w, y, shade) end   -- an old tube's lines
end

