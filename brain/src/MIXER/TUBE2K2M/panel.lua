-- 2K2M's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels"): the unit's front
-- as it is built - the five tubes along the top, the VU meter with its IN / OUT / GR switch,
-- THRESHOLD, ATTACK, RELEASE, DRIVE, the SIDECHAIN and CHARACTER toggles, the mains and the jacks -
-- in GLITCH's look: neon on a night sky, the lettering in square pixels.
--
-- The tubes glow with what they do: V1 and V2, the vari-mu pair, with the gain they take away; V3 the
-- output stage with the level out; V4 the sidechain's with the level in; V5, the supply, steady.
-- Beside the front, the insert's own: INPUT, BIAS, MIX, OUTPUT, the SC high-pass, STEREO (MONO as the
-- unit is, LINKED, DUAL), the knob being turned, the levels.
-- A knob is turned by dragging; two quick taps put it back where a fresh unit has it; a toggle flips
-- at a tap.

-- Its rack strip, on the kits in front of this file (src/CELLS/runtime/rack.lua); the full view below has its own
-- drawing and hides their names with its own. The tubes and the needle are as there.
do
  local amber, needle = "#ffb21f", 1
  local function db(v) return 20 * log(max(v, 1e-6), 10) end
  local function tube(x, y, c, heat, name)
    rect(x - 15.5, y - 37, 31, 67, { colour = "#1b1622", fill = true, round = 15 * s })
    rect(x - 15.5, y - 37, 31, 67, { colour = tint(white, 0.45), thick = 1.5, round = 15 * s })
    rect(x - 6.5, y - 20, 13, 37, { colour = tint(c, 0.25 + 0.75 * heat), fill = true, glow = 16 * heat, round = 3 })
    for i = 0, 3 do line(x - 10, y - 15 + i * 9, x + 10, y - 15 + i * 9, tint(white, 0.5), 1) end
    rect(x - 17, y + 30, 34, 8, { colour = "#5d5a68", fill = true })
    say(name, x - 30, y + 39, 60, 12, grey)
  end
  local function vu(x, y)      -- the gain taken away: 0 dB at the right, 20 at the left
    rect(x, y, 262, 186, { colour = "#000000", fill = true, round = 5 })
    rect(x + 8, y + 8, 246, 170, { colour = "#ffd9a0", fill = true, glow = 10, round = 4 })
    local cx, cy = x + 131, y + 168
    for i = 0, 10 do
      local a, long = rad(-48 + i * 9.6), i % 5 == 0 and 16 or 10
      line(cx + sin(a) * 118, cy - cos(a) * 118, cx + sin(a) * (118 + long), cy - cos(a) * (118 + long), i < 4 and red or "#2a1400", 3)
      if i % 5 == 0 then write(tostring(20 - i * 2), cx + sin(a) * 100 - 20, cy - cos(a) * 100, 40, 2, "#7a3c00", 0) end
    end
    needle = needle + (1 + max(-20, min(0, db(max(meter.get("reduction"), 1e-3)))) / 20 - needle) * 0.25
    local a = rad(-48 + 96 * needle)
    line(cx, cy, cx + sin(a) * 124, cy - cos(a) * 124, "#2a1400", 3)
    write("GR DB", x + 91, y + 128, 80, 3, "#7a3c00", 0)
  end
  function onRack(w, h)
    front(w, h, amber, "none", function()
      camo(41, 620, 196, 800, 52, hot, -1, 0.44)
      rect(0, 0, 330, RH, { colour = "#000000", fill = true })
      rect(330, 0, 4, RH, { colour = hot, fill = true })
      logo("2K2M", 24, 26, 270, 74, "split", amber)
      tag("VARI-MU TUBE COMPRESSOR", 26, 108, 290, 14, white)
      local squeeze = max(0, min(1, -db(max(meter.get("reduction"), 1e-3)) / 12))
      local loudIn, loudOut = max(0, min(1, (db(meter.get("in")) + 36) / 36)), max(0, min(1, (db(meter.get("out")) + 36) / 36))
      for i, heat in ipairs({ squeeze, squeeze, loudOut, loudIn, 0.85 }) do tube(48 + (i - 1) * 56, 178, i == 3 and hot or amber, 0.2 + 0.8 * heat, "V" .. i) end
      vu(352, 28)
      row({ "input", "thresh", "attack", "release", "drive", "bias" }, 690, 124, 102, 35, amber)
      row({ "mix", "output" }, 1312, 124, 104, 35, hot)
      keys("sc.hpf", 1486, 42, 66, 38, amber, { "90", "270" }, "SC HPF")
      keys("stereo", 1486, 120, 132, 34, hot, nil, "STEREO", 1)
    end)
  end
