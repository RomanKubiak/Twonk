-- RIOT's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. One big needle for what is
-- taken away, and the drums themselves going by: what comes in behind, what goes out in front, the squeeze from above.

local waves, gone = {}, {}
local needle, jolt = 0, 0
local function listen()
  local now = max(0, -20 * log(max(meter.get("reduction"), 1e-6), 10))
  if now > needle + 5 then jolt = 6 end
  jolt = max(0, jolt - 1)
  needle = now > needle and now or max(now, needle * 0.90)
end

-- the needle: 0 at the right, 30 dB at the left, as gain falls
local function dialOf(x, y, w, h)
  frameOf(x, y, w, h, hot)
  local cx, cy, r = x + w / 2, y + h * 0.98, h * 0.80
  local function point(d, k) local a = rad(50 - 100 * min(1, d / 30) ^ 0.75) return cx + sin(a) * r * k * 0.98, cy - cos(a) * r * k end
  for i = 0, 30 do
    local x1, y1 = point(i, 0.93)
    local x2, y2 = point(i, i % 6 == 0 and 1.08 or 1.0)
    local c = i > 18 and red or i > 9 and orange or yellow
    line(x1, y1, x2, y2, tint(c, i <= needle + 0.2 and 1 or 0.28), i % 6 == 0 and 5 or 3)
    if i % 6 == 0 and i > 0 then local a, b = point(i, 1.17) write(tostring(i), a - 24, b, 48, 2, white, 0) end
  end
  local shake = jolt > 0 and (share(frame) - 0.5) * jolt or 0
  local a, b = point(max(0, needle + shake), 0.98)
  if jolt > 0 then line(cx - 5, cy, a - 6, b, tint(cyan, 0.8), 4) line(cx + 5, cy, a + 6, b, tint(hot, 0.8), 4) end
  line(cx, cy, a, b, white, 4, 7)
  rect(cx - 15, cy - 16, 30, 16, { colour = hot, fill = true, glow = 6 + needle })
  write("DB GONE", x + 8, y + h - 14, w * 0.3, 2, grey, -1)
end

local function passing(x, y, w, h)
  frameOf(x, y, w, h, orange)
  local a, b = trace.get(1, waves), trace.get(2, gone)
  local n = b and #b or 0
  local mid, half = y + h * 0.56, h * 0.42
  if a and n > 0 and #a >= 2 * n then
    local each = w > 700 and 1 or 2
    local cw = (w - 8) / n
    for i = 1, n - each + 1, each do
      local p, q, g = 0, 0, 0
      for k = 0, each - 1 do p, q, g = max(p, a[i + k]), max(q, a[n + i + k]), max(g, b[i + k]) end
      p, q = min(1, p) * half, min(1, q) * half
      local xx = x + 4 + (i - 1) * cw
      if p > 1 then rect(xx, mid - p, cw * each - 1, 2 * p, { colour = tint(cyan, 0.35), fill = true }) end
      if q > 1 then rect(xx, mid - q, cw * each - 1, 2 * q, { colour = tint(g > 12 and red or orange, 0.85), fill = true }) end
      if g > 0.3 then rect(xx, y + 3, cw * each - 1, min(1, g / 30) * h * 0.5, { colour = tint(hot, 0.75), fill = true }) end
    end
  end
  line(x, mid, x + w, mid, tint(white, 0.3), 1)
end

function onRack(w, h)
  front(w, h, hot, "slash", function()
    listen()
    camo(77, 0, 0, 420, 250, hot, 1, 0.42)
    logo("RIOT", 24, 28, 260, 92, "ghost", red, yellow)
    tag("DRUM COMPRESSOR", 26, 134, 240, 15, white)
    keys("sidechain", 26, 184, 70, 38, hot, { "INT", "EXT" }, "")
    flip("clip", 180, 184, 84, 38, red, "", { "CLIP", "CLIP" })
    dialOf(316, 34, 286, 182)
    passing(630, 34, 220, 182)
    kn("sens", 930, 128, 46, hot)
    row({ "ratio", "attack", "release" }, 1050, 126, 92, 32, orange)
    row({ "punch", "bite", "crush" }, 1328, 126, 90, 32, yellow)
    kn("mix", 1594, 126, 32, white)
  end)
end

local view = { name = "RIOT", line = "DRUM COMPRESSOR WITH TEETH", seed = 77, style = "ghost", c = hot, c2 = yellow, cam = "#c4246a", lcd = "rose",
  chain = function() return param.text("ratio") .. "  " .. param.text("sens") end,
  picture = function(x, y, w, h)
    listen()
    local d = min(h * 1.7, w * 0.34)
    dialOf(x, y, d, h)
    passing(x + d + 22, y, w - d - 22, h)
    write("IN", x + d + 34, y + h - 16, 60, 3, cyan, -1) write("OUT", x + d + 90, y + h - 16, 80, 3, orange, -1) write("SQUEEZE", x + d + 180, y + h - 16, 200, 3, hot, -1)
  end,
  groups = function() return {
    { { "SQUEEZE", hot, { { "sens" }, { "ratio" }, { "attack" }, { "release" }, { "intime", keys = true, u = 1.4 }, { "keylow" }, { "sidechain", keys = { "INT", "EXT" }, u = 1.4 } } },
      { "HIT", yellow, { { "punch" }, { "body" }, { "gate" } } } },
    { { "DIRT", orange, { { "bite" }, { "crush" } } }, { "TONE", green, { { "weight" }, { "freq", idle = param.get("weight") < 0.005 }, { "tone" } } },
      { "PUMP", cyan, { { "pump" }, { "pumprate", keys = true, across = 3, u = 2.4 } } },
      { "OUT", white, { { "auto", keys = { "OFF", "ON" }, u = 1.2 }, { "makeup" }, { "clip", keys = { "OFF", "ON" }, u = 1.2 }, { "mix" } } } } } end }
function onDraw(w, h) full(w, h, view) end
