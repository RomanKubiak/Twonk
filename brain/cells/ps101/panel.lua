-- PS-101's panel: the Eventide Clockworks Instant Phaser's rack face, drawn whole (no panel.json; see
-- scripture/brain/cells.md, "Panels" and cells/ps101.md), and under it the unit's back, where what an
-- insert adds stands: OUTPUTS, ENV FROM, the REMOTE voltage, the response and the levels.
--
-- The face is laid out after photographs of the unit: its knobs, boxes and lamps where the hardware
-- has them, black knurled knobs on the brown anodised panel, its lettering in white. A knob is turned
-- by dragging; its value shows on the back while it is held; two quick taps put it back where a fresh
-- unit has it. The two toggles flip at a tap; FUNCTION also goes to a position tapped by its name.

local floor, max, min, abs, sin, cos, atan, sqrt, log = math.floor, math.max, math.min, math.abs, math.sin, math.cos, math.atan, math.sqrt, math.log
local W, H = 1600, 600
local s, ox, oy = 1, 0, 0
local panel, edge, silk = "#33241f", "#4a3832", "#f2eee6"
local function tint(hex, a) return string.format("%s%02x", hex, floor(max(0, min(1, a)) * 255 + 0.5)) end
local function pick(id) return floor(param.get(id) + 0.5) end

local px, py, down, pressed = -1, -1, false, false
local grab, touched = nil, nil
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
  local w, h = 420, size * 1.3
  local x0 = align == "left" and x or align == "right" and x - w or x - w * 0.5
  draw.text(t, ox + x0 * s, oy + (y - h * 0.5) * s, { w = w * s, h = h * s, size = size * s, colour = colour or silk, align = align or "center" })
end
local function tap(x, y, w, h)
  return pressed and px >= ox + x * s and px < ox + (x + w) * s and py >= oy + y * s and py < oy + (y + h) * s
end
-- a jewel lamp in its bezel: lit 0..1
local function lamp(x, y, r, colour, lit)
  disc(x, y, r * 1.3, "#1a1412")
  ring(x, y, r * 1.3, "#6d625c", 1.5)
  disc(x, y, r, tint(colour, 0.28))
  if lit > 0.03 then
    rect(x - r, y - r, 2 * r, 2 * r, { colour = tint(colour, 0.3 + 0.7 * lit), fill = true, round = r, glow = r * 2.2 * lit })
    disc(x - r * 0.3, y - r * 0.35, r * 0.32, tint("#ffffff", 0.75 * lit))
  else
    disc(x - r * 0.3, y - r * 0.35, r * 0.25, tint("#ffffff", 0.18))
  end
end
local function box(x, y, w, h) rect(x, y, w, h, { colour = silk, round = 1, thick = 2.2 }) end

-- a black knurled knob: the core's knob under it does the dragging, this is what shows
local function dir(t) local a = math.rad(-135 + 270 * t); return sin(a), -cos(a) end
local function knob(id, x, y, r, dots, dotR, angle)
  if tap(x - r * 1.5, y - r * 1.5, r * 3, r * 1.5 * 2) then
    if last.id == id and frame - last.at < 22 then param.set(id, param.info(id).default); last.at = -100
    else last.id, last.at = id, frame end
    grab, touched = id, id
  end
  draw.knob(id, ox + x * s, oy + y * s, r * s, { band = panel, cap = "#121010" })
  disc(x, y, r * 1.18, panel)
  if dots and dots > 0 then
    for i = 0, dots - 1 do
      local dx, dy = dir(i / (dots - 1))
      disc(x + dx * dotR, y + dy * dotR, 3.2, silk)
    end
  end
  disc(x + 2, y + 3, r, "#0b0807")                       -- its shadow
  disc(x, y, r, "#0f0d0c")
  for i = 0, 35 do                                        -- the knurl
    local a = math.rad(i * 10)
    line(x + sin(a) * r * 0.86, y - cos(a) * r * 0.86, x + sin(a) * r * 0.99, y - cos(a) * r * 0.99, "#2b2725", 1.6)
  end
  disc(x, y, r * 0.74, "#171413")
  ring(x, y, r * 0.74, "#3b3533", 1.5)
  disc(x - r * 0.22, y - r * 0.26, r * 0.3, "#24201f")   -- the light on its cap
  local info = param.info(id)
  local t = angle or (param.get(id) - info.min) / (info.max - info.min)
  local dx, dy = dir(t)
  line(x + dx * r * 0.2, y + dy * r * 0.2, x + dx * r * 0.96, y + dy * r * 0.96, "#ece8df", max(2, r * 0.07))
