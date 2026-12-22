-- METASONIX's panel: the MODEL's own front, drawn whole after photographs of the units (no panel.json;
-- see scripture/brain/cells.md, "Panels", and cells/metasonix.md), the four models in tabs above it,
-- and beside it the insert's back: INPUT, OUTPUT, MIX, B+, the CV jack, OUTPUTS, the levels.
--
--  TX-1: a black crinkle box, the two tubes glowing behind a purple window (the neon's light in it), a
--        green LED, four black knobs, three jacks.
--  TX-2: a yellow box, a black sub-panel with Dymo labels and yellow-capped knobs, the red jewel lamp
--        (the vactrol's LED), the jacks with their labels.
--  TM-1: a yellow box around a Ballantine PEAK TO PEAK VOLTS meter (the outputs' swing), its range
--        dial the LEVEL, four knobs and the RANGE toggle, Dymo labels.
--  TM-7: a yellow panel on a wooden box, ULTRA DISTORTION SCROTUM SMASHER TM-7, three big fluted black
--        knobs, two bat toggles, the red LED, the jacks in their box.
-- A knob is turned by dragging; two quick taps put it back where a fresh unit has it; a toggle flips
-- at a tap.

local floor, max, min, abs, sin, cos, sqrt, log, pi = math.floor, math.max, math.min, math.abs, math.sin, math.cos, math.sqrt, math.log, math.pi
local W, H = 1600, 600
local s, ox, oy = 1, 0, 0
local yellow, ink, dymo = "#f2e21c", "#141414", "#1b1b1b"
local function tint(hex, a) return string.format("%s%02x", hex, floor(max(0, min(1, a)) * 255 + 0.5)) end
local function pick(id) return floor(param.get(id) + 0.5) end

local px, py, down, pressed = -1, -1, false, false
local touched = nil
local last = { id = "", at = -100 }
local frame = 0

local function rect(x, y, w, h, o)
  o.round = (o.round or 0) * s
  o.thick = o.thick and max(1, o.thick * s)
  o.glow = (o.glow or 0) * s
  draw.rect(ox + x * s, oy + y * s, w * s, h * s, o)
end
local function line(x1, y1, x2, y2, colour, thick)
  draw.line(ox + x1 * s, oy + y1 * s, ox + x2 * s, oy + y2 * s, { colour = colour, thick = max(1, (thick or 2) * s) })
end
local function disc(x, y, r, colour) draw.circle(ox + x * s, oy + y * s, r * s, { colour = colour, fill = true }) end
local function ring(x, y, r, colour, thick) draw.circle(ox + x * s, oy + y * s, r * s, { colour = colour, thick = max(1, (thick or 2) * s) }) end
local function text(t, x, y, size, colour, align)
  local w, h = 600, size * 1.3
  local x0 = align == "left" and x or align == "right" and x - w or x - w * 0.5
  draw.text(t, ox + x0 * s, oy + (y - h * 0.5) * s, { w = w * s, h = h * s, size = size * s, colour = colour or ink, align = align or "center" })
end
local function tap(x, y, w, h)
  return pressed and px >= ox + x * s and px < ox + (x + w) * s and py >= oy + y * s and py < oy + (y + h) * s
end
local function screw(x, y)
  disc(x, y, 6, "#2a2a2a"); disc(x - 1, y - 1, 5, "#8f9295"); line(x - 4, y + 2, x + 4, y - 2, "#3a3a3a", 1.6)
end
local function jack(x, y, name, colour)
  disc(x, y, 15, "#a9acb0"); ring(x, y, 15, "#6b6e72", 2); disc(x, y, 10, "#d6d8db"); disc(x, y, 6.5, "#0c0c0c")
  if name then text(name, x, y + 30, 13, colour or ink) end
end
-- a Dymo strip: white raised letters on black tape
local function label(t, x, y, size)
  size = size or 15
  local w = #t * size * 0.78 + 18
  rect(x - w * 0.5, y - size * 0.8, w, size * 1.6, { colour = dymo, fill = true, round = 2 })
  text(t, x, y, size, "#f4f4f0")
end
local function lamp(x, y, r, colour, lit)
  disc(x, y, r, tint(colour, 0.3 + 0.7 * lit))
  if lit > 0.03 then rect(x - r, y - r, 2 * r, 2 * r, { colour = tint(colour, 0.5 + 0.5 * lit), fill = true, round = r, glow = r * 2.5 * lit }) end
  disc(x - r * 0.3, y - r * 0.35, r * 0.3, tint("#ffffff", 0.2 + 0.6 * lit))
end

-- a knob: the core's knob under it does the dragging; this is what shows. style: "black" (a small
-- black knob with a white line), "yellow" (a black skirt, a yellow cap), "fluted" (a big scalloped one)
local function dir(t) local a = math.rad(-135 + 270 * t); return sin(a), -cos(a) end
local function knob(id, x, y, r, style)
  if tap(x - r * 1.3, y - r * 1.3, r * 2.6, r * 2.6) then
    if last.id == id and frame - last.at < 22 then param.set(id, param.info(id).default); last.at = -100
    else last.id, last.at = id, frame end
    touched = id
  end
  draw.knob(id, ox + x * s, oy + y * s, r * s, { band = "#00000000", cap = "#111111" })
  local info = param.info(id)
  local dx, dy = dir((param.get(id) - info.min) / (info.max - info.min))
  disc(x + 3, y + 4, r * 1.05, tint("#000000", 0.35))   -- its shadow
  if style == "fluted" then
    for i = 0, 8 do
      local a = i * 2 * pi / 9
      disc(x + sin(a) * r * 0.86, y - cos(a) * r * 0.86, r * 0.24, "#0d0d0d")
    end
    disc(x, y, r * 0.9, "#0d0d0d")
    ring(x, y, r * 0.62, "#2a2a2a", 3)
    disc(x, y, r * 0.58, "#121212")
    disc(x - r * 0.2, y - r * 0.25, r * 0.22, "#262626")
    line(x + dx * r * 0.62, y + dy * r * 0.62, x + dx * r * 0.98, y + dy * r * 0.98, "#d8d8d8", 3)
  elseif style == "yellow" then
    disc(x, y, r, "#0f0f0f")
    for i = 0, 23 do
      local a = math.rad(i * 15)
      line(x + sin(a) * r * 0.82, y - cos(a) * r * 0.82, x + sin(a) * r, y - cos(a) * r, "#2c2c2c", 1.5)
    end
    line(x + dx * r * 0.7, y + dy * r * 0.7, x + dx * r * 1.0, y + dy * r * 1.0, "#e8e8e8", 3)
    disc(x, y + r * 0.12, r * 0.66, "#c9b70f")
    disc(x, y, r * 0.66, yellow)
    disc(x - r * 0.18, y - r * 0.2, r * 0.2, tint("#ffffff", 0.45))
  else
    disc(x, y, r, "#0f0f0f")
    for i = 0, 29 do
      local a = math.rad(i * 12)
      line(x + sin(a) * r * 0.84, y - cos(a) * r * 0.84, x + sin(a) * r, y - cos(a) * r, "#2b2b2b", 1.5)
    end
    disc(x, y, r * 0.72, "#161616")
    disc(x - r * 0.2, y - r * 0.24, r * 0.26, "#262626")
    line(x + dx * r * 0.15, y + dy * r * 0.15, x + dx * r * 0.82, y + dy * r * 0.82, "#f0f0f0", max(2, r * 0.09))
  end
end
-- a bat toggle on its nut: on with the lever up
local function toggle(id, x, y)
  local on = pick(id) == 1
  if tap(x - 34, y - 40, 68, 80) then param.set(id, on and 0 or 1); on = not on; touched = id end
  disc(x, y, 15, "#9b9ea3"); ring(x, y, 15, "#5d6064", 2); disc(x, y, 8, "#55585c")
  local ty = y + (on and -26 or 26)
  line(x, y, x, ty, "#d9dbde", 7)
  disc(x, ty, 5.5, "#f2f3f5")
end

-- the models' fronts, each in the box x 20..1000, y 70..590
local function tx1()
  rect(330, 74, 340, 512, { colour = "#0e0e0e", fill = true, round = 8 })
  for i = 0, 140 do   -- the crinkle
    local gx, gy = 340 + (i * 97) % 320, 84 + (i * 61) % 492
    disc(gx, gy, 1.2, "#1c1c1c")
  end
  for _, p in ipairs({ { 350, 96 }, { 650, 96 }, { 350, 290 }, { 650, 290 } }) do screw(p[1], p[2]) end
  lamp(500, 92, 6, "#39e05a", 1)   -- the power LED
  -- the window: the purple filter, the 12AU6 and the 13Z10 behind it, the neon glowing with STRANGLE
  local glow = meter.get("glow")
  disc(500, 190, 92, "#3a0a4a")
  disc(500, 190, 88, tint("#9b2fd6", 0.75 + 0.25 * glow))
  rect(412, 196, 176, 4, { colour = tint("#5a1080", 0.8), fill = true })
  for _, tx in ipairs({ 462, 540 }) do
    rect(tx - 16, 210, 32, 46, { colour = tint("#c58cf0", 0.55), fill = true, round = 12 })
    rect(tx - 9, 222, 18, 22, { colour = tint("#ff8a3c", 0.6 + 0.3 * glow), fill = true, round = 4, glow = 10 })
  end
  if glow > 0.02 then rect(486, 176, 28, 14, { colour = tint("#ff6a1a", glow), fill = true, round = 7, glow = 26 * glow }) end
  ring(500, 190, 92, "#050505", 4)
  -- the knobs: LEVEL and GRIND, STRANGLE and POUND
  knob("tx1level", 420, 352, 30, "black"); knob("grind", 580, 352, 30, "black")
  knob("strangle", 420, 446, 24, "black"); knob("pound", 580, 446, 24, "black")
  text("LEVEL", 420, 312, 12, "#9a9a9a"); text("GRIND", 580, 312, 12, "#9a9a9a")
  text("STRANGLE", 420, 412, 12, "#9a9a9a"); text("POUND", 580, 412, 12, "#9a9a9a")
  jack(392, 530, "IN", "#9a9a9a"); jack(500, 530, "CV", "#9a9a9a"); jack(608, 530, "OUT", "#9a9a9a")
  -- SUCKBASS, rev B's switch, on the box's side
  text("SUCKBASS", 780, 250, 14, "#d8d8d8")
  toggle("suckbass", 780, 310)
  text("TX-1 VACUUM TUBE AGONIZER", 820, 120, 17, "#d8d8d8")
end

local function tx2()
  rect(40, 110, 940, 470, { colour = yellow, fill = true, round = 14 })
  rect(40, 110, 940, 470, { colour = "#b9a90c", round = 14, thick = 3 })
  for _, p in ipairs({ { 64, 136 }, { 956, 136 }, { 64, 556 }, { 956, 556 } }) do screw(p[1], p[2]) end
  label("TX.2", 600, 160, 20)
  -- the black sub-panel and its four knobs
  rect(100, 196, 440, 352, { colour = "#0b0b0b", fill = true, round = 4 })
  label("LEVEL", 210, 236); label("REAM", 420, 236)
  label("SCREW", 210, 400); label("FIST", 420, 400)
  knob("tx2level", 210, 310, 40, "yellow"); knob("ream", 420, 310, 40, "yellow")
  knob("screw", 210, 474, 40, "yellow"); knob("fist", 420, 474, 40, "yellow")
  -- the jewel lamp: the vactrol's LED, lit by the CV
  disc(830, 210, 30, "#7a7c80"); disc(830, 210, 25, "#4a0a08")
  lamp(830, 210, 22, "#ff2a1a", meter.get("glow"))
  -- the jacks
  label("I", 700, 274, 16)
  jack(700, 324); jack(790, 324); jack(880, 324)
  label("C.V.", 790, 374, 15); label("IN", 880, 374, 15)
  jack(700, 434)
  label("II", 700, 484, 16)
  rect(605, 290, 34, 190, { colour = dymo, fill = true, round = 2 })
  for i, c in ipairs({ "O", "U", "T", "S" }) do text(c, 622, 318 + (i - 1) * 40, 18, "#f4f4f0") end
  text("BUTT PROBE", 830, 520, 18, "#3a3504")
end

-- the Ballantine meter: PEAK TO PEAK VOLTS 0..10 (the outputs' swing), DECIBELS under it
local function ballantine(cx, y, w, h)
  rect(cx - w * 0.5 - 18, y - 16, w + 36, h + 52, { colour = "#0d0d0d", fill = true, round = 22 })
  rect(cx - w * 0.5, y, w, h, { colour = "#f3efe2", fill = true, round = 6 })
  local px0, py0, r = cx, y + h * 1.3, h * 0.98
  local function at(t) local a = math.rad(-38 + 76 * t); return px0 + sin(a) * r, py0 - cos(a) * r end
  text("PEAK TO PEAK VOLTS", cx, y + 13, 13, "#1a1a1a")
  for i = 0, 50 do
    local t = i / 50
    local x1, y1 = at(t)
    local a = math.rad(-38 + 76 * t)
    local l = i % 5 == 0 and 14 or 7
    line(x1, y1, x1 - sin(a) * l, y1 + cos(a) * l, "#1a1a1a", 1.4)
    if i % 5 == 0 and i > 0 then text(string.format("%d", floor(i / 5)), x1, y1 - 11, 12, "#1a1a1a") end
  end
  for i = 0, 10 do
    local a = math.rad(-38 + 76 * i / 10)
    local x1, y1 = px0 + sin(a) * r * 0.86, py0 - cos(a) * r * 0.86
    line(x1, y1, x1 - sin(a) * 6, y1 + cos(a) * 6, "#c62a1e", 1.4)
    text(tostring(i * 2), x1, y1 + 12, 10, "#c62a1e")
  end
  text("DECIBELS", cx, y + h * 0.7, 13, "#c62a1e")
  text("BALLANTINE LABORATORIES, INC.", cx, y + h * 0.88, 10, "#1a1a1a")
  local v = min(10.5, meter.get("volts"))
  local a = math.rad(-38 + 76 * min(1.03, v / 10))
  draw.line(ox + px0 * s, oy + py0 * s, ox + (px0 + sin(a) * r * 1.02) * s, oy + (py0 - cos(a) * r * 1.02) * s, { colour = "#141414", thick = max(1, 2 * s) })
  rect(cx - w * 0.5, y + h - 1, w, 34, { colour = "#0d0d0d", fill = true })
  for i = -1, 1, 2 do rect(cx + i * w * 0.22 - 2, y + h + 6, 4, 24, { colour = "#262626", fill = true }) end
end

local function tm1()
  rect(270, 74, 460, 512, { colour = yellow, fill = true, round = 22 })
  rect(270, 74, 460, 512, { colour = "#b9a90c", round = 22, thick = 3 })
  for i = 0, 200 do   -- the leatherette's grain
    disc(280 + (i * 131) % 440, 84 + (i * 71) % 492, 1.4, "#d9c916")
  end
  for _, p in ipairs({ { 300, 124 }, { 700, 124 }, { 300, 568 }, { 700, 568 } }) do screw(p[1], p[2]) end
  label("TM.1", 500, 104, 17)
  ballantine(500, 140, 290, 136)
  knob("pulse", 330, 352, 22, "black"); knob("beam", 670, 352, 22, "black")
  label("PULSE", 500, 330, 12)
  jack(440, 360); jack(500, 360); jack(560, 360)
  label("VCA", 440, 396, 12); label("CARRIER", 560, 396, 12)
  text("PULSE", 330, 318, 11); text("BEAM", 670, 318, 11)
  knob("cartune", 316, 430, 18, "yellow"); knob("carlevel", 684, 430, 18, "yellow")
  text("TUNE", 316, 462, 11); text("CAR LEVEL", 684, 462, 11)
  -- the range dial, here the LEVEL
  rect(390, 414, 220, 136, { colour = "#0d0d0d", fill = true, round = 8 })
  text("LEVEL", 500, 432, 13, "#e8e8e8")
  for i = 0, 6 do
    local dx, dy = dir(i / 6)
    disc(500 + dx * 56, 500 + dy * 56, 2.4, "#e8e8e8")
  end
  knob("tm1level", 500, 500, 40, "fluted")
  label("RANGE", 676, 540, 12)
  toggle("range", 676, 500)
  text(pick("range") == 1 and "LOW" or "HIGH", 640, 500, 10, ink, "right")
  jack(470, 574); jack(530, 574)
  label("ST. OUT", 380, 574, 12); label("IN", 600, 574, 12)
  local hz, ph = meter.get("carrier"), meter.get("pulse")
  text(pick("carrier") == 1 and "CARRIER: SIDECHAIN" or string.format("CARRIER %s", hz >= 1000 and string.format("%.2f kHz", hz / 1000) or string.format("%.1f Hz", hz)), 870, 250, 15, "#d8d8d8")
  text(ph > 0 and string.format("PULSE %.0f Hz", ph) or "PULSE AT REST", 870, 280, 15, "#d8d8d8")
  text("TM-1 WAVESHAPER / RING MOD", 860, 120, 16, "#d8d8d8")
end

-- the drippy SMASHER: its letters, and paint running from them
local function drippy(t, x, y, size)
  text(t, x, y, size, ink)
  local w = #t * size * 0.62
  for i = 0, #t * 2 do
    local dx = x - w * 0.5 + (i + 0.5) * w / (#t * 2 + 1)
    local l = 8 + ((i * 37) % 23)
    rect(dx - 3, y + size * 0.3, 6, l, { colour = ink, fill = true, round = 3 })
    disc(dx, y + size * 0.3 + l, 4, ink)
  end
end

local function tm7()
  rect(250, 74, 500, 516, { colour = "#8a3d1c", fill = true, round = 6 })   -- the wooden box
  rect(262, 82, 476, 500, { colour = yellow, fill = true, round = 4 })
  for _, p in ipairs({ { 284, 104 }, { 716, 104 }, { 284, 560 }, { 716, 560 } }) do screw(p[1], p[2]) end
  text("ULTRA DISTORTION", 390, 146, 20)
  text("SCROTUM", 410, 178, 42)
  text("TM-7", 640, 136, 54)
  drippy("SMASHER", 590, 222, 40)
  lamp(330, 222, 8, "#ff2a1a", 1)
  knob("scrotum", 340, 318, 46, "fluted"); knob("mega", 500, 318, 46, "fluted"); knob("upyaass", 660, 318, 46, "fluted")
  text("SCROTUM", 340, 384, 14); text("MEGA", 500, 380, 14); text("SCROTUM", 500, 398, 14)
  text("SCROTUM UP", 660, 380, 14); text("YA ASS", 660, 398, 14)
  toggle("double", 410, 452); toggle("smash", 590, 452)
  text("DOUBLE", 410, 492, 13); text("SCROTUM", 410, 508, 13); text("SMASH", 590, 492, 13)
  rect(290, 520, 420, 58, { colour = ink, round = 10, thick = 2 })
  jack(340, 538); jack(430, 538); jack(530, 538); jack(620, 538)
  text("STICK IT", 340, 566, 11); text("CV INPUT", 430, 566, 11)
  rect(520, 558, 110, 16, { colour = ink, fill = true, round = 8 })
  text("SPEW IT OUT", 575, 566, 10, yellow)
end

local models = { { "TX-1", "AGONIZER" }, { "TX-2", "BUTT PROBE" }, { "TM-1", "WAVESHAPER" }, { "TM-7", "SCROTUM SMASHER" } }
local function tabs()
  local m = pick("model")
  for i, t in ipairs(models) do
    local x = 20 + (i - 1) * 245
    if tap(x, 8, 235, 52) then param.set("model", i - 1); m = i - 1; touched = "model" end
    local on = m == i - 1
    local face = i == 1 and "#151515" or yellow
    rect(x, 8, 235, 52, { colour = on and face or "#2a2a2a", fill = true, round = 6 })
    rect(x, 8, 235, 52, { colour = on and "#ffffff" or "#454545", round = 6, thick = on and 2 or 1 })
    local c = on and (i == 1 and "#c58cf0" or ink) or "#9a9a9a"
    text(t[1], x + 12, 27, 18, c, "left")
    text(t[2], x + 12, 47, 11, c, "left")
  end
end

-- the insert's back
local function backKnob(id, name, x, y)
  if tap(x - 36, y - 36, 72, 72) then touched = id end
  draw.knob(id, ox + x * s, oy + y * s, 30 * s, { band = "#5d6066", cap = "#1a1a1a" })
  text(name, x, y + 46, 12, "#d0d0d0")
end
local function choice(id, x, y, w, names)
  local at = pick(id)
  for i, n in ipairs(names) do
    local bx = x + (i - 1) * w / #names
    if tap(bx, y, w / #names, 34) then param.set(id, i - 1); at = i - 1; touched = id end
    local lit = at == i - 1
    rect(bx + 2, y, w / #names - 4, 34, { colour = lit and yellow or "#3a3a3a", fill = true, round = 4 })
    text(n, bx + w / #names * 0.5, y + 17, 12, lit and ink or "#bdbdbd")
  end
end
local function level(id, name, x, y, w)
  local v = max(meter.get(id), 1e-6)
  local t = max(0, min(1, (20 * log(v, 10) + 48) / 54))
  text(name, x - 8, y + 6, 12, "#d0d0d0", "right")
  for i = 0, 19 do
    local c = i >= 18 and "#e8402c" or i >= 15 and "#f0b22a" or "#3fbf6a"
    rect(x + i * w / 20, y, w / 20 - 2, 12, { colour = i / 20 < t and c or "#3a3a3a", fill = true })
  end
end

local function back()
  local x0 = 1020
  rect(x0, 70, 570, 520, { colour = "#1d1d1f", fill = true, round = 8 })
  text("INSERT", x0 + 16, 88, 13, "#8a8a8a", "left")
  backKnob("input", "INPUT", x0 + 70, 150); backKnob("output", "OUTPUT", x0 + 180, 150)
  backKnob("mix", "MIX", x0 + 290, 150); backKnob("bplus", "B+", x0 + 400, 150)
  backKnob("cv", "CV VOLTS", x0 + 505, 150)
  text("CV JACK", x0 + 20, 232, 12, "#d0d0d0", "left")
  choice("cvjack", x0 + 20, 244, 530, { "EMPTY", "KNOB", "SIDECHAIN" })
  text("OUTPUTS", x0 + 20, 298, 12, "#d0d0d0", "left")
  choice("outputs", x0 + 20, 310, 530, { "BOTH JACKS", "LEFT JACK", "RIGHT JACK" })
  if pick("model") == 2 then
    text("TM-1 CARRIER", x0 + 20, 364, 12, "#d0d0d0", "left")
    choice("carrier", x0 + 20, 376, 530, { "INTERNAL", "SIDECHAIN" })
  else
    text(pick("model") == 1 and "TX-2: OUT L THE MAIN, R THE THIRD TUBE'S GRID" or pick("model") == 3 and "TM-7: L SPEW IT OUT, R THE OTHER OUT" or "TX-1: ONE OUTPUT, ON BOTH SIDES",
         x0 + 20, 380, 12, "#8a8a8a", "left")
  end
  rect(x0 + 20, 424, 530, 76, { colour = "#0d0d0d", fill = true, round = 5 })
  if touched then
    text(param.info(touched).label, x0 + 34, 444, 12, "#f2e21c", "left")
    text(param.text(touched), x0 + 34, 476, 24, "#f4f4f0", "left")
  else
    text("TURN A KNOB", x0 + 34, 462, 14, "#6a6a6a", "left")
  end
  level("in", "IN", x0 + 60, 520, 490)
  level("left", "L V", x0 + 60, 542, 490)
  level("out", "OUT", x0 + 60, 564, 490)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  local x, y, d, p = draw.pointer()
  px, py, down, pressed = x or -1, y or -1, d or false, p or false
  s = min(w / W, h / H)
  ox, oy = (w - W * s) * 0.5, (h - H * s) * 0.5
  rect(0, 0, W, H, { colour = "#141210", fill = true, round = 6 })
  tabs()
  local m = pick("model")
  if m == 0 then tx1() elseif m == 1 then tx2() elseif m == 2 then tm1() else tm7() end
  back()
end
