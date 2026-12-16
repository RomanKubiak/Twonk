-- T-RESONATOR's panel: the box's face, drawn whole (no panel.json; see scripture/brain/cells.md,
-- "Panels" and scripture/brain/cells/tresonator.md).
--
-- The knobs stand where the hardware has them, its two sides mirrored, only spread wider. The white
-- arrows are the ways the sound and the modulation go; each is as bright as the knob on it is open.
-- The eight LEDs round PROGRAM choose one at a tap; the pair at each ENV AMT shows which way that
-- filter is being pushed. At the right is what the box does not have: compressor, level and mix.

local white = "#f0f0ec"
local orange = "#e8731c"
local function tint(hex, a) return string.format("%s%02x", hex, math.floor(math.max(0, math.min(1, a)) * 255 + 0.5)) end
local function red(a) return tint("#ff2a1c", a) end

-- what PARA 1 and 2 are under each program
local para1 = { "RATE", "RATE", "PIPE 1", "PIPES L", "DELAY L", "DELAY L", "HIGH PASS", "HIGH PASS" }
local para2 = { "REVERB", "REVERB", "PIPE 2", "PIPES R", "DELAY R", "DELAY R", "TIME", "TIME" }

-- the knobs: id, label, where (in the photograph's pixels), size
local knobs = {
  { "gain", "GAIN", 530, 248, 1 }, { "intensity", "ENV - LFO", 308, 262, 1 }, { "lfo.rate", "LFO RATE", 447, 262, 1 },
  { "delay.fb.1", "DELAY FB", 155, 270, 1 }, { "delay.fb.2", "DELAY FB", 620, 270, 1 },
  { "env.1", "ENV AMT", 106, 405, 1 }, { "env.2", "ENV AMT", 648, 405, 1 },
  { "para.1", "PARA 1", 216, 400, 1 }, { "para.2", "PARA 2", 538, 400, 1 },
  { "delay.in.1", "DELAY IN", 78, 545, 1 }, { "delay.in.2", "DELAY IN", 676, 545, 1 },
  { "mix.21", "MIX 2-1", 310, 555, 1 }, { "mix.12", "MIX 1-2", 444, 555, 1 },
  { "cutoff.1", "CUTOFF 1", 194, 580, 1.3 }, { "cutoff.2", "CUTOFF 2", 560, 580, 1.3 },
  { "fm.21", "FM 2-1", 310, 690, 1 }, { "fm.12", "FM 1-2", 444, 690, 1 },
  { "feedback.1", "FEEDBACK", 106, 690, 1 }, { "feedback.2", "FEEDBACK", 648, 690, 1 },
}
local place = {}
for _, k in ipairs(knobs) do place[k[1]] = { k[3], k[4] } end
place.program = { 377, 400 }

local glow = { 0, 0, 0, 0 }   -- the ENV AMT LEDs, decaying: 1 -, 1 +, 2 -, 2 +

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  local px, py, _, pressed = draw.pointer()
  local side = math.min(w * 0.13, h * 0.34)                 -- the OUT strip
  local W, H = w - side, h
  local function at(x, y) return (x - 28) / 698 * W, (y - 188) / 567 * H end
  local program = math.floor(param.get("program") + 0.5)    -- 0..7
  local on = param.get("on") > 0.5
  local size = math.min(H * 0.19, W * 0.115)                -- a knob's height, its name and value with it
  local letter = math.max(9, math.min(H * 0.026, size * 0.16))

  draw.rect(0, 0, w, h, { colour = "#0c0c0e", fill = true, round = h * 0.02 })

  -- an arrow from knob to knob, bent sideways by bow (a share of its length)
  local function arrow(from, to, bow, a, colour)
    local x0, y0 = at(table.unpack(place[from]))
    local x1, y1 = at(table.unpack(place[to]))
    local dx, dy = x1 - x0, y1 - y0
    local long = math.max(1, math.sqrt(dx * dx + dy * dy))
    local gone = math.min(0.4, size * 0.5 / long)           -- it starts and ends at the knobs' edges
    local mx, my = (x0 + x1) * 0.5 - dy * bow, (y0 + y1) * 0.5 + dx * bow
    local function on_(t)
      local s = 1 - t
      return s * s * x0 + 2 * s * t * mx + t * t * x1, s * s * y0 + 2 * s * t * my + t * t * y1
    end
    local style = { colour = tint(colour or white, 0.2 + 0.7 * math.min(1, math.abs(a))), thick = math.max(1.2, H * 0.004) }
    local lx, ly = on_(gone)
    local ox, oy = lx, ly
    for i = 1, 12 do
      local x, y = on_(gone + (1 - 2 * gone) * i / 12)
      draw.line(lx, ly, x, y, style)
      ox, oy, lx, ly = lx, ly, x, y
    end
    local ux, uy = lx - ox, ly - oy
    local n = math.max(0.001, math.sqrt(ux * ux + uy * uy))
    ux, uy = ux / n * H * 0.017, uy / n * H * 0.017
    draw.line(lx, ly, lx - ux - uy * 0.6, ly - uy + ux * 0.6, style)
    draw.line(lx, ly, lx - ux + uy * 0.6, ly - uy - ux * 0.6, style)
  end

  for i, c in ipairs({ "cutoff.1", "cutoff.2" }) do
    local x, y = at(table.unpack(place[c]))
    draw.circle(x, y, size * 0.72, { colour = orange, fill = true })
    -- its own feedback, round it
    local fb = param.get("feedback." .. i)
    draw.circle(x, y, size * 0.79, { colour = tint(white, 0.2 + 0.7 * math.abs(fb)), thick = math.max(1.2, H * 0.004) })
  end
  for i, s in ipairs({ 1, -1 }) do                          -- the left side, and its mirror
    local n, o = tostring(i), tostring(3 - i)
    local to = "cutoff." .. n
    arrow("feedback." .. n, to, 0.1 * s, param.get("feedback." .. n))
    arrow("delay.in." .. n, to, 0, param.get("delay.in." .. n))
    arrow("env." .. n, to, 0.12 * s, param.get("env." .. n), "#ffb27a")
    arrow("intensity", "env." .. n, i == 1 and 0.3 or -0.16, param.get("intensity") * 0.6, "#ffb27a")
    arrow("para." .. n, "delay.in." .. n, 0.22 * s, param.get("delay.in." .. n))
    arrow("delay.fb." .. n, "para." .. n, -0.1 * s, param.get("delay.fb." .. n))
    arrow(to, "delay.fb." .. n, 0.1 * s, param.get("delay.fb." .. n))
    local mix, fm = "mix." .. o .. n, "fm." .. o .. n
    arrow("cutoff." .. o, mix, -0.2 * s, param.get(mix))
    arrow(mix, to, 0, param.get(mix))
    arrow("cutoff." .. o, fm, 0.2 * s, param.get(fm), "#ffb27a")
    arrow(fm, to, 0, param.get(fm), "#ffb27a")
  end
  arrow("lfo.rate", "intensity", 0, 0.6, "#ffb27a")

  for _, k in ipairs(knobs) do
    local x, y = at(k[3], k[4])
    local kh = size * k[5]
    local kw = kh * 0.95
    local label = k[2]
    if k[1] == "para.1" then label = para1[program + 1] elseif k[1] == "para.2" then label = para2[program + 1] end
    -- a dark ground under it, so that no arrow runs through its name
    if k[5] == 1 then draw.circle(x, y, size * 0.48, { colour = "#0c0c0e", fill = true }) end
    draw.widget(k[1], x - kw * 0.5, y - kh * 0.5, kw, kh, { widget = "knob", label = label, dark = true })
  end

  -- PROGRAM, its LEDs clockwise from the lower left, the names beside them
  do
    local names = { "CHORUS", "FLANGER", "WAVEGUIDE I", "WAVEGUIDE II", "DELAY I", "DELAY II", "REVERB I", "REVERB II" }
    local x, y = at(table.unpack(place.program))
    local over = meter.get("in") > 1.0                      -- the input too loud: all of them, as on the box
    draw.circle(x, y, size * 0.62, { colour = "#0c0c0e", fill = true })
    draw.widget("program", x - size * 0.42, y - size * 0.45, size * 0.84, size * 0.9, { widget = "knob", label = "PROGRAM", dark = true })
    for i = 0, 7 do
      local a = math.rad(135 + 270 * i / 7)
      local lx, ly = x + math.cos(a) * size * 0.66, y + math.sin(a) * size * 0.66
      local lit = over or (on and i == program)
      draw.circle(lx, ly, size * 0.05, { colour = red(lit and 1 or 0.3), fill = true })
      local tw, th = size * 0.8, size * 0.24
      local tx = i < 4 and lx - size * 0.09 - tw or lx + size * 0.09
      draw.text(names[i + 1], tx, ly - letter * 0.65, { w = tw, h = letter * 1.3, size = letter, colour = tint(white, i == program and 1 or 0.6), align = i < 4 and "right" or "left" })
      if pressed and px >= math.min(tx, lx - size * 0.1) and px < math.max(tx + tw, lx + size * 0.1) and py >= ly - th * 0.5 and py < ly + th * 0.5 then
        param.set("program", i)
      end
    end
  end

  -- which way each filter is pushed
  for i = 1, 2 do
    local x, y = at(table.unpack(place["env." .. i]))
    local amount = param.get("env." .. i)
    local up, down = meter.get("mod.up"), meter.get("mod.down")
    if amount < 0 then up, down = down, up end
    amount = math.abs(amount)
    local l = (i - 1) * 2 + 1
    glow[l] = math.max(glow[l] * 0.75, math.min(1, down * amount * 1.5))
    glow[l + 1] = math.max(glow[l + 1] * 0.75, math.min(1, up * amount * 1.5))
    for k, sign in ipairs({ "-", "+" }) do
      local lx = x + (k == 1 and -0.6 or 0.6) * size
      draw.circle(lx, y, size * 0.05, { colour = red(0.25 + 0.75 * glow[l + k - 1]), fill = true })
      draw.text(sign, lx - size * 0.1, y + size * 0.07, { w = size * 0.2, h = letter * 1.3, size = letter * 1.1, colour = white, align = "center" })
    end
  end

  draw.text("LEFT (1)", W * 0.015, H - letter * 1.8, { size = letter, colour = tint(white, 0.7) })
  draw.text("RIGHT (2)", W * 0.9, H - letter * 1.8, { w = W * 0.085, h = letter * 1.3, size = letter, colour = tint(white, 0.7), align = "right" })
  draw.text("T-RESONATOR", W * 0.015, letter * 0.7, { size = letter * 1.5, colour = white })

  -- OUT
  do
    local x = W + side * 0.04
    local iw = side * 0.92
    draw.line(W, H * 0.03, W, H * 0.97, { colour = tint(white, 0.3) })
    -- the foot switch and its LED
    local bx, by, br = x + iw * 0.5, H * 0.1, math.min(iw * 0.2, H * 0.055)
    draw.circle(bx, by, br * 1.15, { colour = "#55565a", fill = true })
    draw.circle(bx, by, br, { colour = "#b9bbc0", fill = true })
    draw.circle(bx + br * 1.9, by, size * 0.05, { colour = red(on and 1 or 0.25), fill = true })
    draw.text(on and "ON" or "BYPASS", x, by + br * 1.3, { w = iw, h = letter * 1.4, size = letter, colour = white, align = "center" })
    if pressed and (px - bx) ^ 2 + (py - by) ^ 2 < br * br * 2 then param.set("on", on and 0 or 1) end
    local top, step = H * 0.22, H * 0.19
    for i, k in ipairs({ { "comp", "COMP" }, { "level", "LEVEL" }, { "mix", "MIX" } }) do
      local kw = math.min(iw, size)
      draw.widget(k[1], x + (iw - kw) * 0.5, top + (i - 1) * step, kw, step * 0.97, { widget = "knob", label = k[2], dark = true })
    end
    local my, mh = H * 0.8, H * 0.18
    for i, k in ipairs({ { "in", "IN" }, { "reduction", "GR" }, { "out", "OUT" } }) do
      local mw = iw * 0.16
      draw.meter(k[1], x + iw * (0.2 + 0.3 * (i - 1)) - mw * 0.5, my, mw, mh, { label = k[2], dark = true })
    end
  end
end
