
-- SHER's panel: a Sherman-like filterbank's face, drawn whole (no panel.json; `presets` comes from
-- presets.lua, put in front of this; see scripture/brain/cells.md, "Panels" and cells/sher.md).
--
-- From the top: the edge with the preset and the levels; the face, its knobs where the hardware has
-- them, their pointers in its colours; the front, where the rest stands in coloured sections. A
-- knob's name turns into its value while it is turned; two quick taps put it back where a fresh cell
-- has it. A switch goes the way it is tapped, a three-way one back to the middle at a second tap.

local floor, max, min, abs = math.floor, math.max, math.min, math.abs
local W, H = 1660, 740                -- what it is drawn in, scaled to fit
local s, ox, oy = 1, 0, 0
local ink, slate, steel, paper = "#2c3340", "#4b5565", "#c9cdd8", "#e6e8ee"
local teal, yellow, orange, white, red, cyan = "#1cc4be", "#ffe21a", "#ff6a2a", "#f6f6f6", "#ff2f2a", "#35dfee"
local function tint(hex, a) return string.format("%s%02x", hex, floor(max(0, min(1, a)) * 255 + 0.5)) end
local function pick(id) return floor(param.get(id) + 0.5) end

local px, py, down, pressed = nil, nil, false, false
local grab = nil                      -- the knob held
local last = { id = "", at = -100 }   -- the knob tapped last, and when
local touched = nil                   -- the knob the window shows
local frame = 0
local open = false                    -- the list of presets
local chosen = 1                      -- the preset loaded last

-- drawing in the panel's own units
local function rect(x, y, w, h, o)
  o.round = (o.round or 0) * s
  o.thick = o.thick and max(1, o.thick * s)
  o.glow = (o.glow or 0) * s
  draw.rect(ox + x * s, oy + y * s, w * s, h * s, o)
end
local function line(x1, y1, x2, y2, colour, thick)
  draw.line(ox + x1 * s, oy + y1 * s, ox + x2 * s, oy + y2 * s, { colour = colour, thick = max(1, (thick or 1.4) * s) })
end
local function disc(x, y, r, colour) draw.circle(ox + x * s, oy + y * s, r * s, { colour = colour, fill = true }) end
local function ring(x, y, r, colour, thick) draw.circle(ox + x * s, oy + y * s, r * s, { colour = colour, thick = max(1, (thick or 1.4) * s) }) end
-- text centred on x, or from it (align "left"), or up to it ("right"); y its middle
local function text(t, x, y, size, colour, align)
  local w, h = 300, size * 1.3
  local x0 = align == "left" and x or align == "right" and x - w or x - w * 0.5
  draw.text(t, ox + x0 * s, oy + (y - h * 0.5) * s, { w = w * s, h = h * s, size = size * s, colour = colour or ink, align = align or "center" })
end
local function tap(x, y, w, h)
  return pressed and px >= ox + x * s and px < ox + (x + w) * s and py >= oy + y * s and py < oy + (y + h) * s
end
local function led(x, y, r, colour, lit)
  disc(x, y, r * 1.35, "#39404c")
  if lit > 0.04 then rect(x - r, y - r, 2 * r, 2 * r, { colour = tint(colour, 0.25 + 0.75 * lit), fill = true, round = r, glow = r * 1.5 * lit })
  else disc(x, y, r, "#d9dce2") end
end
local function triangle(x, y, r, way, colour)   -- way -1 up, 1 down
  for i = 0, 9 do
    local half = r * (1 - i / 10)
    line(x - half, y + way * r * i / 10, x + half, y + way * r * i / 10, colour, r / 6)
  end
end

-- what is printed on a knob's band
local ten = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" }
local ratios = { "F", "1", "1.5", "2", "3", "4", "5", "6", "7", "8", "9", "16" }
local marks = {}
local function places(n)
  if not marks[n] then
    local m = {}
    for i = 1, n do
      local a = math.rad(135 + 270 * (i - 1) / (n - 1))
      m[i] = { math.cos(a), math.sin(a) }
    end
    marks[n] = m
  end
  return marks[n]
end

