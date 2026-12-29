-- METASONIX's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels", and
-- cells/metasonix.md): each model's front as a Soviet instrument plate, with a glitch over it, the four
-- models as cream push-keys above, and beside it the insert's own side in neon.
--
-- The plates: enamel with its hammertone, slotted screws, ribbed bakelite knobs (a neon arc round each
-- shows where it is), chicken-head rotary switches, hex-nut jacks, jewel lamps, a green VFD that reads
-- out the knob being turned, the factory's plate and the inspector's ОТК stamp. Cyrillic in square
-- pixels (the UI's font has none), the English under it; the titles split red and cyan; scanlines and
-- two torn bands across each.
--
--  TX-1: blue-grey hammertone; its two tubes glowing behind a window (brighter as STRANGLE's neon
--        lights), the red star, SUCKBASS, the mains lamp.
--  TX-2: olive with yellow stencil; a panel meter of the outputs' peak-to-peak volts, a lamp over each
--        jack (the CV's the vactrol's LED).
--  TM-1: cream with an orange band; a CRT showing the shape, the PULSE lamp, RANGE, the carrier on the VFD.
--  TM-7: yellow in its wooden box, as the unit is; SCROTUM, the dripping SMASHER, the jacks in their box.
-- A knob is turned by dragging; two quick taps put it back where a fresh unit has it; a switch turns
-- to its other setting at a tap.

-- Its rack strip, on the kits in front of this file (src/CELLS/runtime/rack.lua); the full view below has its own
-- drawing and hides their names with its own.
do
  local models = {
    { "TX-1", "VACUUM TUBE AGONIZER", hot, { { "tx1level", "LEVEL" }, { "grind", "GRIND" }, { "strangle", "STRANGLE" }, { "pound", "POUND" } }, { { "suckbass", "SUCKBASS" } } },
    { "TX-2", "BUTT PROBE", green, { { "tx2level", "LEVEL" }, { "ream", "REAM" }, { "screw", "SCREW" }, { "fist", "FIST" } }, {} },
    { "TM-1", "WAVESHAPER", orange, { { "tm1level", "LEVEL" }, { "pulse", "PULSE" }, { "beam", "BEAM" }, { "cartune", "CARRIER" }, { "carlevel", "CAR LEVEL" } }, { { "range", "RANGE", { "HIGH", "LOW" } }, { "carrier", "CARRIER", { "INT", "SIDE" } } } },
    { "TM-7", "SCROTUM SMASHER", yellow, { { "scrotum", "SCROTUM" }, { "mega", "MEGA" }, { "upyaass", "UP YA ASS" } }, { { "double", "DOUBLE" }, { "smash", "SMASH" } } } }
  local function tube(x, y, c, heat)
    rect(x - 24, y - 62, 48, 112, { colour = "#1b1622", fill = true, round = 22 * s })
    rect(x - 24, y - 62, 48, 112, { colour = tint(white, 0.45), thick = 2, round = 22 * s })
    rect(x - 10, y - 32, 20, 62, { colour = tint(c, 0.25 + 0.75 * heat), fill = true, glow = 24 * heat, round = 4 })
    for i = 0, 5 do line(x - 16, y - 26 + i * 10, x + 16, y - 26 + i * 10, tint(white, 0.45), 1.5) end
    rect(x - 27, y + 50, 54, 14, { colour = "#5d5a68", fill = true })
  end
  function onRack(w, h)
    local m = models[at("model") + 1]
    front(w, h, m[3], "slash", function()
      camo(199, 0, 0, 440, 250, m[3], 1, 0.44)
      logo("METASONIX", 24, 28, 370, 62, "split", hot, cyan)
      tag(m[2], 26, 104, 300, 14, white)
      keys("model", 26, 160, 84, 54, m[3], nil, "MODEL")
      frameOf(436, 34, 214, 176, m[3])
      local loud = level("out")
      tube(492, 128, orange, 0.25 + 0.75 * max(loud, min(1, meter.get("glow"))))
      tube(594, 128, m[3], 0.25 + 0.75 * loud)
      for i, k in ipairs(m[4]) do kn(k[1], 728 + (i - 1) * 108, 126, 37, m[3], k[2]) end
      for i, k in ipairs(m[5]) do flip(k[1], 1244, 58 + (i - 1) * 90, 92, 46, m[3], k[2], k[3]) end
      row({ "input", "output", "mix" }, 1392, 126, 98, 30, white)
    end)
  end
end

local floor, max, min, abs, sin, cos, log, pi, rad = math.floor, math.max, math.min, math.abs, math.sin, math.cos, math.log, math.pi, math.rad
local W, H = 1600, 640
local s, ox, oy = 1, 0, 0
local bx, by = 0, 0   -- where the plate's corner is: the fronts are laid out on it (16, 76)
local neon, pink, cyan, lime, amber, red = "#5dffd0", "#ff2a6d", "#05d9e8", "#a6ff3c", "#ffb02e", "#ff3b2f"
local night, paper, dim = "#0b0b18", "#e9e7f5", "#8a86b8"

local tints = {}
local function tint(hex, a)
  local of = tints[hex]
  if not of then of = {}; tints[hex] = of end
  local k = floor((a < 0 and 0 or a > 1 and 1 or a) * 63 + 0.5)
  local t = of[k]
  if not t then t = string.format("%s%02x", hex, floor(k * 255 / 63 + 0.5)); of[k] = t end
  return t
end
local function pick(id) return floor(param.get(id) + 0.5) end

local px, py, down, pressed = -1, -1, false, false
local touched = nil
local last = { id = "", at = -100 }
local frame = 0
local needle = 0   -- the TX-2's meter, moving as a needle does

-- letters of five by seven pixels, a hexadecimal pair a row: Latin, digits, Cyrillic
local font = {
  ["A"] = "0E11111F111111", ["B"] = "1E11111E11111E", ["C"] = "0E11101010110E", ["D"] = "1E11111111111E", ["E"] = "1F10101E10101F",
  ["F"] = "1F10101E101010", ["G"] = "0E11101711110F", ["H"] = "1111111F111111", ["I"] = "0E04040404040E", ["J"] = "0702020202120C",
  ["K"] = "11121418141211", ["L"] = "1010101010101F", ["M"] = "111B1515111111", ["N"] = "11111915131111", ["O"] = "0E11111111110E",
  ["P"] = "1E11111E101010", ["Q"] = "0E11111115120D", ["R"] = "1E11111E141211", ["S"] = "0F10100E01011E", ["T"] = "1F040404040404",
  ["U"] = "1111111111110E", ["V"] = "11111111110A04", ["W"] = "1111111515150A", ["X"] = "11110A040A1111", ["Y"] = "11110A04040404",
  ["Z"] = "1F01020408101F", ["0"] = "0E11131519110E", ["1"] = "040C040404040E", ["2"] = "0E11010204081F", ["3"] = "1E01010E01011E",
  ["4"] = "02060A121F0202", ["5"] = "1F101E0101110E", ["6"] = "0E10101E11110E", ["7"] = "1F010204080808", ["8"] = "0E11110E11110E",
  ["9"] = "0E11110F01010E", ["-"] = "0000000E000000", ["+"] = "0004041F040400", ["."] = "00000000000004", [","] = "00000000000408",
  ["/"] = "01020204080810", ["%"] = "19190204081313", [":"] = "00040000000400", ["("] = "02040808080402", [")"] = "08040202020408",
  ["\'"] = "04040000000000", ["="] = "00001F001F0000", ["·"] = "00000004000000", ["▸"] = "00080C0E0C0800", ["«"] = "00050A140A0500",
  ["»"] = "00140A050A1400", ["№"] = "121A1612120102", ["А"] = "0E11111F111111", ["Б"] = "1F10101E11111E", ["В"] = "1E11111E11111E",
  ["Г"] = "1F101010101010", ["Д"] = "060A0A0A0A1F11", ["Е"] = "1F10101E10101F", ["Ж"] = "15150E040E1515", ["З"] = "0E11010601110E",
  ["И"] = "11111315191111", ["Й"] = "0A111315191111", ["К"] = "11121418141211", ["Л"] = "07090909090911", ["М"] = "111B1515111111",
  ["Н"] = "1111111F111111", ["О"] = "0E11111111110E", ["П"] = "1F111111111111", ["Р"] = "1E11111E101010", ["С"] = "0E11101010110E",
  ["Т"] = "1F040404040404", ["У"] = "1111110F01110E", ["Ф"] = "040E15150E0404", ["Х"] = "11110A040A1111", ["Ц"] = "12121212121F01",
  ["Ч"] = "1111110F010101", ["Ш"] = "1515151515151F", ["Щ"] = "15151515151F01", ["Ъ"] = "1808080E09090E", ["Ы"] = "1111111D15151D",
  ["Ь"] = "1010101E11111E", ["Э"] = "0E11010701110E", ["Ю"] = "1215151D151512", ["Я"] = "0F11110F050911",
}
local words, kept = {}, 0
local function word(t)
  local w = words[t]
  if w then return w end
  local rows, n = { {}, {}, {}, {}, {}, {}, {} }, 0
  for _, c in utf8.codes(t) do
    local ch = utf8.char(c)
    if c < 128 then ch = ch:upper() end
    local glyph = font[ch]
    n = n + 1
    for r = 1, 7 do
      local bits = glyph and tonumber(glyph:sub(r * 2 - 1, r * 2), 16) or 0
      local row = rows[r]
      for b = 4, 0, -1 do row[#row + 1] = (bits >> b) & 1 == 1 and "1" or " " end
      row[#row + 1] = " "
    end
  end
  for r = 1, 7 do rows[r] = table.concat(rows[r]) end
  if kept > 400 then words, kept = {}, 0 end
  kept = kept + 1
  w = { rows = rows, joined = table.concat(rows, "\n"), wide = max(1, n * 6 - 1) }
  words[t] = w
  return w
end
local function dotOf(dot) return max(1, floor(dot * s + 0.5)) end
-- pixel text centred on x, y (align -1 from x on, 1 up to x); skew leans it, in dots a row
local function write(t, x, y, dot, colour, align, glow, skew)
  local w = word(t)
  local d = dotOf(dot)
  local wide = w.wide * d
  local at = ox + (x + bx) * s - (align == -1 and 0 or align == 1 and wide or wide * 0.5)
  local top = oy + (y + by) * s - 3.5 * d
  local o = { colour = colour, glow = (glow or 0) * s }
  if skew then
    for r = 1, 7 do draw.pixels(w.rows[r], floor(at + (4 - r) * skew * d), floor(top + (r - 1) * d), d, o) end
  else
    draw.pixels(w.joined, floor(at), floor(top), d, o)
  end
end
local function wide(t, dot) return word(t).wide * dotOf(dot) / s end
-- a title, its red and cyan split either side of it
local function split(t, x, y, dot, colour, align, skew)
  local o = max(2, dot * 0.4)
  write(t, x - o, y, dot, tint(pink, 0.8), align, 0, skew)
  write(t, x + o, y, dot, tint(cyan, 0.8), align, 0, skew)
  write(t, x, y, dot, colour, align, 0, skew)
end

local function rect(x, y, w, h, o)
  o.round = (o.round or 0) * s
  o.thick = o.thick and max(1, o.thick * s)
  o.glow = (o.glow or 0) * s
  draw.rect(ox + (x + bx) * s, oy + (y + by) * s, w * s, h * s, o)
end
local function line(x1, y1, x2, y2, colour, thick, glow)
  draw.line(ox + (x1 + bx) * s, oy + (y1 + by) * s, ox + (x2 + bx) * s, oy + (y2 + by) * s, { colour = colour, thick = max(1, (thick or 2) * s), glow = (glow or 0) * s })
end
local function disc(x, y, r, colour) draw.circle(ox + (x + bx) * s, oy + (y + by) * s, r * s, { colour = colour, fill = true }) end
local function ring(x, y, r, colour, thick) draw.circle(ox + (x + bx) * s, oy + (y + by) * s, r * s, { colour = colour, thick = max(1, (thick or 2) * s) }) end
-- English, in the UI's own font
local function text(t, x, y, size, colour, align)
  local w, h = 600, size * 1.3
  local x0 = align == "left" and x or align == "right" and x - w or x - w * 0.5
  draw.text(t, ox + (x0 + bx) * s, oy + (y + by - h * 0.5) * s, { w = w * s, h = h * s, size = size * s, colour = colour, align = align or "center" })
end
local function tap(x, y, w, h)
  local x0, y0 = ox + (x + bx) * s, oy + (y + by) * s
  return pressed and px >= x0 and px < x0 + w * s and py >= y0 and py < y0 + h * s
end

-- the names in Cyrillic, and the settings' words
local cyr = {
  tx1level = "УРОВЕНЬ", grind = "ПОМОЛ", strangle = "УДУШЬЕ", pound = "УДАР", suckbass = "ОТСОС БАСА",
  tx2level = "УРОВЕНЬ", ream = "РАЗВАЛ", screw = "ВИНТ", fist = "КУЛАК",
  tm1level = "УРОВЕНЬ", pulse = "ИМПУЛЬС", beam = "ЛУЧ", cartune = "НАСТРОЙКА", carlevel = "УР. НЕСУЩЕЙ", range = "ДИАПАЗОН",
  carrier = "НЕСУЩАЯ", scrotum = "SCROTUM", mega = "MEGA SCROTUM", upyaass = "UP YA ASS", double = "ДВОЙНОЙ", smash = "УДАР",
  input = "ВХОД", output = "ВЫХОД", mix = "СМЕСЬ", bplus = "АНОД", cv = "УПР", cvjack = "ГНЕЗДО CV", outputs = "ВЫХОДЫ", model = "МОДЕЛЬ",
}
local said = { OFF = "ВЫКЛ", ON = "ВКЛ", HIGH = "ВЫС", LOW = "НИЗ", INTERNAL = "ВНУТР", SIDECHAIN = "ВНЕШН" }
local function valueOf(id) local t = param.text(id); return said[t] or t end

-- the plate's furniture
local function screw(x, y, turn, head, slot)
  disc(x, y, 9, head); ring(x, y, 9, slot, 1.5)
  local a = rad(turn)
  line(x - cos(a) * 7, y - sin(a) * 7, x + cos(a) * 7, y + sin(a) * 7, slot, 2.6)
end
local function hammer(w, h)
  for i = 0, 89 do   -- squares, not discs: a disc is a few dozen vertices
    rect((i * 97) % w, (i * 61 + (i * i) % 37) % h, 2.5, 2.5, { colour = i % 2 == 0 and tint("#ffffff", 0.07) or tint("#000000", 0.1), fill = true })
  end
end
local function plate(colour, edge, ink, turns, head, slot)
  rect(0, 0, 1010, 548, { colour = colour, fill = true, round = 6 })
  hammer(1010, 548)
  rect(0, 0, 1010, 548, { colour = edge, round = 6, thick = 2 })
  rect(4, 2, 1002, 2, { colour = tint("#ffffff", 0.16), fill = true })
  for i, p in ipairs({ { 21, 21 }, { 989, 21 }, { 21, 527 }, { 989, 527 } }) do screw(p[1], p[2], turns[i], head or "#9aa3a5", slot or edge) end
end
-- the glitch: scanlines, and two torn bands that jump now and then
local function glitch(x, y, w, h, bands)
  for yy = y, y + h - 1, 4 do rect(x, yy, w, 1, { colour = tint("#000000", 0.13), fill = true }) end
  local jump = frame % 150 < 5 and ((frame * 7) % 23 - 11) * 2 or 0
  if bands then
    rect(bands[1] + jump, bands[2], bands[3], 3, { colour = tint(pink, 0.65), fill = true })
    rect(bands[1] + 40 - jump, bands[2] + 6, bands[3] * 0.6, 2, { colour = tint(cyan, 0.65), fill = true })
  end
end
local function lamp(x, y, r, colour, lit, bezel)
  disc(x, y, r + 8, bezel or "#c9cccc"); ring(x, y, r + 8, "#555555", 1)
  disc(x, y, r, tint(colour, 0.25 + 0.75 * lit))
  if lit > 0.03 then rect(x - r, y - r, 2 * r, 2 * r, { colour = tint(colour, 0.4 + 0.6 * lit), fill = true, round = r, glow = r * 1.6 * lit }) end
  disc(x - r * 0.3, y - r * 0.35, r * 0.35, tint("#ffffff", 0.2 + 0.6 * lit))
end
-- a jack in its hex nut
local function jack(x, y, r, nut, edge)
  local h = r * 0.866
  for i = 0, 7 do
    local y0 = -h + i * h / 4
    local mid = abs(y0 + h / 8)
    local half = r - mid * 0.577
    rect(x - half, y + y0, 2 * half, h / 4 + 0.5, { colour = nut, fill = true })
  end
  for i = 0, 5 do
    local a, b = i * pi / 3, (i + 1) * pi / 3
    line(x + cos(a) * r, y + sin(a) * r, x + cos(b) * r, y + sin(b) * r, edge, 1.5)
  end
  disc(x, y, r * 0.58, "#9fa3a3"); ring(x, y, r * 0.58, "#333333", 1); disc(x, y, r * 0.33, "#050505")
end
local function star(x, y, R, colour)
  local p = {}
  for k = 0, 10 do
    local rr, a = k % 2 == 0 and R or R * 0.382, rad(-90 + 36 * k)
    p[k] = { cos(a) * rr, sin(a) * rr }
  end
  for k = 0, 9 do
    local a, b = p[k], p[k + 1]
    for j = 0, 5 do
      local u = j / 5
      line(x, y, x + a[1] + (b[1] - a[1]) * u, y + a[2] + (b[2] - a[2]) * u, colour, 2)
    end
  end
end
-- the factory's plate: its words spread along it
local function nameplate(x, y, w, h, colour, ink, words)
  rect(x, y, w, h, { colour = colour, fill = true, round = 2 })
  local total = 0
  for _, t in ipairs(words) do total = total + wide(t, 1.4) end
  local gap = (w - 24 - total) / max(1, #words - 1)
  local at = x + 12
  for _, t in ipairs(words) do write(t, at, y + h * 0.5, 1.4, ink, -1); at = at + wide(t, 1.4) + gap end
end
-- the inspector's stamp, in purple ink
local function stamp(x, y, r, number)
  local ink = tint("#7a50c8", 0.8)
  ring(x, y, r, ink, 2.5); ring(x, y, r - 5, ink, 1.2)
  write("ОТК", x, y - 9, 2.8, ink)
  write("ПРИНЯТО", x, y + 10, 1.2, ink)
  write(number, x, y + 23, 1.6, ink)
end
-- the VFD: the knob being turned, or what the unit is doing; and what it shows beside
local function vfd(x, y, w, h, edge, left, right)
  rect(x, y, w, h, { colour = "#04110e", fill = true, round = 4 })
  rect(x, y, w, h, { colour = edge, round = 4, thick = 3 })
  local rw = (right and right ~= "") and wide(right, 2.4) + 24 or 0
  local dot = min(h * 0.068, (w - 36 - rw) / max(1, word(left).wide))
  write(left, x + 18, y + h * 0.5, dot, neon, -1, 6)
  if rw > 0 then write(right, x + w - 18, y + h * 0.5, 2.4, tint(neon, 0.75), 1, 3) end
end
local function readout(fallback)
  if touched then return (cyr[touched] or param.info(touched).label) .. " ▸ " .. valueOf(touched) end
  return fallback
end
-- a name in Cyrillic, the English under it
local function names(cy, en, x, y, ink, dot)
  write(cy, x, y, dot or 2, ink)
  if en then text(en, x, y + 17, 11, tint(ink, 0.75)) end
end

-- a bakelite knob: the core's knob under it does the dragging; this is what shows
local function dir(t) local a = rad(-135 + 270 * t); return sin(a), -cos(a) end
local function bakelite(id, x, y, ink, glow, style)
  local r = 44
  if tap(x - 60, y - 60, 120, 120) then
    if last.id == id and frame - last.at < 22 then param.set(id, param.info(id).default); last.at = -100
    else last.id, last.at = id, frame end
    touched = id
  end
  draw.knob(id, ox + (x + bx) * s, oy + (y + by) * s, r * s, { band = "#00000000", cap = "#00000000" })
  local info = param.info(id)
  local t = (param.get(id) - info.min) / (info.max - info.min)
  -- the neon arc, lit up to where it is
  for i = 0, 25 do
    local a0, a1 = rad(-135 + 270 * i / 26), rad(-135 + 270 * (i + 0.8) / 26)
    local on = (i + 0.5) / 26 <= t
    line(x + sin(a0) * 63, y - cos(a0) * 63, x + sin(a1) * 63, y - cos(a1) * 63, on and glow or tint("#000000", 0.28), 4, on and 5 or 0)
  end
  -- the scale printed on the plate
  for i = 0, 10 do
    local a = rad(-135 + 27 * i)
    line(x + sin(a) * 51, y - cos(a) * 51, x + sin(a) * 57, y - cos(a) * 57, ink, i % 5 == 0 and 3 or 1.8)
  end
  disc(x + 4, y + 5, r + 2, tint("#000000", 0.35))
  if style == "fluted" then
    for i = 0, 11 do
      local a = i * pi / 6
      disc(x + sin(a) * (r - 7), y - cos(a) * (r - 7), 10, "#0e0e0e")
    end
    disc(x, y, r - 5, "#0e0e0e")
  else
    disc(x, y, r, "#101010")
    for i = 0, 29 do
      local a = rad(i * 12)
      line(x + sin(a) * (r - 8), y - cos(a) * (r - 8), x + sin(a) * r, y - cos(a) * r, "#2a2a2a", 2.5)
    end
  end
  disc(x, y, 32, "#1b1b1b"); disc(x - 6, y - 7, 20, "#232323"); disc(x - 11, y - 12, 8, "#353535")
  local dx, dy = dir(t)
  line(x + dx * 20, y + dy * 20, x + dx * 42, y + dy * 42, "#f4efe0", 5)
end

-- a chicken-head rotary switch, two settings 50 degrees either side: { name, value } each
local function chicken(id, x, y, left, right, ink, glow)
  local v = pick(id)
  if tap(x - 64, y - 62, 128, 112) then v = v == left[2] and right[2] or left[2]; param.set(id, v); touched = id end
  local side = v == left[2] and -1 or 1
  for _, p in ipairs({ { -1, left[1] }, { 1, right[1] } }) do
    local a = rad(50 * p[1])
    local sx, sy = sin(a), -cos(a)
    local on = p[1] == side
    local c = on and glow or ink
    line(x + sx * 36, y + sy * 36, x + sx * 44, y + sy * 44, c, 3, on and 5 or 0)
    write(p[2], x + sx * 54, y + sy * 54, 1.6, c, 0, on and 1.5 or 0)
  end
  disc(x + 3, y + 5, 21, tint("#000000", 0.3))
  disc(x, y, 19, "#bfc2c2"); ring(x, y, 19, "#555555", 1.5); disc(x, y, 15, "#8d9191")
  local a = rad(50 * side)
  local ux, uy = sin(a), -cos(a)
  for pass = 1, 2 do   -- its shadow, then the head: a round body tapering to the beak
    local sx, sy = pass == 1 and 3 or 0, pass == 1 and 4 or 0
    local c = pass == 1 and tint("#000000", 0.4) or "#151311"
    disc(x + sx - ux * 4, y + sy - uy * 4, 17, c)
    for i = 0, 9 do disc(x + sx + ux * (4 + i * 3.6), y + sy + uy * (4 + i * 3.6), 15 - i * 1.3, c) end
  end
  disc(x - 5 - ux * 2, y - 6 - uy * 2, 6, "#3a3632")
  line(x + ux * 8, y + uy * 8, x + ux * 35, y + uy * 35, "#f4efe0", 3)
  disc(x - ux * 6, y - uy * 6, 4, "#2c2926")
end

-- the fronts, on a plate of 1010 by 548
local function title(t, cy, en, y, ink)
  split(t, 36, y + 28, 8, ink, -1)
  write(cy, 36, y + 82, 2.6, ink, -1)
  text(en, 36, y + 104, 12, tint(ink, 0.75), "left")
end

local function tx1()
  local ink = "#efe9d8"
  plate("#5c6c71", "#3d494d", ink, { 20, 75, 130, 5 })
  title("ТХ-1", "ВАКУУМНЫЙ АГОНИЗАТОР", "VACUUM TUBE AGONIZER", 26, ink)
  -- the tubes behind their window, brighter as STRANGLE's neon lights
  local lit = 0.35 + 0.65 * min(1, meter.get("glow"))
  rect(560, 30, 270, 128, { colour = "#0b0d0e", fill = true, round = 6 })
  rect(560, 30, 270, 128, { colour = "#2b3335", round = 6, thick = 3 })
  for i, name in ipairs({ "6Ж1П", "6Н2П" }) do
    local cx, top = 560 + 67 + (i - 1) * 136, 40
    rect(cx - 24, top + 22, 48, 54, { colour = tint("#ff7a1a", 0.12 + 0.4 * lit), fill = true, round = 24, glow = 18 * lit })
    rect(cx - 18, top, 36, 76, { colour = tint("#bedce6", 0.08), fill = true, round = 16 })
    rect(cx - 18, top, 36, 76, { colour = tint("#c8e6f0", 0.45), round = 16, thick = 1.5 })
    rect(cx - 10, top + 28, 20, 30, { colour = "#8d8d86", round = 2, thick = 2 })
    line(cx, top + 32, cx, top + 54, tint("#ffb347", 0.5 + 0.5 * lit), 2.5, 6 * lit)
    rect(cx - 14, top + 74, 28, 8, { colour = "#2a2a2a", fill = true })
    write(name, cx, 144, 1.8, "#ffb36a", 0, 4)
  end
  star(922, 52, 18, "#d8231b")
  write("МЕТАЗОНИКС", 922, 86, 1.2, ink)
  local knobs = { { "tx1level", "LEVEL" }, { "grind", "GRIND" }, { "strangle", "STRANGLE" }, { "pound", "POUND" } }
  for i, k in ipairs(knobs) do
    local x = 105 + (i - 1) * 160
    bakelite(k[1], x, 266, ink, neon)
    names(cyr[k[1]], k[2], x, 346, ink)
  end
  chicken("suckbass", 746, 258, { "ВЫКЛ", 0 }, { "ВКЛ", 1 }, ink, neon)
  names("ОТСОС БАСА", "SUCKBASS", 746, 330, ink)
  lamp(911, 250, 15, red, 1)
  names("СЕТЬ", "MAINS", 911, 296, ink)
  vfd(36, 416, 560, 66, "#2b3335", readout("ПОМОЛ ▸ " .. valueOf("grind")), "B+ " .. param.text("bplus"))
  for i, j in ipairs({ { "ВХОД", "INPUT" }, { "УПР", "CV" }, { "ВЫХОД", "OUTPUT" } }) do
    local x = 660 + (i - 1) * 100
    jack(x, 436, 24, "#c5c8c8", "#4a4a4a")
    names(j[1], j[2], x, 478, ink, 1.6)
  end
  nameplate(36, 500, 560, 28, "#c8c2ad", "#2a2a28", { "ЗАВОД «МЕТАЗОНИКС»", "№ 004713", "1979", "ЦЕНА 145 РУБ." })
  stamp(950, 470, 40, "3")
  glitch(0, 0, 1010, 548, { 310, 118, 220 })
end

local function tx2()
  local ink = "#ecd84a"
  plate("#4b5434", "#2f3520", ink, { 40, 110, 15, 70 }, "#a3a48f", "#262a18")
  title("ТХ-2", "ЗАДНИЙ ЗОНД", "BUTT PROBE - TUBE FILTER", 26, ink)
  -- the panel meter: the outputs' peak-to-peak volts, 0 to 10
  rect(560, 26, 410, 222, { colour = "#1d1f16", fill = true, round = 6 })
  rect(578, 42, 374, 190, { colour = "#ece5cc", fill = true, round = 6 })
  local cx, cy, r = 765, 222, 150
  local function at(t, rr) local a = rad(-45 + 90 * t); return cx + sin(a) * rr, cy - cos(a) * rr end
  for i = 0, 50 do
    local x1, y1 = at(i / 50, r)
    local x2, y2 = at(i / 50, r - (i % 5 == 0 and 14 or 7))
    line(x1, y1, x2, y2, i >= 35 and "#c62a1e" or "#1b1b1b", i % 5 == 0 and 2 or 1.2)
    if i % 10 == 0 then local x3, y3 = at(i / 50, r + 12); write(tostring(i // 5), x3, y3, 1.6, "#1b1b1b") end
  end
  for i = 35, 49 do local x1, y1 = at(i / 50, r - 18); local x2, y2 = at((i + 1) / 50, r - 18); line(x1, y1, x2, y2, "#c62a1e", 5) end
  write("ВОЛЬТЫ ПИК-ПИК", cx, 176, 1.6, "#1b1b1b")
  write("М4206 · ГОСТ 8711-60", cx, 196, 1.1, "#3a3a3a")
  needle = needle + (min(10.5, meter.get("volts")) / 10 - needle) * 0.15
  local nx, ny = at(min(1.03, max(-0.02, needle)), r * 0.98)
  line(cx, cy, nx, ny, "#111111", 2.5)
  disc(cx, cy - 4, 9, "#2a2a2a")
  rect(578, 42, 374, 190, { colour = tint(cyan, 0.35), round = 6, thick = 2 })
  local knobs = { { "tx2level", "LEVEL", 105, 260 }, { "ream", "REAM", 245, 330 }, { "screw", "SCREW", 385, 260 }, { "fist", "FIST", 525, 330 } }
  for _, k in ipairs(knobs) do
    bakelite(k[1], k[3], k[4], ink, pink)
    names(cyr[k[1]], k[2], k[3], k[4] + 80, ink)
  end
  -- a lamp over each jack: the input's, the CV's (the vactrol's LED), the main out's, the grid's
  local outs = { { "ВХОД", "INPUT", "in" }, { "УПР", "CV", "glow" }, { "ВЫХ 1", "OUT MAIN", "left" }, { "ВЫХ 2", "OUT GRID", "right" } }
  for i, o in ipairs(outs) do
    local x = 670 + (i - 1) * 90
    lamp(x, 300, 10, "#ffb800", min(1, meter.get(o[3])), "#b9b8a2")
    jack(x, 356, 23, "#c5c6b8", "#3a3a2a")
    names(o[1], o[2], x, 398, ink, 1.6)
  end
  vfd(36, 452, 560, 52, "#2f3520", readout("ВИНТ ▸ " .. valueOf("screw")), string.format("%.1f VPP", meter.get("volts")))
  nameplate(36, 512, 560, 24, "#c9c08a", "#2a2a1a", { "ЗАВОД «МЕТАЗОНИКС»", "№ 002291", "1981", "ЦЕНА 210 РУБ." })
  stamp(843, 495, 40, "7")
  star(934, 494, 20, "#d8231b")
  glitch(0, 0, 1010, 548, { 300, 96, 200 })
end

local function tm1()
  local ink = "#1c1a16"
  plate("#d6ccab", "#9c9273", ink, { 60, 15, 100, 35 }, "#b7b29e", "#4a4536")
  rect(0, 0, 1010, 12, { colour = "#e0662a", fill = true, round = 6 })
  title("ТМ-1", "ФОРМИРОВАТЕЛЬ · КОЛЬЦЕВОЙ МОД.", "WAVESHAPER / RING MODULATOR", 34, ink)
  -- the CRT: green phosphor, the shape it makes
  rect(640, 30, 330, 150, { colour = "#22201a", fill = true, round = 10 })
  rect(640, 30, 330, 150, { colour = "#6d6650", round = 10, thick = 3 })
  rect(655, 43, 300, 124, { colour = "#03140c", fill = true, round = 18 })
  local grid = tint(neon, 0.14)
  line(657, 105, 953, 105, grid, 1)
  for i = 1, 3 do line(655 + i * 75, 45, 655 + i * 75, 165, grid, 1) end
  local hz, ph = meter.get("carrier"), meter.get("pulse")
  local cycles = max(1.5, min(7, (hz > 0 and log(hz / 20, 2) or 1) * 1.1))
  local fold = 1 + 2.5 * param.get("beam")
  local amp = 46 * (0.35 + 0.65 * param.get("tm1level"))
  local lx, ly
  for i = 0, 60 do
    local u = i / 60
    local v = sin(sin(u * cycles * 2 * pi + frame * 0.12) * fold * pi * 0.5)
    if ph > 0 then v = v * (0.55 + 0.45 * sin(u * 2 * pi * 1.5 - frame * 0.07)) end
    local x, y = 665 + u * 280, 105 - v * amp
    if lx then line(lx, ly, x, y, neon, 2.5, 5) end
    lx, ly = x, y
  end
  write("ЭЛТ · 6ЛО1И", 670, 156, 1.4, neon, -1, 3)
  -- the PULSE lamp, flashing while the multivibrator runs
  write("ИМПУЛЬС", 588, 40, 1.4, ink)
  lamp(588, 82, 13, "#ff6a1a", ph > 0 and 0.6 + 0.4 * abs(sin(frame * 0.3)) or 0.1)
  local knobs = { { "pulse", "PULSE" }, { "beam", "BEAM" }, { "tm1level", "LEVEL" }, { "cartune", "TUNE" }, { "carlevel", "CAR LEVEL" } }
  for i, k in ipairs(knobs) do
    local x = 95 + (i - 1) * 155
    bakelite(k[1], x, 284, ink, "#ff7a1a")
    names(cyr[k[1]], k[2], x, 364, ink)
  end
  chicken("range", 875, 268, { "НИЗ", 1 }, { "ВЫС", 0 }, ink, "#ff5a10")
  names("ДИАПАЗОН", "RANGE", 875, 340, ink)
  local carrier = pick("carrier") == 1 and "НЕСУЩАЯ ВНЕШН." or ("НЕСУЩАЯ " .. (hz >= 1000 and string.format("%.2f KHZ", hz / 1000) or string.format("%.1f HZ", hz)))
  vfd(36, 446, 560, 58, "#6d6650", readout(carrier), ph > 0 and string.format("ИМП %.0f HZ", ph) or "ИМП ПОКОЙ")
  for i, j in ipairs({ { "ВХОД", "INPUT" }, { "НЕСУЩАЯ", "CARRIER IN" }, { "ВЫХОД", "OUTPUT" } }) do
    local x = 688 + (i - 1) * 112
    jack(x, 444, 23, "#c5c8c8", "#4a4a4a")
    names(j[1], j[2], x, 486, ink, 1.6)
  end
  nameplate(36, 514, 560, 22, "#2a2722", "#e8dfc2", { "ЗАВОД «МЕТАЗОНИКС»", "№ 000318", "1977", "ЦЕНА 98 РУБ." })
  glitch(0, 12, 1010, 536, { 330, 112, 180 })
end

local function tm7()
  local ink = "#141210"
  rect(0, 0, 1010, 548, { colour = "#8a4a1c", fill = true, round = 6 })   -- the wooden box
  for i = 0, 11 do rect(0, 46 * i, 1010, 1, { colour = tint("#5e3212", 0.5), fill = true }) end
  rect(8, 8, 994, 532, { colour = "#e0bf26", fill = true, round = 3 })
  rect(8, 8, 994, 532, { colour = "#5e3212", round = 3, thick = 2 })
  for i, p in ipairs({ { 27, 27 }, { 983, 27 }, { 27, 521 }, { 983, 521 } }) do screw(p[1], p[2], ({ 30, 120, 80, 10 })[i], "#1b1b1b", "#555555") end
  write("УЛЬТРА ИСКАЖЕНИЕ", 44, 44, 2.8, ink, -1)
  text("ULTRA DISTORTION", 44, 66, 12, tint(ink, 0.75), "left")
  write("SCROTUM", 44, 112, 7, ink, -1)
  split("ТМ-7", 640, 54, 9, ink, -1, 0.5)
  write("SMASHER", 520, 124, 6, ink, -1)
  for _, d in ipairs({ { 18, 22, 9 }, { 96, 30, 7 }, { 170, 16, 9 }, { 230, 26, 7 } }) do   -- the paint running
    rect(520 + d[1], 140, d[3], d[2], { colour = ink, fill = true, round = d[3] * 0.5 })
    disc(520 + d[1] + d[3] * 0.5, 140 + d[2], d[3] * 0.6, ink)
  end
  write("ДРОБИЛКА", 520, 190, 2.2, ink, -1)
  lamp(428, 178, 13, red, 1, "#1b1b1b")
  local knobs = { { "scrotum", { "SCROTUM" } }, { "mega", { "MEGA SCROTUM" } }, { "upyaass", { "SCROTUM UP", "YA ASS" } } }
  for i, k in ipairs(knobs) do
    local x = 115 + (i - 1) * 180
    bakelite(k[1], x, 298, ink, pink, "fluted")
    for l, t in ipairs(k[2]) do write(t, x, 380 + (l - 1) * 18, 2, ink) end
  end
  chicken("double", 640, 288, { "ВЫКЛ", 0 }, { "ВКЛ", 1 }, ink, red)
  write("DOUBLE SCROTUM", 640, 360, 2, ink); write("ДВОЙНОЙ", 640, 378, 1.6, tint(ink, 0.8))
  chicken("smash", 800, 288, { "ВЫКЛ", 0 }, { "ВКЛ", 1 }, ink, red)
  write("SMASH", 800, 360, 2, ink); write("УДАР", 800, 378, 1.6, tint(ink, 0.8))
  -- the jacks in their box
  rect(44, 420, 600, 104, { colour = ink, round = 16, thick = 3 })
  for i, j in ipairs({ { "STICK IT", false }, { "CV INPUT", false }, { "SPEW IT OUT", true }, { "SPEW IT OUT", true } }) do
    local x = 119 + (i - 1) * 150
    jack(x, 458, 22, "#c5c8c8", "#333333")
    if j[2] then rect(x - 70, 487, 140, 20, { colour = ink, fill = true, round = 10 }) end
    write(j[1], x, 497, 1.4, j[2] and "#e0bf26" or ink)
  end
  vfd(670, 420, 300, 56, ink, readout("УДАР ▸ " .. valueOf("smash")))
  nameplate(670, 488, 300, 22, ink, "#e0bf26", { "«МЕТАЗОНИКС»", "№ 006660", "1984" })
  stamp(921, 181, 40, "1")
  glitch(8, 8, 994, 532, { 60, 150, 240 })
end

-- the models: cream push-keys, the pressed one lit
local models = { { "ТХ-1 АГОНИЗАТОР", "TX-1 AGONIZER" }, { "ТХ-2 ЗОНД", "TX-2 BUTT PROBE" }, { "ТМ-1 ФОРМИРОВАТЕЛЬ", "TM-1 WAVESHAPER" }, { "ТМ-7 ДРОБИЛКА", "TM-7 SCROTUM SMASHER" } }
local function keys()
  local m = pick("model")
  local kw = (1568 - 30) / 4
  for i, k in ipairs(models) do
    local x = 16 + (i - 1) * (kw + 10)
    if tap(x, 12, kw, 52) then param.set("model", i - 1); m = i - 1; touched = "model" end
    local on = m == i - 1
    rect(x, 12, kw, 52, { colour = on and "#f1ead2" or "#cfc7ad", fill = true, round = 4 })
    if on then
      rect(x, 12, kw, 4, { colour = tint("#000000", 0.3), fill = true, round = 2 })
      rect(x, 12, kw, 52, { colour = neon, round = 4, thick = 2, glow = 10 })
    else
      rect(x, 60, kw, 4, { colour = tint("#000000", 0.25), fill = true, round = 2 })
    end
    disc(x + 22, 38, 6, on and red or "#5a1b17")
    if on then rect(x + 16, 32, 12, 12, { colour = red, fill = true, round = 6, glow = 8 }) end
    write(k[1], x + 40, 31, 2.2, "#1b1a17", -1)
    text(k[2], x + 40, 51, 11, tint("#1b1a17", 0.7), "left")
  end
end

-- the insert's own side: dark, neon
local function neonKnob(id, x, y, colour, cy, en)
  local r = 28
  if tap(x - 44, y - 44, 88, 88) then
    if last.id == id and frame - last.at < 22 then param.set(id, param.info(id).default); last.at = -100
    else last.id, last.at = id, frame end
    touched = id
  end
  draw.knob(id, ox + x * s, oy + y * s, r * s, { band = "#00000000", cap = "#00000000" })
  local info = param.info(id)
  local t = (param.get(id) - info.min) / (info.max - info.min)
  for i = 0, 25 do
    local a0, a1 = rad(-135 + 270 * i / 26), rad(-135 + 270 * (i + 0.6) / 26)
    local on = (i + 0.5) / 26 <= t
    line(x + sin(a0) * 42, y - cos(a0) * 42, x + sin(a1) * 42, y - cos(a1) * 42, on and colour or tint("#aa5aff", 0.3), 6, on and 5 or 0)
  end
  disc(x, y, r, "#14142a"); ring(x, y, r, colour, 2.5)
  local dx, dy = dir(t)
  line(x + dx * 8, y + dy * 8, x + dx * 26, y + dy * 26, "#ffffff", 4)
  write(cy, x, y + 60, 1.8, colour, 0, 3)
  text(en .. " " .. param.text(id), x, y + 77, 11, tint(paper, 0.75))
end
local function choice(id, cy, en, x, y, w, labels, colour)
  write(cy, x, y, 1.8, paper, -1)
  text(en, x + wide(cy, 1.8) + 10, y + 1, 11, tint(paper, 0.75), "left")
  local at = pick(id)
  local bw = (w - 6 * (#labels - 1)) / #labels
  for i, n in ipairs(labels) do
    local bx0 = x + (i - 1) * (bw + 6)
    if tap(bx0, y + 12, bw, 40) then param.set(id, i - 1); at = i - 1; touched = id end
    local lit = at == i - 1
    rect(bx0, y + 12, bw, 40, { colour = lit and colour or "#12122a", fill = true, round = 4, glow = lit and 8 or 0 })
    rect(bx0, y + 12, bw, 40, { colour = lit and colour or tint("#aa5aff", 0.45), round = 4, thick = 2 })
    write(n, bx0 + bw * 0.5, y + 32, 1.8, lit and "#07070f" or "#cfcde6")
  end
end
local function bar(id, cy, x, y, colour)
  local v = max(meter.get(id), 1e-6)
  local t = max(0, min(1, (20 * log(v, 10) + 48) / 54))
  write(cy, x, y + 6, 1.6, colour, -1)
  for i = 0, 22 do
    local on = (i + 0.5) / 23 < t
    rect(x + 80 + i * 18, y, 14, 12, { colour = on and colour or tint("#aa5aff", 0.22), fill = true, glow = on and 4 or 0 })
  end
end
local function side()
  local x0, y0 = 1040, 76
  rect(x0, y0, 544, 548, { colour = night, fill = true, round = 6 })
  rect(x0, y0, 544, 548, { colour = tint(pink, 0.55), round = 6, thick = 2, glow = 8 })
  split("ВСТАВКА", x0 + 24, y0 + 30, 2.6, paper, -1)
  text("INSERT", x0 + 36 + wide("ВСТАВКА", 2.6), y0 + 32, 11, tint(paper, 0.75), "left")
  local knobs = { { "input", cyan, "INPUT" }, { "output", pink, "OUTPUT" }, { "mix", lime, "MIX" }, { "bplus", amber, "B+" }, { "cv", "#c77dff", "CV" } }
  for i, k in ipairs(knobs) do neonKnob(k[1], x0 + 60 + (i - 1) * 106, y0 + 104, k[2], cyr[k[1]], k[3]) end
  choice("cvjack", "ГНЕЗДО CV", "CV JACK", x0 + 24, y0 + 204, 496, { "EMPTY", "KNOB", "SIDECHAIN" }, cyan)
  choice("outputs", "ВЫХОДЫ", "OUTPUTS", x0 + 24, y0 + 272, 496, { "BOTH JACKS", "LEFT JACK", "RIGHT JACK" }, pink)
  local m = pick("model")
  if m == 2 then
    choice("carrier", "НЕСУЩАЯ ТМ-1", "TM-1 CARRIER", x0 + 24, y0 + 340, 496, { "INTERNAL", "SIDECHAIN" }, amber)
  else
    text(m == 1 and "TX-2: OUT L THE MAIN, R THE THIRD TUBE'S GRID" or m == 3 and "TM-7: L SPEW IT OUT, R THE OTHER OUT" or "TX-1: ONE OUTPUT, ON BOTH SIDES",
         x0 + 24, y0 + 366, 12, dim, "left")
  end
  rect(x0 + 24, y0 + 404, 496, 70, { colour = "#060611", fill = true, round = 4 })
  rect(x0 + 24, y0 + 404, 496, 70, { colour = tint(cyan, 0.45), round = 4, thick = 1 })
  if touched then
    local label = param.info(touched).label
    text(label .. " -", x0 + 40, y0 + 420, 11, amber, "left")
    write(cyr[touched] or "", x0 + 48 + #label * 7, y0 + 420, 1.4, amber, -1)
    write(valueOf(touched), x0 + 40, y0 + 452, 3.4, neon, -1, 6)
  else
    write("КРУТИ РУЧКУ", x0 + 40, y0 + 432, 2.4, tint(dim, 0.9), -1)
    text("TURN A KNOB", x0 + 40, y0 + 456, 11, dim, "left")
  end
  bar("in", "ВХ IN", x0 + 24, y0 + 492, cyan)
  bar("out", "ВЫХ OUT", x0 + 24, y0 + 516, lime)
  glitch(x0, y0, 544, 548)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  local x, y, d, p = draw.pointer()
  px, py, down, pressed = x or -1, y or -1, d or false, p or false
  s = min(w / W, h / H)
  ox, oy = (w - W * s) * 0.5, (h - H * s) * 0.5
  bx, by = 0, 0
  rect(0, 0, W, H, { colour = "#07070f", fill = true, round = 6 })
  keys()
  side()
  local m = pick("model")
  bx, by = 16, 76
  if m == 0 then tx1() elseif m == 1 then tx2() elseif m == 2 then tm1() else tm7() end
  bx, by = 0, 0
end
