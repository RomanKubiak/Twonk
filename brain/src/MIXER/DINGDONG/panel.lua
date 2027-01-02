-- DING DONG's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. The picture is the ring: the
-- two transformers, the four diodes between them lit in pairs as the carrier swings, the cores red where they saturate; and
-- what comes out, with the carrier behind it.

local lines = { {}, {} }
local glow = { 0, 0, 0 }
local function lamps()
  for i, id in ipairs({ "d13", "d24", "core" }) do
    local t = min(1, meter.get(id) / (i == 3 and 1 or 4))
    glow[i] = max(t, glow[i] * 0.86)
  end
end

local function scope(x, y, w, h)
  frameOf(x, y, w, h, pink)
  line(x + 2, y + h / 2, x + w - 2, y + h / 2, tint(white, 0.2), 1)
  for k = 2, 1, -1 do
    local t = trace.get(k, lines[k])
    if t and #t >= 400 then
      local p, top, step = {}, 0.05, w < 400 and 3 or 2
      if k == 2 then top = 1.25 else for i = 1, 400 do top = max(top, abs(t[i])) end end
      for i = 1, 400, step do
        p[#p + 1] = x + 4 + (w - 8) * (i - 1) / 399
        p[#p + 1] = y + h / 2 - t[i] / top * (h / 2 - 8)
      end
      path(p, k == 1 and pink or tint(cyan, 0.5), k == 1 and 3 or 2, k == 1 and 8 or 0)
    end
  end
end

-- a winding: half circles one over another, open to the right (dir 1) or the left
local function coil(x, y, h, n, dir, c)
  local r, p = h / n / 2, {}
  for i = 0, n * 6 do
    local a = math.pi * (i % 6) / 6
    p[#p + 1] = x + dir * sin(a) * r * 1.2
    p[#p + 1] = y + (i // 6) * 2 * r + (1 - cos(a)) * r
  end
  path(p, c, 3, 4)
end
-- a diode from x1, y1 to x2, y2, an arrow in the middle of the wire
local function diode(x1, y1, x2, y2, c, lit, size)
  line(x1, y1, x2, y2, tint(c, 0.35 + 0.65 * lit), 3, 14 * lit)
  local mx, my = (x1 + x2) / 2, (y1 + y2) / 2
  local l = sqrt((x2 - x1) ^ 2 + (y2 - y1) ^ 2)
  local ux, uy = (x2 - x1) / l * size, (y2 - y1) / l * size
  for i = 0, 6 do   -- the arrow filled with lines across it, each shorter
    local t = i / 6
    local cx, cy, k = mx - ux + ux * 2 * t, my - uy + uy * 2 * t, 1 - t
    line(cx - uy * k, cy + ux * k, cx + uy * k, cy - ux * k, tint(c, 0.45 + 0.55 * lit), max(3, size / 3), 10 * lit)
  end
  line(mx + ux - uy, my + uy + ux, mx + ux + uy, my + uy - ux, white, 4)
end
local function ring(x, y, w, h)
  frameOf(x, y, w, h, orange)
  local cx, cy, r = x + w / 2, y + h / 2, min(h * 0.38, w * 0.24)
  local iron = glow[3] > 0.95 and red or tint(white, 0.5)
  for side = -1, 1, 2 do     -- T1 at the left, T2 at the right: two windings and the iron between
    local tx, th = cx + side * (w * 0.5 - 42), h * 0.62
    coil(tx + 12, cy - th / 2, th, 5, 1, side < 0 and green or yellow)
    coil(tx - 12, cy - th / 2, th, 5, -1, side < 0 and green or yellow)
    line(tx - 3, cy - th / 2, tx - 3, cy + th / 2, iron, 2, glow[3] * 8) line(tx + 3, cy - th / 2, tx + 3, cy + th / 2, iron, 2, glow[3] * 8)
    write(side < 0 and "T1" or "T2", tx - 20, y + h - 14, 40, 2, grey, 0)
    local ex = tx - side * 22
    if side < 0 then   -- the secondary's ends to the left and the right corner
      path({ ex, cy - th / 2, ex + 8, cy - r - 12, cx - r - 14, cy - r - 12, cx - r, cy }, tint(green, 0.7), 2)
      path({ ex, cy + th / 2, ex + 8, cy + r + 12, cx + r + 14, cy + r + 12, cx + r, cy }, tint(green, 0.7), 2)
    else
      path({ ex, cy - th / 2, ex - 8, cy - r - 4, cx, cy - r }, tint(yellow, 0.7), 2)
      path({ ex, cy + th / 2, ex - 8, cy + r + 4, cx, cy + r }, tint(yellow, 0.7), 2)
    end
  end
  local size = max(6, r * 0.15)
  diode(cx - r, cy, cx, cy - r, pink, glow[1], size)      -- D1, A to C
  diode(cx, cy - r, cx + r, cy, cyan, glow[2], size)      -- D2, C to B
  diode(cx + r, cy, cx, cy + r, pink, glow[1], size)      -- D3, B to D
  diode(cx, cy + r, cx - r, cy, cyan, glow[2], size)      -- D4, D to A
  for _, q in ipairs({ { -r, 0 }, { r, 0 }, { 0, -r }, { 0, r } }) do draw.circle(ox + (cx + q[1]) * s, oy + (cy + q[2]) * s, 5 * s, { colour = white, fill = true }) end
  write(at("diodes") == 0 and "GE" or at("diodes") == 1 and "SB" or "SI", cx - 30, cy, 60, 3, white, 0, 4)
end
local function heard()
  local f = meter.get("hz")
  if at("source") == 2 then return "SIDECHAIN" end
  return f < 1000 and string.format("%.0f HZ", f) or string.format("%.2f KHZ", f / 1000)
end
local WAVES = { "SINE", "TRI", "SAW", "SQR" }
local SOURCES = { "OSC", "NOTE", "SIDE" }

function onRack(w, h)
  lamps()
  front(w, h, pink, "slash", function()
    camo(95, 0, 0, 380, 250, "#6b1452", 1, 0.45)
    logo("DINGDONG", 24, 36, 300, 74, "ghost", pink, cyan)
    tag("GERMANIUM RING", 26, 126, 250, 14, white)
    keys("source", 26, 174, 96, 42, cyan, SOURCES, "")
    ring(350, 30, 330, 190)
    scope(706, 30, 230, 190)
    local noted = at("source") == 1
    kn(noted and "interval" or "freq", 1014, 104, 44, cyan, nil, at("source") == 2)
    picks("wave", 956, 204, 118, 28, cyan, "")
    row({ "signal", "carrier", "gain" }, 1130, 110, 98, 34, { green, cyan, yellow })
    picks("diodes", 1112, 196, 180, 30, orange, "")
    row({ "null", "mix", "output" }, 1428, 110, 84, 29, { red, white, white })
  end)
end

local view = { name = "DINGDONG", line = "TWO TRANSFORMERS, FOUR GERMANIUM DIODES", seed = 95, style = "ghost", c = pink, c2 = cyan, cam = "#6b1452", lcd = "rose",
  chain = heard,
  picture = function(x, y, w, h)
    lamps()
    ring(x, y, 720, h)
    scope(x + 748, y, w - 748, h)
  end,
  groups = function()
    local src = at("source")
    return {
      { { "CARRIER", cyan, { { "source", keys = SOURCES, u = 2 }, { "freq", idle = src ~= 0 }, { "interval", idle = src ~= 1 }, { "glide", idle = src == 2 }, { "wave", keys = WAVES, u = 2.4, idle = src == 2 }, { "spread", idle = src == 2 } } } },
      { { "RING", pink, { { "signal" }, { "carrier" }, { "null" }, { "match" }, { "diodes", keys = true, u = 2.2 } } },
        { "OUT", yellow, { { "gain" }, { "mix" }, { "output" } } } } }
  end }
function onDraw(w, h) full(w, h, view) end