-- a knob: o = {mark, cap, numbers, name, at (where the name goes, above its middle), size, off}
local function knob(id, x, y, r, o)
  local reach = r * 1.55
  if tap(x - reach, y - reach, 2 * reach, 2 * reach) then
    if last.id == id and frame - last.at < 22 then param.set(id, param.info(id).default); last.at = -100
    else last.id, last.at = id, frame end
    grab, touched = id, id
  end
  draw.knob(id, ox + x * s, oy + y * s, r * s, { band = o.off and "#8f96a3" or slate, colour = o.mark or white, cap = o.cap })
  if o.numbers then
    for i, m in ipairs(places(#o.numbers)) do
      text(o.numbers[i], x + m[1] * r * 1.31, y + m[2] * r * 1.31, r * 0.36, white)
    end
  end
  if o.name then
    local held = grab == id
    text(held and param.text(id) or o.name, x, y - (o.at or reach + 11), o.size or 15, held and "#c2410c" or tint(ink, o.off and 0.5 or 1))
  end
end

-- a toggle switch on its nut. names = {up, middle or nil, down}, the middle one only in the window
local function switch(id, x, y, names, size)
  local count = names[3] and 3 or 2
  local at = pick(id)
  if tap(x - 34, y - 38, 68, 76) then
    local way = py < oy + y * s and 0 or count - 1
    if count == 3 and at == way then way = 1 elseif count == 2 and at == way then way = 1 - way end
    param.set(id, way)
    at, touched = way, id
  end
  for i = 0, 5 do
    local a, b = math.rad(60 * i), math.rad(60 * i + 60)
    line(x + math.cos(a) * 13, y + math.sin(a) * 13, x + math.cos(b) * 13, y + math.sin(b) * 13, "#6f7683", 3)
  end
  disc(x, y, 12, "#aab0bb")
  disc(x, y, 7.5, "#3c424d")
  local ty = y + (at == 0 and -14 or at == count - 1 and 14 or 0)
  line(x, y, x, ty, "#8b919c", 8)
  disc(x, ty, 6.5, "#eceef2")
  disc(x - 1.5, ty - 1.5, 3, "#ffffff")
  text(names[1], x, y - 30, size or 12, tint(ink, at == 0 and 1 or 0.72))
  text(names[count], x, y + 30, size or 12, tint(ink, at == count - 1 and 1 or 0.72))
end

-- a key that goes on to its next choice, its name over it
local function key(id, name, x, y, w, h, colour)
  local info = param.info(id)
  local at = pick(id)
  if tap(x, y, w, h) then
    at = (at + 1) % (floor(info.max + 0.5) + 1)
    param.set(id, at)
    touched = id
  end
  text(name, x + w * 0.5, y + 7, 11, tint(ink, 0.85))
  local options = info.options
  local shown = options and options[at + 1] or (at > 0 and "ON" or "OFF")
  local lit = shown ~= "OFF"
  local ky, kh = y + 15, h - 19
  rect(x + 2, ky, w - 4, kh, { colour = lit and "#fbfbfc" or "#a9afbb", fill = true, round = 4 })
  rect(x + 2, ky, w - 4, kh, { colour = "#4b5565", round = 4, thick = 1 })
  if lit then rect(x + w * 0.28, ky + kh - 6, w * 0.44, 3, { colour = colour, fill = true }) end
  text(shown, x + w * 0.5, ky + kh * 0.46, min(13, (w - 8) / max(3, #shown) * 1.55), lit and ink or "#5d6572")
end

-- presets
local settings = nil
local skip = { gate = true, quality = true, power = true }   -- the machine's, not the sound's
local function load_(i)
  settings = settings or param.list()
  local p = presets[i][2]
  for _, id in ipairs(settings) do
    if not skip[id] then
      local v = p[id] or param.info(id).default
      if abs(param.get(id) - v) > 1e-5 then param.set(id, v) end
    end
  end
  chosen = i
end
local function changed()
  settings = settings or param.list()
  local p = presets[chosen][2]
  for _, id in ipairs(settings) do
    if not skip[id] and abs(param.get(id) - (p[id] or param.info(id).default)) > 0.002 * max(1, abs(param.get(id))) then return true end
  end
  return false
end
local edited, checked = true, false

-- a throw of the dice over the face, its output kept in hand
local function dice()
  local function any(id, a, b) param.set(id, a + (b - a) * math.random()) end
  any("input", 5, 9.5)
  for _, f in ipairs({ "f1", "f2" }) do
    any(f .. "_freq", 2, 8); any(f .. "_env", -0.8, 0.8); any(f .. "_reso", 2, 8.8)
    param.set(f .. "_lbh", ({ 0, 2.5, 5, 7.5, 10 })[math.random(5)]); any(f .. "_corr", 2, 8)
  end
  param.set("harm", math.random() < 0.6 and 0 or math.random(11))
  any("par_ser", 0, 10)
  param.set("fm", math.random() < 0.6 and 0 or 6 * math.random())
  param.set("am", math.random() < 0.7 and 0 or 6 * math.random())
  any("lfo_speed", 1, 8); param.set("lfo_depth", math.random() < 0.4 and 0 or -6 + 12 * math.random())
  for _, id in ipairs({ "adsr_a", "adsr_d", "adsr_r", "fol_a", "fol_r" }) do param.set(id, 6 * math.random() ^ 2) end
  any("adsr_s", -3, 4); any("fol_sens", -2, 4)
  param.set("mod_src", math.random(0, 1)); param.set("lfo_sync", math.random(0, 1)); param.set("fm_src_sh", math.random(0, 2))
  if pick("safety") == 0 then param.set("safety", 2) end
end

local function plain(label, x, y, w, h)   -- a key on the top edge
  local hit = tap(x, y, w, h)
  rect(x, y, w, h, { colour = hit and "#ffffff" or "#d8dbe3", fill = true, round = 5 })
  rect(x, y, w, h, { colour = slate, round = 5, thick = 1.2 })
  text(label, x + w * 0.5, y + h * 0.5, 14, ink)
  return hit
end

local function level(id, name, x, y, w)
  local v = max(meter.get(id), 1e-6)
  local dB = 20 * math.log(v, 10)
  local t = max(0, min(1, (dB + 48) / 54))
  text(name, x - 8, y + 5, 11, ink, "right")
  for i = 0, 17 do
    local lit = i / 18 < t
    local c = i >= 16 and "#ff3b2e" or i >= 13 and "#ffc21f" or "#35c46a"
    rect(x + i * w / 18, y, w / 18 - 2, 10, { colour = lit and c or "#9aa1ad", fill = true })
  end
end

local function top()
  rect(0, 0, W, 56, { colour = "#b9beca", fill = true, round = 8 })
  rect(0, 30, W, 26, { colour = "#c3c8d3", fill = true })
  line(0, 56, W, 56, "#f4f5f8", 2)
  if plain("<", 24, 9, 56, 38) then load_((chosen - 2) % #presets + 1); edited = false end
  -- the window: the preset, a tap opens the list
  if tap(86, 9, 330, 38) then open = not open end
  rect(86, 9, 330, 38, { colour = "#141920", fill = true, round = 5 })
  if frame % 10 == 0 or not checked then edited, checked = changed(), true end
  text(string.format("%02d", chosen), 100, 28, 18, "#7fe9f2", "left")
  text(presets[chosen][1] .. (edited and " *" or ""), 136, 28, 18, "#e9fbfd", "left")
  triangle(400, open and 31 or 25, 6, open and -1 or 1, "#7fe9f2")
  if plain(">", 422, 9, 56, 38) then load_(chosen % #presets + 1); edited = false end
  if plain("INIT", 496, 9, 70, 38) then load_(1); edited = false end
  if plain("DICE", 572, 9, 70, 38) then dice() end
  -- what is being turned, and where filter 1 stands
  rect(664, 9, 480, 38, { colour = "#141920", fill = true, round = 5 })
  local hz = meter.get("hertz")
  text("FILTER 1", 680, 28, 11, "#7fe9f2", "left")
  text(hz <= 0 and "-" or hz >= 1000 and string.format("%.2f kHz", hz / 1000) or string.format("%.0f Hz", hz), 742, 28, 18, "#e9fbfd", "left")
  if touched then
    local name = param.info(touched).label
    text(name, 880, 28, 11, "#7fe9f2", "left")
    text(param.text(touched), 1130, 28, 18, "#e9fbfd", "right")
  end
  level("in", "IN", 1200, 14, 430)
  level("out", "OUT", 1200, 33, 430)
end

local function group(x1, x2, mid, y, n)   -- a filter's line, its number in a ring
  line(x1, y, x2, y, slate, 1.5)
  line(mid - 120, y, mid + 120, y, slate, 4)
  disc(mid, y, 14, steel)
  ring(mid, y, 14, slate, 3)
  text(n, mid, y, 18, slate)
end

-- the filter shapes' little pictures: a low pass, a band pass, a high pass
local function slope(x, y, way)
  if way == 0 then line(x - 8, y + 5, x, y - 5, slate, 2); line(x, y - 5, x + 8, y + 5, slate, 2); return end
  line(x - way * 8, y - 5, x, y - 5, slate, 2); line(x, y - 5, x + way * 7, y + 5, slate, 2)
end

local function face()
  rect(0, 57, W, 421, { colour = steel, fill = true })
  rect(0, 57, W, 60, { colour = "#d3d7e0", fill = true })
  -- the name, and the preset's number where the hardware has its own
  text("SHER", 128, 124, 62, slate)
  rect(26, 160, 204, 5, { colour = slate, fill = true })
  text("D U A L   F I L T E R B A N K", 128, 178, 12, slate)
  ring(128, 300, 62, slate, 9)
  text(tostring(chosen), 128, 300, 64, slate)

  switch("hi_eq", 262, 118, { "HI BOOST", "", "HI CUT" })
  switch("sens_lim", 294, 212, { "SENSITRIG", "", "LIMIT" })
  switch("transpose", 262, 306, { "+ OCTAVE", "", "+ QUINT" })
  switch("track", 294, 400, { "TRACK", "", "TRACK LOW" })
  led(262, 400, 4.5, "#ffd21f", pick("track") ~= 1 and 1 or 0)

  local follower = pick("mod_src") == 1
  local held, gate = meter.get("adsr"), meter.get("gate")
  -- the lines of the print
  line(562, 86, 672, 86, tint(slate, 0.7))
  line(708, 86, 975, 86, tint(slate, 0.7))
  line(975, 86, 975, 98, tint(slate, 0.7))
  line(1447, 182, 1409, 205, tint(slate, 0.55))
  line(1447, 182, 1486, 205, tint(slate, 0.55))

  local small = 26
  knob("input", 408, 138, small, { mark = teal, numbers = ten, name = "INPUT" })
  led(444, 84, 4.5, "#ff3b2e", meter.get("in") > 0.9 and 1 or 0)
  knob("fm", 480, 206, small, { mark = teal, numbers = ten, name = "FM" })
  led(536, 104, 4.5, "#ff9a1f", gate)
  text("TRIG", 536, 84, 12, ink)
  if follower then
    knob("fol_a", 582, 206, small, { mark = yellow, numbers = ten, name = "A" })
    knob("adsr_d", 690, 138, small, { mark = yellow, numbers = ten, name = "D", off = true })
    knob("fol_sens", 799, 206, small, { mark = yellow, name = "SENS." })
    knob("fol_r", 900, 206, small, { mark = yellow, numbers = ten, name = "R" })
  else
    knob("adsr_a", 582, 206, small, { mark = yellow, numbers = ten, name = "A" })
    knob("adsr_d", 690, 138, small, { mark = yellow, numbers = ten, name = "D" })
    knob("adsr_s", 799, 206, small, { mark = yellow, name = "S" })
    knob("adsr_r", 900, 206, small, { mark = yellow, numbers = ten, name = "R" })
  end
  text("-", 772, 244, 16, ink); text("+", 826, 244, 16, ink)
  led(952, 206, 4.5, "#ffd21f", min(1, abs(held)))
  switch("mod_src", 975, 138, { "ADSR", "FOLLOW" })

  local lfo = 1 - 2 * abs(meter.get("lfo") - 0.5)
  knob("lfo_speed", 1060, 138, small, { mark = teal, numbers = ten, name = "SPEED" })
  led(1118, 100, 4.5, "#ff3b2e", lfo)
  knob("lfo_depth", 1176, 138, small, { mark = teal, name = "DEPTH" })
  text("-", 1149, 178, 16, ink); text("+", 1203, 178, 16, ink)
  switch("ar_trig", 1030, 236, { "LFO FREE", "AR TRIG" })
  -- two arrows in a ring: the LFO
  rect(1096, 196, 34, 52, { colour = slate, round = 17, thick = 5 })
  triangle(1113, 216, 7, -1, slate); triangle(1113, 228, 7, 1, slate)
  knob("am", 1300, 138, small, { mark = teal, numbers = ten, name = "AM" })

  knob("par_ser", 1447, 138, small, { mark = orange, name = "PAR < > SER" })
  knob("byp_eff", 1566, 138, small, { mark = white, name = "BYP < > EFF" })
  local ar = pick("ar_on") == 1
  knob("ar_a", 1389, 252, small, { mark = teal, numbers = ten, name = "A", off = not ar })
  knob("ar_r", 1506, 252, small, { mark = teal, numbers = ten, name = "R", off = not ar })
  led(1447, 252, 4.5, "#ff9a1f", ar and meter.get("ar") or 0)
  local on = pick("power") == 1
  if tap(1576, 210, 80, 84) then param.set("power", on and 0 or 1); on = not on end
  text("EFF ON ?", 1612, 226, 12, ink)
  ring(1612, 256, 15, slate, 3)
  led(1612, 256, 9, "#36e07a", on and param.get("byp_eff") > 0.05 and 1 or 0)

  local y, names = 392, 70
  for i, f in ipairs({ { "f1", 384, 506, 623, 741, 861 }, { "f2", 1098, 1216, 1334, 1450, 1569 } }) do
    local id = f[1]
    local locked = i == 2 and pick("harm") > 0
    knob(id .. "_freq", f[2], y, 33, { cap = locked and "#8fb9be" or cyan, numbers = ten, name = "FREQ " .. i, at = names, size = 17 })
    local slave = locked and pick("track") == 1
    knob(id .. "_env", f[3], y, small, { mark = yellow, at = names, off = slave, name = "" })
    if grab == id .. "_env" then text(param.text(id .. "_env"), f[3], y - names, 15, "#c2410c") else triangle(f[3], y - names + 8, 10, -1, slate) end
    triangle(f[3], y + 48, 10, 1, slate)
    text("+", f[3] + 46, y - 22, 16, ink); text("-", f[3] + 46, y + 24, 16, ink)
    knob(id .. "_reso", f[4], y, small, { mark = orange, numbers = ten, name = "RESO " .. i, at = names, size = 17 })
    knob(id .. "_lbh", f[5], y, small, { mark = white, name = "", at = names })
    if grab == id .. "_lbh" then text(param.text(id .. "_lbh"), f[5], y - names, 15, "#c2410c") else slope(f[5], y - names + 6, 0) end
    slope(f[5] - 38, y + 46, 1); slope(f[5] + 38, y + 46, -1)
    knob(id .. "_corr", f[6], y, small, { mark = red, name = "", at = names })
    if grab == id .. "_corr" then text(param.text(id .. "_corr"), f[6], y - names, 15, "#c2410c") end
    text("-B", f[6] - 34, y + 47, 13, ink); text("-B+LH", f[6] + 34, y + 47, 13, ink)
  end
  knob("harm", 980, y, 37, { cap = cyan, numbers = ratios, name = "HARMONICS", at = 74, size = 17 })
  group(384, 861, 623, 463, "1")
  group(980, 1569, 1334, 463, "2")
end

-- the front's sections: title, colour, x, width
local function section(name, colour, x, w)
  rect(x, 486, w, 248, { colour = "#dfe2e9", fill = true, round = 6 })
  rect(x, 486, w, 248, { colour = tint(colour, 0.14), fill = true, round = 6 })
  rect(x, 486, w, 20, { colour = colour, fill = true, round = 6 })
  rect(x, 498, w, 8, { colour = colour, fill = true })
  text(name, x + w * 0.5, 496, 13, "#ffffff")
end
local function row(x, w, list, mark, off)
  local pitch = w / #list
  for i, k in ipairs(list) do
    knob(k[1], x + pitch * (i - 0.5), 560, 18, { mark = k[3] or mark, name = k[2], size = 11.5, at = 39, off = off })
  end
end
local function keys(x, w, y, list, colour)
  local pitch = w / #list
  for i, k in ipairs(list) do key(k[1], k[2], x + pitch * (i - 1) + 3, y, pitch - 6, 66, colour) end
end

local function eqCurve(x, y, w, h)
  rect(x, y, w, h, { colour = "#141920", fill = true, round = 4 })
  line(x + 4, y + h * 0.36, x + w - 4, y + h * 0.36, "#3a4452", 1)
  local lo, mid, hi = param.get("eq_low"), param.get("eq_mid"), param.get("eq_hi")
  local fl, fh = math.log(param.get("eq_lof"), 2), math.log(param.get("eq_hif"), 2)
  local on = pick("pre_eq") == 1
  local bx, by
  for i = 0, 30 do
    local f = 4.3 + i / 30 * 10
    local a, b = 1 / (1 + math.exp((f - fl) * 2.2)), 1 / (1 + math.exp((fh - f) * 2.2))
    local dB = lo * a + hi * b + mid * max(0, 1 - a - b)
    local nx, ny = x + 4 + (w - 8) * i / 30, y + h * 0.36 - dB / 36 * h * 0.86
    ny = max(y + 3, min(y + h - 3, ny))
    if bx then line(bx, by, nx, ny, on and "#7dff9a" or "#5d6a78", 2) end
    bx, by = nx, ny
  end
end

local function bar(name, x, y, w, v, colour)
  text(name, x, y + 5, 11, ink, "left")
  rect(x + 34, y, w - 34, 11, { colour = "#9aa1ad", fill = true, round = 2 })
  v = max(-1, min(1, v))
  if abs(v) > 0.01 then rect(x + 34, y, (w - 34) * abs(v), 11, { colour = colour, fill = true, round = 2 }) end
end

local function front()
  rect(0, 478, W, 262, { colour = "#a7adba", fill = true, round = 8 })
  rect(0, 478, W, 12, { colour = "#a7adba", fill = true })
  line(0, 479, W, 479, "#f1f2f6", 2)

  local c = "#b98a00"
  section("TRIGGER", c, 8, 232)
  knob("trig", 52, 560, 18, { mark = yellow, name = "TRIG", size = 11.5, at = 39 })
  do   -- both envelopes by hand, as long as it is held
    local x, y, w, h = 96, 526, 136, 54
    if tap(x, y, w, h) then param.set("gate", 1); grab = "gate" end
    local lit = grab == "gate"
    rect(x, y, w, h, { colour = lit and "#ffb000" or "#39404c", fill = true, round = 6, glow = lit and 6 or 0 })
    text("HIT", x + w * 0.5, y + h * 0.5, 20, lit and ink or "#ffe9b0")
  end
  keys(10, 228, 594, { { "audio_adsr", "AUDIO ADSR" }, { "audio_ar", "AUDIO AR" }, { "trig_src", "FROM" } }, c)
  keys(10, 228, 664, { { "ar_on", "AR" }, { "adsr_fast", "ADSR FAST" }, { "ar_fast", "AR FAST" } }, c)

  c = "#128c8c"
  section("MOTION", c, 248, 194)
  row(250, 190, { { "a2spd", "A>SPEED" }, { "a2dep", "A>DEPTH" }, { "fol_focus", "FOCUS", yellow } }, teal)
  keys(250, 190, 594, { { "lfo_sync", "LFO SYNC" }, { "fol_src", "FOLLOWS" } }, c)
  bar("ENV", 258, 674, 174, meter.get("adsr"), "#ffc21f")
  bar("AR", 258, 693, 174, meter.get("ar"), "#ff8a1f")
  bar("LFO", 258, 712, 174, 1 - 2 * abs(meter.get("lfo") - 0.5), teal)

  c = "#7357c4"
  section("FM + AM", c, 450, 168)
  row(452, 164, { { "fm_sc", "FM SC" }, { "am_sc", "AM SC" } }, teal)
  keys(452, 164, 594, { { "fm_src", "FM FROM" }, { "am_src", "AM FROM" } }, c)
  keys(452, 164, 664, { { "fm_src_sh", "FM WAVE" } }, c)

  c = "#d4571c"
  section("CHARACTER", c, 626, 306)
  local custom = pick("character") == 3
  row(628, 302, { { "noise", "NOISE" }, { "hum", "HUM" }, { "fm_bleed", "FM BLEED" }, { "asym", "ASYM" } }, orange, not custom)
  for i, name in ipairs({ "CLEAN", "MEASURED", "AGED", "CUSTOM" }) do
    local x, y = 632 + (i - 1) % 2 * 112, 604 + floor((i - 1) / 2) * 64
    if tap(x, y, 108, 56) then param.set("character", i - 1) end
    local lit = pick("character") == i - 1
    rect(x, y, 108, 56, { colour = lit and "#fbfbfc" or "#a9afbb", fill = true, round = 4 })
    rect(x, y, 108, 56, { colour = slate, round = 4, thick = 1 })
    if lit then rect(x + 30, y + 46, 48, 4, { colour = c, fill = true }) end
    text(name, x + 54, y + 26, 13, lit and ink or "#5d6572")
  end
  knob("lfo_bleed", 892, 672, 18, { mark = orange, name = "LFO BLEED", size = 11.5, at = 39 })

  c = "#3f8f47"
  section("PRE EQ", c, 940, 306)
  row(942, 302, { { "eq_low", "LOW" }, { "eq_mid", "MID" }, { "eq_hi", "HIGH" }, { "eq_lof", "LO FREQ" }, { "eq_hif", "HI FREQ" } }, "#8dff9d", pick("pre_eq") == 0)
  key("pre_eq", "EQ", 944, 594, 76, 136, c)
  eqCurve(1026, 608, 212, 118)

  c = "#b8322e"
  section("OUT", c, 1254, 398)
  row(1256, 394, { { "trim", "TRIM" }, { "out1_main", "1 > MAIN" }, { "wet", "WET" }, { "output", "OUTPUT" }, { "width", "WIDTH" }, { "ceiling", "CEILING" } }, white)
  keys(1256, 394, 594, { { "source", "SOURCE" }, { "outputs", "OUTPUTS" }, { "safety", "SAFETY" } }, c)
  keys(1256, 394, 664, { { "curve", "BYP EFF CURVE" }, { "quality", "QUALITY" } }, c)
end

local function list()
  rect(0, 57, W, 683, { colour = "#20262f", fill = true, round = 8 })
  local columns, rows = 8, 12
  local tw, th = (W - 24) / columns, 672 / rows
  for i, p in ipairs(presets) do
    local x, y = 12 + floor((i - 1) / rows) * tw, 64 + (i - 1) % rows * th
    if tap(x, y, tw, th) then load_(i); open, edited = false, false end
    local lit = i == chosen
    rect(x + 3, y + 3, tw - 6, th - 6, { colour = lit and cyan or "#343c48", fill = true, round = 5 })
    text(string.format("%02d", i), x + 14, y + th * 0.5, 13, lit and "#0b3a40" or "#7fe9f2", "left")
    text(p[1], x + 40, y + th * 0.5, 14.5, lit and "#0b2226" or "#e6e9ef", "left")
  end
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  px, py, down, pressed = draw.pointer()
  px, py = px or -1, py or -1
  if not down then
    if grab == "gate" then param.set("gate", 0) end
    grab = nil
  end
  s = min(w / W, h / H)
  ox, oy = (w - W * s) * 0.5, (h - H * s) * 0.5
  local was = open
  top()
  if was then list() else face(); front() end
end
