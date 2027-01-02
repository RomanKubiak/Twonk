-- 2K2DRIVE's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. The picture is the pedal
-- opened: the three vactrols with the one chosen lit by the CV, the 2K2M in its metal shell's place a glass one, glowing with
-- what it draws and white at the grid while that conducts, and the plate's and the grid's volts as they go.

local lines = { {}, {} }
local warm, white_, lit = 0, 0, 0
local LEDS = { [0] = red, green, blue }
local function follow()
  warm = warm + (min(1, meter.get("heat") / 1.1) - warm) * 0.25
  white_ = max(meter.get("grid") > 0.005 and 1 or 0, white_ * 0.8)
  lit = max(min(1, meter.get("light")), lit * 0.8)
end

local function tube(x, y, w, h)
  frameOf(x, y, w, h, orange)
  local cx, cw, top, foot = x + w / 2, min(w * 0.62, h * 0.50), y + h * 0.14, y + h * 0.80
  rect(cx - 7, y + h * 0.05, 14, h * 0.10, { colour = tint(white, 0.35 + 0.65 * white_), fill = true, glow = 14 * white_ })   -- the grid's cap
  rect(cx - cw / 2, top, cw, foot - top, { colour = tint(orange, 0.06 + 0.16 * warm), fill = true, round = cw * 0.4 * s, glow = 18 * warm })
  rect(cx - cw / 2, top, cw, foot - top, { colour = tint(white, 0.6), thick = 2, round = cw * 0.4 * s })
  local ph = (foot - top) * 0.52
  rect(cx - cw * 0.32, top + ph * 0.40, 5, ph, { colour = "#77747f", fill = true }) rect(cx + cw * 0.32 - 5, top + ph * 0.40, 5, ph, { colour = "#77747f", fill = true })
  for i = 0, 7 do   -- the screen and the grid, turn by turn
    local ly = top + ph * (0.44 + i * 0.13)
    line(cx - cw * 0.20, ly, cx - cw * 0.14, ly, yellow, 3) line(cx + cw * 0.14, ly, cx + cw * 0.20, ly, yellow, 3)
    line(cx - cw * 0.10, ly, cx - cw * 0.05, ly, tint(white, 0.4 + 0.6 * white_), 3, 8 * white_) line(cx + cw * 0.05, ly, cx + cw * 0.10, ly, tint(white, 0.4 + 0.6 * white_), 3, 8 * white_)
  end
  rect(cx - 2, top + ph * 0.40, 4, ph, { colour = tint(red, 0.5 + 0.5 * warm), fill = true, glow = 6 + 16 * warm })   -- the filament is the cathode
  rect(cx - cw * 0.44, foot - 2, cw * 0.88, h * 0.07, { colour = "#3a3742", fill = true })
  for i = -3, 3 do line(cx + i * cw * 0.12, foot + h * 0.06, cx + i * cw * 0.12, foot + h * 0.13, "#b9b4c6", 3) end
end

-- three LEDs over three LDRs; a tap takes one
local function vactrols(x, y, w, h)
  frameOf(x, y, w, h, LEDS[at("vactrol")])
  local each = w / 3
  for k = 0, 2 do
    local bx, mine = x + each * k, at("vactrol") == k
    if tap(bx, y, each, h) then param.set("vactrol", k) touched = "vactrol" mine = true end
    local c, cx, r = LEDS[k], bx + each / 2, min(each * 0.26, h * 0.15)
    local on = mine and lit or 0
    for ray = -2, 2 do line(cx + ray * r * 0.4, y + h * 0.28 + r, cx + ray * r * 0.62, y + h * 0.64 - r, tint(c, on * 0.9), 3, 10 * on) end
    draw.circle(ox + cx * s, oy + (y + h * 0.28) * s, r * s, { colour = tint(c, 0.22 + 0.78 * on), fill = true, glow = 24 * on })
    draw.circle(ox + cx * s, oy + (y + h * 0.28) * s, r * s, { colour = mine and white or tint(c, 0.7), thick = 2 })
    draw.circle(ox + cx * s, oy + (y + h * 0.64) * s, r * s, { colour = "#4a3520", fill = true })
    for i = -2, 2 do line(cx - r * 0.66, y + h * 0.64 + i * r * 0.3, cx + r * 0.66, y + h * 0.64 + i * r * 0.3, tint(orange, mine and 0.9 or 0.4), 2) end
    write(({ "RED", "GREEN", "BLUE" })[k + 1], bx + 4, y + h - 14, each - 8, 2, mine and white or grey, 0)
  end