end

-- a bat toggle on its hex nut: way 1 the lever up (or to the right), 0 down (or left)
local function toggle(id, x, y, horizontal)
  local on = pick(id) == 1
  if tap(x - 40, y - 40, 80, 80) then param.set(id, on and 0 or 1); on = not on; touched = id end
  for i = 0, 5 do
    local a, b = math.rad(60 * i + 30), math.rad(60 * i + 90)
    line(x + cos(a) * 17, y + sin(a) * 17, x + cos(b) * 17, y + sin(b) * 17, "#9b9ea3", 3)
  end
  disc(x, y, 15, "#b9bcc1")
  disc(x, y, 9, "#6b6e73")
  local tx, ty
  if horizontal then tx, ty = x + (on and 10 or -22), y - (on and 22 or 6) else tx, ty = x, y + (on and -24 or 24) end
  line(x, y, tx, ty, "#d4d6da", 8)
  disc(tx, ty, 5.5, "#eef0f2")
end

local function delta(x, y, r)   -- the panel's triangle
  line(x - r, y + r * 0.85, x + r, y + r * 0.85, silk, 3)
  line(x - r, y + r * 0.85, x, y - r * 0.9, silk, 3)
  line(x + r, y + r * 0.85, x, y - r * 0.9, silk, 3)
end
local function phi(x, y, r)
  ring(x, y, r * 0.72, silk, 3)
  line(x - r * 0.75, y + r, x + r * 0.75, y - r, silk, 3)
end

local function ear(x)   -- a rack flange with its two slots
  rect(x, 0, 52, 330, { colour = edge, fill = true })
  for _, y in ipairs({ 30, 300 }) do
    rect(x + 12, y - 9, 28, 18, { colour = "#120d0b", fill = true, round = 9 })
  end
end

-- FUNCTION's positions: name, where its name ends (the two left) or starts (the two right), height, angle
local functions = { { "MANUAL", 1232, 112, -66 }, { "OSCILLATOR", 1276, 88, -24 }, { "ENVELOPE", 1322, 88, 22 }, { "REMOTE", 1362, 112, 64 } }

