-- T-RESONATOR's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view
-- (scripture/brain/cells/tresonator.md).
--
-- In the full view the knobs stand where the hardware has them, its two sides mirrored, only spread wider. The
-- arrows are the ways the sound (cyan) and the modulation (orange) go; each is as bright as the knob on it is
-- open. The pair of lamps at each ENV AMT shows which way that filter is being pushed. At the right is what the
-- box does not have: compressor, level and mix.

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
local spot = {}
for _, k in ipairs(knobs) do spot[k[1]] = { 60 + (k[3] - 78) / 598 * 1330, 100 + (k[4] - 188) / 567 * 645 } end

local glow = { 0, 0, 0, 0 }   -- the ENV AMT LEDs, decaying: 1 -, 1 +, 2 -, 2 +


local programs = { "CHORUS", "FLANGER", "WAVE 1", "WAVE 2", "DELAY 1", "DELAY 2", "VERB 1", "VERB 2" }
local function nameOf(id, label)
  local p = at("program") + 1
  return id == "para.1" and para1[p] or id == "para.2" and para2[p] or label
end
local function push(i)       -- filter i's modulation, down and up, decaying
  local amount, up, down = param.get("env." .. i), meter.get("mod.up"), meter.get("mod.down")
  if amount < 0 then up, down = down, up end
  local l = i * 2 - 1
  glow[l] = max(glow[l] * 0.75, min(1, down * abs(amount) * 1.5))
  glow[l + 1] = max(glow[l + 1] * 0.75, min(1, up * abs(amount) * 1.5))
  return glow[l], glow[l + 1]
end
local function lamp(x, y, c, lit) rect(x - 7, y - 7, 14, 14, { colour = tint(c, 0.2 + 0.8 * lit), fill = true, glow = 10 * lit }) end

