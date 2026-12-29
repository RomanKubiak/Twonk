-- EQ's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. The curve is what the
-- filters of brain/src/MIXER/EQ/Equalizer.cpp do, 20 Hz .. 20 kHz, +-24 dB.

local cos = math.cos
-- a section's gain in dB at w, as the cookbook has it: b0, b1, b2, a0, a1, a2
local function gainAt(q, w)
  local c1, s1, c2, s2 = cos(w), sin(w), cos(2 * w), sin(2 * w)
  local nr, ni = q[1] + q[2] * c1 + q[3] * c2, q[2] * s1 + q[3] * s2
  local dr, di = q[4] + q[5] * c1 + q[6] * c2, q[5] * s1 + q[6] * s2
  return 10 * log(max(1e-9, (nr * nr + ni * ni) / (dr * dr + di * di)), 10)
end
local rate = 48000
local function sections()
  local list = {}
  local function add(kind, hz, dB, q)
    local w = 2 * math.pi * min(hz, rate * 0.45) / rate
    local c, a = cos(w), 10 ^ (dB / 40)
    local alpha = sin(w) / (2 * q)
    local r = 2 * sqrt(a) * alpha
    if kind == "peak" then list[#list + 1] = { 1 + alpha * a, -2 * c, 1 - alpha * a, 1 + alpha / a, -2 * c, 1 - alpha / a }
    elseif kind == "low" then list[#list + 1] = { a * (a + 1 - (a - 1) * c + r), 2 * a * (a - 1 - (a + 1) * c), a * (a + 1 - (a - 1) * c - r), a + 1 + (a - 1) * c + r, -2 * (a - 1 + (a + 1) * c), a + 1 + (a - 1) * c - r }
    elseif kind == "high" then list[#list + 1] = { a * (a + 1 + (a - 1) * c + r), -2 * a * (a - 1 + (a + 1) * c), a * (a + 1 + (a - 1) * c - r), a + 1 - (a - 1) * c + r, 2 * (a - 1 - (a + 1) * c), a + 1 - (a - 1) * c - r }
    elseif kind == "cutlow" then list[#list + 1] = { (1 + c) / 2, -1 - c, (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha }
    else list[#list + 1] = { (1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha } end
  end
  local lo, hi = param.get("locut"), param.get("hicut")
  if lo > 0.001 then add("cutlow", 20 * 50 ^ lo, 0, 0.7071) end
  add("low", 120, (param.get("low") - 0.5) * 30, 0.7071)
  add("peak", 100 * 100 ^ param.get("midfreq"), (param.get("mid") - 0.5) * 30, 0.9)
  add("high", 8000, (param.get("high") - 0.5) * 30, 0.7071)
  if hi < 0.999 then add("cuthigh", 1000 * 20 ^ hi, 0, 0.7071) end
  return list
end
local ids = { "low", "mid", "midfreq", "high", "locut", "hicut" }
local function curve(x, y, w, h)
  frameOf(x, y, w, h, green)
  local big = w > 800
  local key = "curve" .. w
  for _, id in ipairs(ids) do key = key .. string.format(":%.4f", param.get(id)) end
  draw.keep(key, function()
    local zero = y + h * 0.5
    for _, f in ipairs({ 100, 1000, 10000 }) do
      local gx = x + w * log(f / 20, 10) / 3
      line(gx, y + 2, gx, y + h - 2, tint(green, 0.35), 1)
      write(f >= 1000 and f // 1000 .. "K" or tostring(f), gx + 6, y + h - 12, 60, 2, grey, -1)
    end
    line(x + 2, zero, x + w - 2, zero, tint(white, 0.4), 1)
    local list, p, n = sections(), {}, big and 220 or 110
    for i = 0, n do
      local ww, dB = 2 * math.pi * 20 * 1000 ^ (i / n) / rate, 0
      for _, q in ipairs(list) do dB = dB + gainAt(q, ww) end
      p[#p + 1] = x + 4 + (w - 8) * i / n
      p[#p + 1] = max(y + 4, min(y + h - 4, zero - dB / 48 * h))
    end
    path(p, green, big and 5 or 3.5, 8, zero, tint(green, 0.18))
    -- where the bands are held
    for _, b in ipairs({ { "low", 120, cyan }, { "mid", 100 * 100 ^ param.get("midfreq"), yellow }, { "high", 8000, hot } }) do
      local bx, size = x + w * log(b[2] / 20, 10) / 3, big and 9 or 6
      rect(bx - size, zero - (param.get(b[1]) - 0.5) * 30 / 48 * h - size, 2 * size, 2 * size, { colour = b[3], fill = true, glow = 6 })
    end
  end)
end

function onRack(w, h)
  front(w, h, green, "pins", function()
    camo(131, 0, 120, 380, 130, "#1fae54", 1)
    logo("EQ", 24, 42, 200, 84, "split", green, cyan)
    tag("THREE BANDS, TWO CUTS", 26, 142, 260, 15, white)
    curve(306, 42, 500, 172)
    bracket("BANDS", 846, 34, 456, green)
    row({ "low", "mid", "midfreq", "high" }, 904, 140, 114, 36, { cyan, yellow, yellow, hot })
    bracket("CUTS", 1330, 34, 232, white)
    row({ "locut", "hicut" }, 1390, 140, 114, 36, white)
  end)
end

local view = { name = "EQ", line = "THREE BANDS, TWO CUTS", seed = 131, style = "split", c = green, c2 = cyan, lcd = "green", picture = curve,
  chain = function() return "MID " .. param.text("midfreq") end,
  groups = { { { "BANDS", green, { { "low" }, { "mid" }, { "midfreq" }, { "high" } } }, { "CUTS", white, { { "locut" }, { "hicut" } } } } } }
function onDraw(w, h) full(w, h, view) end