local function face()
  rect(0, 0, W, 330, { colour = panel, fill = true, round = 4 })
  for i = 0, 15 do line(0, 8 + i * 20, W, 8 + i * 20, tint("#5a4740", 0.12), 1) end   -- the anodising's grain
  ear(0); ear(W - 52)
  rect(52, 0, 4, 330, { colour = "#271b17", fill = true })
  rect(W - 56, 0, 4, 330, { colour = "#271b17", fill = true })

  local on = pick("power") == 1
  local fn = pick("function")
  -- IN / OUT and DEPTH
  text("IN", 132, 72, 17); text("OUT", 82, 142, 17)
  toggle("inout", 120, 150, true)
  lamp(268, 52, 10, "#3ee08c", (on and pick("inout") == 1) and 1 or 0)
  text("DEPTH", 268, 78, 15)
  knob("depth", 268, 168, 40, 7, 72)
  text("INSTANT PHASER", 215, 262, 36)

  -- REMOTE: the jack, here a socket that is always plugged (the back's REMOTE)
  box(406, 26, 98, 270)
  text("REMOTE", 455, 66, 15)
  disc(455, 152, 22, "#c9ccd0"); disc(455, 152, 17, "#8d9096"); disc(455, 152, 9, "#0c0a09")
  lamp(455, 254, 11, "#2ea6a6", (on and fn == 3) and 1 or 0)
  -- OSCILLATOR
  box(510, 26, 104, 270)
  text("OSCILLATOR", 562, 66, 15)
  knob("osc", 562, 152, 28, 9, 46)
  lamp(562, 254, 11, "#ffd23a", (on and fn == 1) and 1 or 0)
  -- the manual phasing knob, its lamp the amount of phasing
  box(690, 32, 176, 266)
  delta(728, 64, 13); phi(832, 64, 14)
  lamp(780, 60, 11, "#ff3b2a", meter.get("lamp"))
  for i = 0, 12 do
    local dx, dy = dir(i / 12)
    line(780 + dx * 66, 170 + dy * 66, 780 + dx * 84, 170 + dy * 84, silk, 2.4)
  end
  knob("phase", 780, 170, 50)
  lamp(780, 274, 11, "#ff3b2a", (on and fn == 0) and 1 or 0)
  -- ENVELOPE FOLLOWER
  box(938, 32, 218, 270)
  text("ENVELOPE FOLLOWER", 1047, 70, 15)
  text("THRESHOLD", 990, 98, 14); text("RELEASE", 1104, 98, 14)
  knob("threshold", 990, 160, 30, 7, 50)
  knob("release", 1104, 160, 30, 7, 50)
  lamp(1047, 262, 11, "#3a7dff", (on and fn == 2) and 1 or 0)
  -- FUNCTION, its lamp the power's
  lamp(1300, 78, 11, "#fff3d6", on and 1 or 0)
  local angle
  for i, f in ipairs(functions) do
    local a = math.rad(f[4])
    line(1300 + sin(a) * 60, 168 - cos(a) * 60, 1300 + sin(a) * 84, 168 - cos(a) * 84, silk, 2.6)
    text(f[1], f[2], f[3], 13, tint(silk, fn == i - 1 and 1 or 0.82), i <= 2 and "right" or "left")
    local tx = i <= 2 and f[2] - 100 or f[2]
    if tap(tx, f[3] - 12, 110, 24) then param.set("function", i - 1); touched = "function"; fn = i - 1 end
    if fn == i - 1 then angle = (f[4] + 135) / 270 end
  end
  knob("function", 1300, 168, 48, 0, 0, angle)
  text("ON", 1462, 112, 15)
  toggle("power", 1462, 170, false)
  text("EVENTIDE CLOCKWORKS", 1352, 268, 31)
end

-- the back
local function level(id, name, x, y, w)
  local v = max(meter.get(id), 1e-6)
  local t = max(0, min(1, (20 * log(v, 10) + 48) / 54))
  text(name, x - 8, y + 6, 13, "#2b2b2b", "right")
  for i = 0, 19 do
    local c = i >= 18 and "#e8402c" or i >= 15 and "#f0b22a" or "#3fbf6a"
    rect(x + i * w / 20, y, w / 20 - 2, 12, { colour = i / 20 < t and c or "#8e9196", fill = true })
  end
end
local function terminal(name, x, y)
  text(name, x, y - 34, 12, "#2b2b2b")
  rect(x - 26, y - 18, 52, 36, { colour = "#30302f", fill = true, round = 3 })
  for i = -1, 1, 2 do disc(x + i * 12, y, 8, "#c7a75a"); line(x + i * 12 - 5, y, x + i * 12 + 5, y, "#5e4d22", 2) end
end
local function choice(id, x, y, w, names)
  local at = pick(id)
  for i, n in ipairs(names) do
    local bx = x + (i - 1) * w / #names
    if tap(bx, y, w / #names, 40) then param.set(id, i - 1); at = i - 1; touched = id end
    local lit = at == i - 1
    rect(bx + 2, y, w / #names - 4, 40, { colour = lit and "#f4f2ec" or "#9da0a5", fill = true, round = 4 })
    rect(bx + 2, y, w / #names - 4, 40, { colour = "#46484c", round = 4, thick = 1.2 })
    if lit then rect(bx + w / #names * 0.3, y + 33, w / #names * 0.4, 3, { colour = "#c8421f", fill = true }) end
    text(n, bx + w / #names * 0.5, y + 18, 14, lit and "#1d1d1d" or "#3e4044")
  end
end

-- the response: |direct + the network| over 20 Hz .. 20 kHz, MAIN and (one unit) AUX
local function response(x, y, w, h)
  rect(x, y, w, h, { colour = "#12100f", fill = true, round = 5 })
  for _, f in ipairs({ 100, 1000, 10000 }) do
    local gx = x + w * (log(f / 20, 10) / 3)
    line(gx, y + 4, gx, y + h - 4, "#2a2523", 1)
    text(f >= 1000 and (f / 1000) .. "k" or tostring(f), gx + 4, y + h - 10, 11, "#6e6560", "left")
  end
  local zero = y + h * (8 / 32)
  line(x + 4, zero, x + w - 4, zero, "#3a3330", 1)
  local fc = meter.get("hertz")
  local live = fc > 0
  fc = max(1, fc)
  local wet = live and pick("power") == 1 and pick("inout") == 1
  local d = param.get("depth") * 0.9
  local function curve(n, colour)
    local bx, by
    for i = 0, 72 do
      local f = 20 * 1000 ^ (i / 72)
      local dB = 0
      if wet then
        local th = -2 * n * atan(f / fc)
        dB = 10 * log(max(1e-6, d * d + 1 + 2 * d * cos(th)), 10)
      end
      local nx, ny = x + 4 + (w - 8) * i / 72, zero - dB / 32 * h
      ny = max(y + 3, min(y + h - 3, ny))
      if bx then line(bx, by, nx, ny, colour, 2.2) end
      bx, by = nx, ny
    end
  end
  if pick("outputs") == 0 then curve(4, "#ffb347") end
  curve(8, "#ff5a3c")
  text("MAIN", x + 10, y + 14, 12, "#ff5a3c", "left")
  if pick("outputs") == 0 then text("AUX", x + 60, y + 14, 12, "#ffb347", "left") end
  local notch = fc * math.tan(math.pi / 16)
  text(not live and "NOT RUNNING" or wet and (notch >= 1000 and string.format("FIRST NOTCH %.2f kHz", notch / 1000) or string.format("FIRST NOTCH %.0f Hz", notch)) or "BYPASSED",
       x + w - 10, y + 14, 12, "#e9e2d6", "right")
end

local function back()
  rect(0, 340, W, 260, { colour = "#b4b7bc", fill = true, round = 6 })
  rect(0, 340, W, 26, { colour = "#9a9da3", fill = true, round = 6 })
  text("REAR", 24, 353, 13, "#2b2b2b", "left")
  text("THE INSERT'S OWN: WHAT THE UNIT'S BACK AND PATCHING DID", 90, 353, 12, "#3a3b3e", "left")

  terminal("OUTPUT (1) MAIN", 90, 430)
  terminal("OUTPUT (2) AUX", 90, 520)
  text("OUTPUTS", 168, 392, 13, "#2b2b2b", "left")
  choice("outputs", 168, 404, 300, { "MAIN + AUX", "TWO UNITS" })
  text(pick("outputs") == 0 and "MONO IN, MAIN LEFT, AUX RIGHT" or "LEFT AND RIGHT, EACH ITS OWN NETWORK", 168, 460, 11, "#3a3b3e", "left")
  text("ENV FROM", 168, 492, 13, "#2b2b2b", "left")
  choice("envfrom", 168, 504, 300, { "INPUT", "SIDECHAIN" })
  text("SIDECHAIN: THE SLOT'S SC TRACK", 168, 560, 11, "#3a3b3e", "left")

  -- the remote voltage: MOD routes move it
  rect(492, 380, 150, 206, { colour = "#a2a5ab", fill = true, round = 5 })
  text("REMOTE", 567, 396, 13, "#2b2b2b")
  if tap(510, 413, 114, 114) then grab, touched = "remote", "remote" end
  draw.knob("remote", ox + 567 * s, oy + 470 * s, 38 * s, { band = "#5d6066", cap = "#1a1a1a" })
  text(string.format("%.1f V", param.get("remote") * 10), 567, 534, 14, "#1d1d1d")
  text("MOD ROUTES MOVE IT", 567, 560, 10, "#3a3b3e")

  response(660, 380, 560, 206)

  -- what is being turned, and the levels
  rect(1236, 380, 352, 96, { colour = "#12100f", fill = true, round = 5 })
  if touched then
    text(param.info(touched).label, 1250, 402, 13, "#ff8f6b", "left")
    text(param.text(touched), 1250, 440, 26, "#f4eee4", "left")
  else
    text("TURN A KNOB", 1250, 428, 15, "#6e6560", "left")
  end
  level("in", "IN", 1290, 498, 290)
  level("out", "OUT", 1290, 522, 290)
  text("ENV", 1282, 556, 13, "#2b2b2b", "right")
  rect(1290, 550, 290, 12, { colour = "#8e9196", fill = true, round = 2 })
  rect(1290, 550, 290 * max(0, min(1, meter.get("env"))), 12, { colour = "#3a7dff", fill = true, round = 2 })
  text("CV", 1282, 578, 13, "#2b2b2b", "right")
  rect(1290, 572, 290, 12, { colour = "#8e9196", fill = true, round = 2 })
  rect(1290, 572, 290 * max(0, min(1, meter.get("control"))), 12, { colour = "#ff5a3c", fill = true, round = 2 })
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  local x, y, d, p = draw.pointer()
  px, py, down, pressed = x or -1, y or -1, d or false, p or false
  if not down then grab = nil end
  s = min(w / W, h / H)
  ox, oy = (w - W * s) * 0.5, (h - H * s) * 0.5
  face()
  back()
end