end

-- the plate between the supply and nothing, and the grid under it about the filament's volts
local function scope(x, y, w, h)
  frameOf(x, y, w, h, green)
  local top, foot = y + 6, y + h - 6
  local function plateY(v) return foot - (foot - top) * max(0, min(1, v / 150)) end
  for _, v in ipairs({ 50, 100 }) do
    line(x + 2, plateY(v), x + w - 2, plateY(v), tint(white, 0.14), 1)
    if h > 120 then write(v .. "V", x + 6, plateY(v) + 9, 60, 2, grey, -1) end
  end
  local zero = plateY(28)
  line(x + 2, zero, x + w - 2, zero, tint(cyan, 0.4), 1)
  for k = 2, 1, -1 do
    local t = trace.get(k, lines[k])
    if t and #t >= 400 then
      local p = {}
      for i = 1, 400, w < 400 and 3 or 2 do
        p[#p + 1] = x + 4 + (w - 8) * (i - 1) / 399
        p[#p + 1] = k == 1 and plateY(t[i]) or max(top, min(foot, zero - t[i] * (foot - top) / 45))
      end
      path(p, k == 1 and green or tint(cyan, 0.7), k == 1 and 3.5 or 2, k == 1 and 8 or 0)
    end
  end
end

function onRack(w, h)
  follow()
  front(w, h, orange, "pins", function()
    camo(22, 0, 0, 380, 250, "#7a2c0a", 1, 0.44)
    logo("2K2DRIVE", 24, 44, 300, 74, "split", orange)
    tag("ONE PENTODE, PUSHED", 26, 134, 290, 14, white)
    keys("stereo", 26, 180, 110, 40, orange, nil, "")
    tube(352, 34, 130, 184)
    vactrols(506, 34, 232, 184)
    scope(762, 34, 210, 184)
    kn("drive", 1046, 106, 46, orange)
    row({ "cv", "follow" }, 1154, 104, 92, 31, LEDS[at("vactrol")])
    picks("key", 1112, 192, 176, 30, LEDS[at("vactrol")], "")
    row({ "treble", "low", "gain" }, 1340, 104, 84, 29, { yellow, yellow, white })
    kn("mix", 1584, 104, 29, white)
    picks("vactrol", 1306, 192, 200, 30, LEDS[at("vactrol")], "")
  end)
end

local view = { name = "2K2DRIVE", line = "ONE SOVIET PENTODE AT 150 VOLTS, PUSHED", seed = 22, style = "split", c = orange, cam = "#7a2c0a", lcd = "amber",
  chain = function() return string.format("%.2f MA", meter.get("heat")) end,
  picture = function(x, y, w, h)
    follow()
    vactrols(x, y, 480, h)
    tube(x + 508, y, 250, h)
    scope(x + 786, y, w - 786, h)
  end,
  groups = function()
    local c = LEDS[at("vactrol")]
    return {
      { { "PREAMP", orange, { { "input" }, { "drive" } } },
        { "VACTROL", c, { { "cv" }, { "follow" }, { "vactrol", keys = true, u = 2.1 }, { "key", keys = { "TRACK", "SIDE" }, u = 1.5, idle = at("follow") == 0 } } } },
      { { "TUBE", red, { { "screen" } } }, { "TONE", yellow, { { "treble" }, { "low" }, { "gain" } } },
        { "OUT", green, { { "stereo", keys = true, u = 1.7 }, { "mix" }, { "output" } } } } }
  end }
function onDraw(w, h) full(w, h, view) end
