-- PULTEQ's panel, on the rack kit (src/CELLS/runtime/rack.lua): the front of the old tube equalizer - lows at the left,
-- highs at the right, their switches between - with its curve over it. With EQ at MID/SIDE there are two fronts, and MID
-- and SIDE over the picture say whose knobs these are.

local lines = { {}, {} }
local side = false                     -- the side's front in hand, while there are two
local function apart() return at("eq") == 2 end
local function own(id) return apart() and side and "s." .. id or id end
local LOWS, HIGHS, CUTS = { 20, 30, 60, 100 }, { 3000, 4000, 5000, 6000, 10000, 12000, 16000 }, { 20000, 10000, 5000 }

local function curveOf(k, x, y, w, h, c, thick, shade_)
  local t = trace.get(k, lines[k])
  if not t or #t < 121 then return end
  local p, zero, n = {}, y + h / 2, w < 400 and 2 or 1
  for i = 1, 121, n do
    p[#p + 1] = x + 4 + (w - 8) * (i - 1) / 120
    p[#p + 1] = max(y + 4, min(y + h - 4, zero - t[i] / 40 * h))
  end
  path(p, c, thick, 8, zero, shade_ and tint(c, 0.18))
end
local function curve(x, y, w, h)
  frameOf(x, y, w, h, orange)
  local zero = y + h / 2
  for _, f in ipairs({ 100, 1000, 10000 }) do
    local gx = x + w * log(f / 20, 10) / 3
    line(gx, y + 2, gx, y + h - 2, tint(orange, 0.35), 1)
    if f < 10000 or w > 800 then write(f >= 1000 and f // 1000 .. "K" or tostring(f), gx + 6, y + h - 12, 60, 2, grey, -1) end
  end
  for _, dB in ipairs({ -12, 12 }) do
    line(x + 2, zero - dB / 40 * h, x + w - 2, zero - dB / 40 * h, tint(white, 0.12), 1)
    write(dB > 0 and "+12" or "-12", x + 6, zero - dB / 40 * h + 9, 60, 2, grey, -1)
  end
  line(x + 2, zero, x + w - 2, zero, tint(white, 0.4), 1)
  if apart() then
    curveOf(side and 1 or 2, x, y, w, h, tint(side and orange or cyan, 0.45), 2)
    curveOf(side and 2 or 1, x, y, w, h, side and cyan or orange, w > 800 and 5 or 3.5, true)
  else curveOf(1, x, y, w, h, at("eq") == 0 and grey or orange, w > 800 and 5 or 3.5, at("eq") == 1) end
end
-- the tube: the more DRIVE, and the more comes through it, the brighter
local warm = 0
local function valve(x, y, w, h)
  local d = param.at("drive") / 10
  warm = warm + (d * (0.35 + 0.65 * level("out")) - warm) * 0.2
  frameOf(x, y, w, h, red)
  local cx, cw, top, foot = x + w / 2, min(w * 0.5, h * 0.42), y + h * 0.10, y + h * 0.80
  rect(cx - cw / 2, top, cw, foot - top, { colour = tint("#7fd4ff", 0.10), fill = true, round = cw * 0.45 * s })
  rect(cx - cw / 2, top, cw, foot - top, { colour = tint(white, 0.55), thick = 2, round = cw * 0.45 * s })
  rect(cx - cw * 0.26, top + (foot - top) * 0.24, cw * 0.52, (foot - top) * 0.50, { colour = "#3a3742", fill = true })
  for i = 0, 4 do
    local ly = top + (foot - top) * (0.30 + 0.09 * i)
    line(cx - cw * 0.20, ly, cx + cw * 0.20, ly, tint(orange, 0.15 + 0.85 * min(1, warm * 1.6)), 3, 16 * warm)
  end
  rect(cx - 3, top + (foot - top) * 0.74, 6, (foot - top) * 0.18, { colour = tint(red, 0.3 + 0.7 * min(1, warm * 2)), fill = true, glow = 14 * warm })
  for i = -2, 2 do line(cx + i * cw * 0.16, foot, cx + i * cw * 0.16, foot + h * 0.09, "#b9b4c6", 3) end
end

-- Faust's name, in its own letters: the network is a program of its
local faustLogo = table.concat({
  "XXXXXXXX       XXX         XX     XXX       XXXXXX      XXXXXXXXXX",
  "XXXXXXXX       XXXX        XXX    XXX      XXXXXXXX    XXXXXXXXXXX",
  "XXXXXXXX      XXXXX        XXX    XXX      XXX XXX      XXXXXXXXXX",
  "XXX           XXXXX        XXX    XXX     XXX              XXX    ",
  "XXX          XXX XXX       XXX    XXX     XXXX             XXX    ",
  "XXXXXX       XXX XXX       XXX    XXX      XXXXXX          XXX    ",
  "XXXXXXX      XX  XXX       XXX    XXX       XXXXXX         XXX    ",
  "XXXXXXX     XXX   XXX      XXX    XXX         XXXXX        XXX    ",
  "XXX                        XXX    XXX           XXX        XXX    ",
  "XXX                        XXX    XXX      X    XXX        XXX    ",
  "XXX        XXX     XXX     XXXXXXXXX      XXXXXXXXX        XXX    ",
  "XXX        XXX     XXX      XXXXXXXX      XXXXXXXX         XXX    ",
  "XXX         XX     XX        XXXXX          XXXXX           XX    " }, "\n")
local function faust(x, y) draw.pixels(faustLogo, ox + x * s, oy + y * s, 1.3 * s, { colour = tint(white, 0.75) }) end

function onRack(w, h)
  front(w, h, orange, "foot", function()
    camo(211, 0, 0, 400, 250, "#8a3d10", 1, 0.46)
    logo("PULTEQ", 24, 40, 270, 78, "solid", orange, cyan)
    tag("PROGRAM EQUALIZER", 26, 128, 240, 14, white)
    keys("eq", 26, 176, 88, 40, orange, { "OUT", "STEREO", "M/S" }, "")
    curve(330, 40, 300, 172)
    if apart() then
      for i, t in ipairs({ "MID", "SIDE" }) do
        local lit, bx = side == (i == 2), 660
        local by = 60 + (i - 1) * 66
        if tap(bx, by, 62, 60) then side = i == 2 end
        rect(bx, by, 62, 56, { colour = lit and tint(i == 2 and cyan or orange, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 7 or 0 })
        rect(bx, by, 62, 56, { colour = lit and white or "#55505f", thick = 1.5, round = 3 * s })
        write(t, bx + 3, by + 28, 56, 2, lit and coal or white, 0)
      end
    end
    row({ own("boostlow"), own("attenlow") }, 784, 96, 96, 33, orange, { "LOW BOOST", "LOW ATTEN" })
    picks(own("low"), 744, 184, 176, 30, orange, "")
    row({ own("boosthigh"), own("bandwidth"), own("attenhigh") }, 986, 96, 96, 33, { yellow, yellow, hot }, { "HI BOOST", "BANDW.", "HI ATTEN" })
    picks(own("high"), 946, 184, 134, 30, yellow, "")
    picks(own("cut"), 1092, 184, 134, 30, hot, "")
    row({ "drive", "output", "mix" }, 1300, 110, 104, 35, { red, white, white })
    faust(1520, 12)
  end)
end

local view = { name = "PULTEQ", line = "PROGRAM EQUALIZER", seed = 211, style = "solid", c = orange, c2 = cyan, cam = "#8a3d10", lcd = "amber",
  chain = function() return param.text(own("low")) .. " HZ  " .. param.text(own("high")) .. "HZ" end,
  picture = function(x, y, w, h)
    faust(1590 - 330, 54)
    local cw = w - 300
    curve(x, y, cw, h)
    if apart() then
      for i, t in ipairs({ "MID", "SIDE" }) do
        local lit, bx = side == (i == 2), x + 16 + (i - 1) * 126
        if tap(bx, y + 12, 120, 44) then side = i == 2 end
        rect(bx, y + 12, 120, 44, { colour = lit and tint(i == 2 and cyan or orange, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 8 or 0 })
        rect(bx, y + 12, 120, 44, { colour = lit and white or "#55505f", thick = 1.5, round = 3 * s })
        write(t, bx + 4, y + 34, 112, 3, lit and coal or white, 0)
      end
    end
    valve(x + cw + 26, y, 270, h)
  end,
  groups = function()
    local c = apart() and side and cyan or orange
    local whose = apart() and (side and "SIDE " or "MID ") or ""
    return {
      { { whose .. "LOW FREQUENCY", c, { { own("boostlow"), name = "BOOST" }, { own("attenlow"), name = "ATTEN" }, { own("low"), keys = true, u = 2.2, name = "HZ" } } },
        { whose .. "HIGH FREQUENCY", yellow, { { own("boosthigh"), name = "BOOST" }, { own("bandwidth") }, { own("high"), keys = true, u = 3.4, name = "HZ" } } } },
      { { whose .. "HIGH CUT", hot, { { own("attenhigh"), name = "ATTEN" }, { own("cut"), keys = true, u = 1.7, name = "HZ" } } },
        { "TUBE", red, { { "drive" }, { "sampling", keys = true, u = 1.5, idle = at("drive") == 0 } } },
        { "UNIT", green, { { "eq", keys = { "OUT", "STEREO", "M/S" }, u = 2.2 }, { "input" }, { "mix" }, { "output" } } } } }
  end }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  full(w, h, view)
end