-- an arrow from knob to knob, bent sideways by bow (a share of its length)
local function arrow(from, to, bow, a, colour)
  local x0, y0, x1, y1 = spot[from][1], spot[from][2], spot[to][1], spot[to][2]
  local dx, dy = x1 - x0, y1 - y0
  local gone = min(0.4, 58 / max(1, sqrt(dx * dx + dy * dy)))
  local mx, my = (x0 + x1) / 2 - dy * bow, (y0 + y1) / 2 + dx * bow
  local p = {}
  for i = 0, 12 do
    local t = gone + (1 - 2 * gone) * i / 12
    local u = 1 - t
    p[#p + 1], p[#p + 2] = u * u * x0 + 2 * u * t * mx + t * t * x1, u * u * y0 + 2 * u * t * my + t * t * y1
  end
  local open = min(1, abs(a))
  local c = tint(colour or cyan, 0.22 + 0.78 * open)
  path(p, c, 2 + 2 * open, open > 0.02 and 6 or 0)
  local lx, ly = p[25], p[26]
  local ux, uy = lx - p[23], ly - p[24]
  local n = max(0.001, sqrt(ux * ux + uy * uy))
  ux, uy = ux / n * 12, uy / n * 12
  line(lx, ly, lx - ux - uy * 0.6, ly - uy + ux * 0.6, c, 3) line(lx, ly, lx - ux + uy * 0.6, ly - uy - ux * 0.6, c, 3)
end
local colours = { cutoff = orange, feedback = cyan, mix = cyan, fm = orange, env = orange, intensity = orange, lfo = orange, para = hot, delay = violet, gain = white }

-- the strip's picture: the two filters and all that runs between them
local function loop(x, y, w, h)
  frameOf(x, y, w, h, hot)
  local cy, l, r = y + h / 2, x + w * 0.24, x + w * 0.76
  local loud = level("out")
  for i, cx in ipairs({ l, r }) do
    local fb = abs(param.get("feedback." .. i))
    draw.circle(ox + cx * s, oy + cy * s, (36 + 8 * fb) * s, { colour = tint(cyan, 0.25 + 0.75 * fb), thick = max(1, 3 * s) })
    draw.circle(ox + cx * s, oy + cy * s, 27 * s, { colour = tint(orange, 0.35 + 0.65 * loud), fill = true })
    write(tostring(i), cx - 20, cy, 40, 4, night, 0)
    local down, up = push(i)
    lamp(cx - 14, y + 16, red, down) lamp(cx + 14, y + 16, green, up)
  end
  for i, v in ipairs({ { "mix.12", -26, cyan }, { "mix.21", 26, cyan }, { "fm.12", -50, orange }, { "fm.21", 50, orange } }) do
    local a, way = abs(param.get(v[1])), i % 2 == 1 and 1 or -1
    local c, yy = tint(v[3], 0.25 + 0.75 * a), cy + v[2]
    line(l + 40, yy, r - 40, yy, c, 2 + 3 * a, 6 * a)
    local ex = way == 1 and r - 40 or l + 40
    line(ex, yy, ex - way * 11, yy - 7, c, 3) line(ex, yy, ex - way * 11, yy + 7, c, 3)
  end
end

function onRack(w, h)
  front(w, h, orange, "none", function()
    camo(181, 0, 0, 480, 250, "#b04a14", 1, 0.44)
    logo("T-RESONATOR", 24, 30, 400, 62, "split", orange, cyan)
    tag("TWO FILTERS, ONE DELAY, ALL CROSSED", 26, 106, 390, 14, white)
    picks("program", 26, 176, 230, 44, hot)
    flip("on", 282, 176, 104, 44, green, "", { "BYPASS", "ON" })
    loop(446, 34, 300, 176)
    row({ "cutoff.1", "cutoff.2" }, 820, 126, 104, 37, orange)
    row({ "feedback.1", "feedback.2" }, 1026, 126, 102, 35, cyan, { "FEEDB 1", "FEEDB 2" })
    row({ "para.1", "para.2" }, 1228, 126, 102, 35, hot, { nameOf("para.1"), nameOf("para.2") })
    row({ "level", "mix" }, 1440, 126, 102, 35, white)
  end)
end

function onDraw(w, h)
  begin(w, h, RW, FH)
  plate(FH, orange, "none")
  camo(181, 0, 0, 560, 126, "#b04a14", 1, 0.40)
  logo("T-RESONATOR", 26, 22, 400, 62, "split", orange, cyan)
  lcd(600, 20, 620, 62, "amber", { "T-RESONATOR  " .. param.text("program"), touchedLine("TURN A KNOB") }, 3)
  write("TWONK", 1290, 52, 160, 4, hot, 0, 6)
  for i = 1, 2 do                          -- the left side, and its mirror
    local s1, n, o = i == 1 and 1 or -1, tostring(i), tostring(3 - i)
    local to = "cutoff." .. n
    arrow("feedback." .. n, to, 0.1 * s1, param.get("feedback." .. n))
    arrow("delay.in." .. n, to, 0, param.get("delay.in." .. n), violet)
    arrow("env." .. n, to, 0.12 * s1, param.get("env." .. n), orange)
    arrow("intensity", "env." .. n, i == 1 and 0.3 or -0.16, param.get("intensity") * 0.6, orange)
    arrow("para." .. n, "delay.in." .. n, 0.22 * s1, param.get("delay.in." .. n), violet)
    arrow("delay.fb." .. n, "para." .. n, -0.1 * s1, param.get("delay.fb." .. n), violet)
    arrow(to, "delay.fb." .. n, 0.1 * s1, param.get("delay.fb." .. n), violet)
    local mix, fm = "mix." .. o .. n, "fm." .. o .. n
    arrow("cutoff." .. o, mix, -0.2 * s1, param.get(mix))
    arrow(mix, to, 0, param.get(mix))
    arrow("cutoff." .. o, fm, 0.2 * s1, param.get(fm), orange)
    arrow(fm, to, 0, param.get(fm), orange)
  end
  arrow("lfo.rate", "intensity", 0, 0.6, orange)
  for _, k in ipairs(knobs) do
    local id, x, y = k[1], spot[k[1]][1], spot[k[1]][2]
    local large = k[5] > 1
    -- a dark ground under it, so that no arrow runs through its name
    local r = large and 46 or 26
    rect(x - r * 1.5, y - r * 1.36 - 24, r * 3, r * 2.66 + 44, { colour = coal, fill = true, round = 10 })
    if large then
      local fb = param.get("feedback." .. id:sub(-1))
      draw.circle(ox + x * s, oy + y * s, 70 * s, { colour = tint(orange, 0.22 + 0.4 * abs(fb)), thick = max(1, 6 * s) })
    end
    kn(id, x, y, r, colours[id:match("^%a+")], nameOf(id, k[2]))
  end
  for i = 1, 2 do                          -- which way each filter is pushed
    local x, y = spot["env." .. i][1], spot["env." .. i][2]
    local down, up = push(i)
    lamp(x - 60, y, red, down) lamp(x + 60, y, green, up)
  end
  rect(540, 296, 390, 118, { colour = coal, fill = true })
  local lit = meter.get("in") > 1 and red or hot    -- the input too loud: as the box's lamps tell it
  keys("program", 546, 322, 95, 44, lit, programs, "PROGRAM", 4)
  write("LEFT 1", 24, FH - 20, 120, 2.5, grey, -1)
  write("RIGHT 2", 1300, FH - 20, 120, 2.5, grey, 1)
  -- what the box does not have
  line(1452, 20, 1452, FH - 20, tint(orange, 0.5), 2)
  flip("on", 1484, 40, 130, 52, green, "", { "BYPASS", "ON" })
  levels(28, 130)
  kn("comp", 1556, 300, 40, hot) kn("level", 1556, 470, 40, white) kn("mix", 1556, 640, 40, white)
  write("GR", 1650, 252, 60, 2, orange, 0)
  local gr = max(0, -20 * log(max(meter.get("reduction"), 1e-4), 10))
  for k = 0, 13 do rect(1662, 270 + k * 12, 36, 9, { colour = tint(orange, gr > k * 1.2 + 0.3 and 1 or 0.16), fill = true }) end
end