end

local floor, max, min, abs, sin, cos, log, pi = math.floor, math.max, math.min, math.abs, math.sin, math.cos, math.log, math.pi
local W, H = 1400, 600
local s, ox, oy = 1, 0, 0
local night, white, dim = "#070714", "#f4f0ff", "#8a86b8"
local pink, cyan, amber, green, red = "#ff2bd6", "#21e6ff", "#ffb21f", "#3dff6e", "#ff2e55"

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
local meterShows = 2   -- the VU's switch: 0 IN, 1 OUT, 2 GR (the panel's own, as on the unit)
local needle = 0       -- where the needle is, moving as a needle does

-- letters of five by five pixels, a hexadecimal pair a row (GLITCH's)
local font = {
  A = "0E111F1111", B = "1E111E111E", C = "0F1010100F", D = "1E1111111E", E = "1F101E101F", F = "1F101E1010", G = "0F1013110F",
  H = "11111F1111", I = "0E0404040E", J = "070202120C", K = "11121C1211", L = "101010101F", M = "111B151111", N = "1119151311",
  O = "0E1111110E", P = "1E111E1010", Q = "0E1115120D", R = "1E111E1211", S = "0F100E011E", T = "1F04040404", U = "111111110E",
  V = "1111110A04", W = "1111151B11", X = "110A040A11", Y = "110A040404", Z = "1F0204081F",
  ["0"] = "0E1315190E", ["1"] = "040C04040E", ["2"] = "1E010E101F", ["3"] = "1E010E011E", ["4"] = "11111F0101", ["5"] = "1F101E011E",
  ["6"] = "0E101E110E", ["7"] = "1F01020408", ["8"] = "0E110E110E", ["9"] = "0E110F010E",
  ["-"] = "00000E0000", ["+"] = "00040E0400", ["/"] = "0102040810", ["."] = "0000000004", ["%"] = "1902041013",
}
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
  if kept > 300 then words, kept = {}, 0 end
  kept = kept + 1
  words[text] = { table.concat(rows, "\n"), max(1, #upper * 6 - 1) }
  return words[text][1], words[text][2]
end
-- pixel text centred on x (align -1 left from x, 1 right to x), its letters dot canvas units a pixel
local function write(t, x, y, dot, colour, align, glow)
  local rows, wide = word(t)
  local d = max(1, floor(dot * s + 0.5))
  local w = wide * d
  local at = ox + x * s - (align == -1 and 0 or align == 1 and w or w * 0.5)
  draw.pixels(rows, floor(at), floor(oy + y * s - 2.5 * d), d, { colour = colour, glow = (glow or 0) * s })
end

local function rect(x, y, w, h, o)
  o.round = (o.round or 0) * s
  o.thick = o.thick and max(1, o.thick * s)
  o.glow = (o.glow or 0) * s
  draw.rect(ox + x * s, oy + y * s, w * s, h * s, o)
end
local function line(x1, y1, x2, y2, colour, thick, glow)
  draw.line(ox + x1 * s, oy + y1 * s, ox + x2 * s, oy + y2 * s, { colour = colour, thick = max(1, (thick or 2) * s), glow = (glow or 0) * s })
end
local function disc(x, y, r, colour) draw.circle(ox + x * s, oy + y * s, r * s, { colour = colour, fill = true }) end
local function ring(x, y, r, colour, thick) draw.circle(ox + x * s, oy + y * s, r * s, { colour = colour, thick = max(1, (thick or 2) * s) }) end
local function tap(x, y, w, h)
  return pressed and px >= ox + x * s and px < ox + (x + w) * s and py >= oy + y * s and py < oy + (y + h) * s
end
local function db(v) return 20 * log(max(v, 1e-6), 10) end

-- a tube seen from above: its glass ring dashed as on the drawing, the plate's glow inside
local function tube(x, y, name, lit)
  for i = 0, 23 do
    if i % 2 == 0 then
      local a, b = i * pi / 12, (i + 1) * pi / 12
      line(x + sin(a) * 46, y - cos(a) * 46, x + sin(b) * 46, y - cos(b) * 46, tint(cyan, 0.45), 2)
    end
  end
  rect(x - 34, y - 34, 68, 68, { colour = tint(amber, 0.12 + 0.55 * lit), fill = true, round = 34, glow = 6 + 30 * lit })
  ring(x, y, 34, tint(amber, 0.7 + 0.3 * lit), 3)
  disc(x, y - 14, 10, tint("#fff2c0", 0.25 + 0.6 * lit))
  write(name, x, y + 2, 3, lit > 0.5 and night or white)
  disc(x, y - 52, 3, tint(dim, 0.8))
end

-- a knob: the core's knob under it does the dragging; this is a neon ring with a pointer
local function dir(t) local a = math.rad(-135 + 270 * t); return sin(a), -cos(a) end
local function knob(id, name, x, y, r, colour)
  if tap(x - r * 1.3, y - r * 1.3, r * 2.6, r * 2.6) then
    if last.id == id and frame - last.at < 22 then param.set(id, param.info(id).default); last.at = -100
    else last.id, last.at = id, frame end
    touched = id
  end
  draw.knob(id, ox + x * s, oy + y * s, r * s, { band = "#00000000", cap = "#00000000" })
  local info = param.info(id)
  local t = (param.get(id) - info.min) / (info.max - info.min)
  -- the travel, lit up to where it is
  for i = 0, 26 do
    local a = math.rad(-135 + 270 * i / 26)
    local on = i / 26 <= t + 1e-6
    line(x + sin(a) * (r + 6), y - cos(a) * (r + 6), x + sin(a) * (r + 13), y - cos(a) * (r + 13), on and tint(colour, 0.95) or tint(dim, 0.35), 3, on and 4 or 0)
  end
  disc(x, y, r, "#12122a")
  ring(x, y, r, tint(colour, 0.85), 2.5)
  local dx, dy = dir(t)
  line(x + dx * r * 0.2, y + dy * r * 0.2, x + dx * r * 0.9, y + dy * r * 0.9, white, max(3, r * 0.1), 6)
  write(name, x, y + r + 30, 2.5, tint(colour, 0.95), 0, 4)
end
-- a bat toggle, drawn as a lit slot: the lever's end where it is; the two names under it
local function toggle(id, name, up, downName, x, y, colour)
  local on = pick(id) == 1
  if tap(x - 60, y - 40, 120, 110) then param.set(id, on and 0 or 1); on = not on; touched = id end
  rect(x - 13, y - 32, 26, 64, { colour = "#12122a", fill = true, round = 8 })
  rect(x - 13, y - 32, 26, 64, { colour = tint(colour, 0.8), round = 8, thick = 2 })
  local ty = on and y + 16 or y - 16
  rect(x - 8, ty - 12, 16, 24, { colour = colour, fill = true, round = 5, glow = 10 })
  write(name, x - 30, y - 18, 2.5, tint(colour, 0.95), 1, 3)
  write(on and downName or up, x - 30, y + 14, 2, white, 1)
end
local function jack(x, y, name, lit)
  ring(x, y, 26, tint(cyan, 0.6), 2)
  disc(x, y, 20, "#12122a")
  for i = 0, 2 do
    local a = math.rad(i * 120 + 90)
    disc(x + cos(a) * 9, y + sin(a) * 9, 3.5, lit and cyan or tint(dim, 0.8))
  end
  write(name, x, y + 42, 2.5, lit and cyan or tint(dim, 0.9), 0, lit and 3 or 0)
end

-- the VU: its face, the scale, the needle at IN, OUT (in VU, 0 at -12 dB full scale) or GR (down from 0)
local function vu(x, y, w, h)
  local inV, outV, gain = meter.get("in"), meter.get("out"), meter.get("reduction")
  local value
  if meterShows == 2 then
    value = 1 + max(-20, min(0, db(max(gain, 1e-3)))) / 20   -- 0 dB of reduction at the right
  else
    local level = db(meterShows == 0 and inV or outV) + 12   -- 0 VU at -12 dBFS
    value = (max(-20, min(3, level)) + 20) / 23
  end
  needle = needle + (value - needle) * 0.25
  rect(x, y, w, h, { colour = "#0b0b20", fill = true, round = 10 })
  rect(x, y, w, h, { colour = tint(pink, 0.9), round = 10, thick = 3, glow = 8 })
  rect(x + 12, y + 12, w - 24, h - 24, { colour = tint("#fff2c0", 0.10), fill = true, round = 6 })
  local cx, cy, r = x + w * 0.5, y + h - 18, h * 0.72
  for i = 0, 23 do   -- the scale: its last part red
    local t = i / 23
    local a = math.rad(-50 + 100 * t)
    local hot = t > 20 / 23 and meterShows ~= 2
    line(cx + sin(a) * r * 0.86, cy - cos(a) * r * 0.86, cx + sin(a) * r * (i % 4 == 0 and 0.98 or 0.93), cy - cos(a) * r * (i % 4 == 0 and 0.98 or 0.93),
         hot and red or tint(cyan, 0.85), i % 4 == 0 and 2.5 or 1.5, hot and 3 or 0)
  end
  local a = math.rad(-50 + 100 * max(0, min(1, needle)))
  line(cx, cy, cx + sin(a) * r, cy - cos(a) * r, white, 3, 10)
  disc(cx, cy, 6, pink)
  write(meterShows == 2 and "GR" or "VU", cx, y + h * 0.62, 3, tint(cyan, 0.9))
end
-- the meter's own switch: IN, OUT, GR
local function meterSwitch(x, y)
  if tap(x - 70, y - 40, 140, 120) then meterShows = (meterShows + 1) % 3 end
  rect(x - 13, y - 32, 26, 64, { colour = "#12122a", fill = true, round = 8 })
  rect(x - 13, y - 32, 26, 64, { colour = tint(pink, 0.8), round = 8, thick = 2 })
  local ty = y - 22 + meterShows * 22
  rect(x - 8, ty - 9, 16, 18, { colour = pink, fill = true, round = 5, glow = 10 })
  write("METER", x, y + 50, 2.5, tint(pink, 0.95), 0, 3)
  local names = { "IN", "OUT", "GR" }
  local lit = meterShows + 1
  write(names[lit], x + 26, y, 2.5, white, -1)
end

local function front()
  local x0, y0, w, h = 16, 16, 760, 568
  rect(x0, y0, w, h, { colour = night, fill = true, round = 10 })
  rect(x0, y0, w, h, { colour = tint(cyan, 0.75), round = 10, thick = 2, glow = 6 })
  for _, c in ipairs({ { x0 + 16, y0 + 16 }, { x0 + w - 16, y0 + 16 }, { x0 + 16, y0 + h - 16 }, { x0 + w - 16, y0 + h - 16 } }) do
    ring(c[1], c[2], 5, tint(dim, 0.7), 2)
  end
  -- the scanlines over it all
  for yy = y0 + 4, y0 + h - 4, 6 do rect(x0 + 4, yy, w - 8, 1, { colour = tint("#ffffff", 0.025), fill = true }) end
  -- the tubes
  local gain, inV, outV = meter.get("reduction"), meter.get("in"), meter.get("out")
  local squeeze = max(0, min(1, -db(max(gain, 1e-3)) / 12))
  local loudIn = max(0, min(1, (db(inV) + 36) / 36))
  local loudOut = max(0, min(1, (db(outV) + 36) / 36))
  local flicker = 0.92 + 0.08 * sin(frame * 0.37) * sin(frame * 0.11)
  local glow = { 0.35 + 0.65 * squeeze, 0.35 + 0.65 * squeeze, 0.3 + 0.7 * loudOut, 0.3 + 0.7 * loudIn, 0.75 }
  for i = 1, 5 do tube(x0 + 92 + (i - 1) * 144, y0 + 102, "V" .. i, glow[i] * flicker) end
  -- the name, the meter, its switch
  write("2K2M", x0 + 140, y0 + 238, 8, pink, 0, 14)
  write("2K2M", x0 + 144, y0 + 236, 8, tint(cyan, 0.5), 0)
  write("2K2M", x0 + 142, y0 + 237, 8, white, 0)
  write("VARI-MU", x0 + 142, y0 + 280, 3, tint(dim, 1))
  write("COMPRESSOR", x0 + 142, y0 + 300, 3, tint(dim, 1))
  vu(x0 + 280, y0 + 200, 180, 120)
  meterSwitch(x0 + 560, y0 + 236)
  -- the knobs
  knob("thresh", "THRESH", x0 + 92, y0 + 378, 30, cyan)
  knob("attack", "ATTACK", x0 + 230, y0 + 378, 30, green)
  knob("release", "RELEASE", x0 + 368, y0 + 378, 30, amber)
  knob("drive", "DRIVE", x0 + 506, y0 + 378, 30, pink)
  -- the toggles: SIDECHAIN INT / EXT; CHARACTER: the output tube's screen, 75 V clean or 47 V crunch
  toggle("sidechain", "SC", "INT", "EXT", x0 + 650, y0 + 336, cyan)
  toggle("screen", "TONE", "CLEAN", "CRUNCH", x0 + 650, y0 + 422, amber)
  -- the mains and the jacks, under a dashed line
  for xx = x0 + 10, x0 + w - 20, 14 do line(xx, y0 + 470, xx + 7, y0 + 470, tint(dim, 0.4), 1) end
  rect(x0 + 34, y0 + 500, 54, 22, { colour = "#12122a", fill = true, round = 3 })
  write("220V", x0 + 61, y0 + 511, 2, tint(dim, 0.9))
  rect(x0 + 106, y0 + 504, 14, 14, { colour = tint(amber, 0.6), fill = true, round = 7, glow = 12 * flicker })
  local ext = pick("sidechain") == 1
  local stereo = pick("stereo")
  write(stereo == 0 and "MONO" or stereo == 1 and "LINKED" or "DUAL", x0 + 200, y0 + 511, 2.5, tint(green, 0.9), 0, 3)
  local jy = y0 + 506
  jack(x0 + 300, jy, "IN", loudIn > 0.05)
  jack(x0 + 400, jy, "OUT", loudOut > 0.05)
  jack(x0 + 500, jy, "KEY", ext)
end

-- the insert's own, beside the front
local function choice(id, x, y, w, names, colour)
  local at = pick(id)
  for i, n in ipairs(names) do
    local bw = w / #names
    local bx = x + (i - 1) * bw
    if tap(bx, y, bw, 38) then param.set(id, i - 1); at = i - 1; touched = id end
    local lit = at == i - 1
    rect(bx + 3, y, bw - 6, 38, { colour = lit and tint(colour, 0.85) or "#12122a", fill = true, round = 5, glow = lit and 8 or 0 })
    rect(bx + 3, y, bw - 6, 38, { colour = tint(colour, lit and 1 or 0.45), round = 5, thick = 2 })
    write(n, bx + bw * 0.5, y + 19, 2.5, lit and night or tint(colour, 0.9))
  end
end
local function bar(id, name, x, y, w, colour, reduction)
  local v = meter.get(id)
  local t
  if reduction then t = max(0, min(1, -db(max(v, 1e-3)) / 20)) else t = max(0, min(1, (db(v) + 48) / 54)) end
  write(name, x - 12, y + 7, 2.5, tint(colour, 0.95), 1)
  for i = 0, 23 do
    local on = i / 24 < t
    local c = reduction and colour or (i >= 21 and red or i >= 17 and amber or colour)
    rect(x + i * w / 24, y, w / 24 - 3, 14, { colour = on and c or tint(dim, 0.18), fill = true, glow = on and 4 or 0 })
  end
end

local function side()
  local x0, y0, w, h = 792, 16, 592, 568
  rect(x0, y0, w, h, { colour = night, fill = true, round = 10 })
  rect(x0, y0, w, h, { colour = tint(pink, 0.6), round = 10, thick = 2 })
  write("INSERT", x0 + 22, y0 + 26, 3, tint(dim, 1), -1)
  knob("input", "INPUT", x0 + 84, y0 + 110, 30, cyan)
  knob("bias", "BIAS", x0 + 224, y0 + 110, 30, amber)
  knob("mix", "MIX", x0 + 364, y0 + 110, 30, green)
  knob("output", "OUTPUT", x0 + 504, y0 + 110, 30, pink)
  write("SC HPF", x0 + 22, y0 + 210, 2.5, tint(dim, 1), -1)
  choice("sc.hpf", x0 + 22, y0 + 224, w - 44, { "90 HZ", "270 HZ" }, cyan)
  write("STEREO", x0 + 22, y0 + 290, 2.5, tint(dim, 1), -1)
  choice("stereo", x0 + 22, y0 + 304, w - 44, { "MONO", "LINKED", "DUAL" }, green)
  local stereo = pick("stereo")
  write(stereo == 0 and "L+R SUMMED" or stereo == 1 and "ONE DETECTOR" or "TWO DETECTORS", x0 + 22, y0 + 358, 2, tint(dim, 0.9), -1)
  rect(x0 + 22, y0 + 380, w - 44, 80, { colour = "#0b0b20", fill = true, round = 6 })
  rect(x0 + 22, y0 + 380, w - 44, 80, { colour = tint(cyan, 0.4), round = 6, thick = 1 })
  if touched then
    write(param.info(touched).label, x0 + 40, y0 + 400, 2.5, amber, -1)
    write(param.text(touched), x0 + 40, y0 + 432, 5, white, -1, 6)
  else
    write("TURN A KNOB", x0 + 40, y0 + 420, 3, tint(dim, 0.8), -1)
  end
  bar("in", "IN", x0 + 80, y0 + 484, w - 110, cyan)
  bar("out", "OUT", x0 + 80, y0 + 510, w - 110, green)
  bar("reduction", "GR", x0 + 80, y0 + 536, w - 110, pink, true)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  local x, y, d, p = draw.pointer()
  px, py, down, pressed = x or -1, y or -1, d or false, p or false
  s = min(w / W, h / H)
  ox, oy = (w - W * s) * 0.5, (h - H * s) * 0.5
  rect(0, 0, W, H, { colour = "#03030c", fill = true, round = 6 })
  front()
  side()
end
