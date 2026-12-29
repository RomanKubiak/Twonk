-- ENDLESS's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. The note's partials stand
-- where they sound: the string's share bright, what is held for it glowing above. Beside them the string and the
-- pedal's level over the last eight seconds.

local parts, levelsOf = {}, {}
local function tall(v) return max(0, min(1, 1 + 20 * log(max(v, 1e-6), 10) / 66)) end

local function partials(x, y, w, h)
  frameOf(x, y, w, h, violet)
  local p = trace.get(1, parts)
  local n = p and p[1] or 0
  local foot, high = y + h - 20, h - 30
  for i, hz in ipairs({ 55, 110, 220, 440, 880, 1760, 3520 }) do
    local gx = x + w * log(hz / 30, 2) / log(7000 / 30, 2)
    line(gx, y + 4, gx, foot, tint(white, 0.10), 1)
    write("A" .. i, gx - 24, y + h - 9, 48, w > 500 and 2 or 1.5, grey, 0)
  end
  local cold = at("hold") == 1
  for i = 0, n - 1 do
    local hz, held, live = p[2 + 3 * i] or 0, p[3 + 3 * i] or 0, p[4 + 3 * i] or 0
    if hz > 30 then
      local gx = x + w * log(hz / 30, 2) / log(7000 / 30, 2)
      local a, b = tall(held) * high, tall(live) * high
      local wide = w > 500 and 9 or 5
      for k = 0, floor(a / 9) - 1 do   -- in blocks, the held part breathing
        local on = share(i * 7 + k * 3 + floor(frame / 9)) > 0.12
        if k * 9 > b and on then rect(gx - wide / 2, foot - (k + 1) * 9, wide, 7, { colour = tint(cold and white or hot, 0.9), fill = true, glow = 5 }) end
      end
      if b > 1 then rect(gx - wide / 2, foot - b, wide, b, { colour = cyan, fill = true }) end
    end
  end
  line(x, foot, x + w, foot, tint(white, 0.4), 1.5)
  if cold then write("HELD", x + 12, y + 18, 160, w > 500 and 4 or 3, white, -1, 8) end
  if n < 1 then write("PLAY A NOTE", x, y + h * 0.45, w, w > 500 and 4 or 2.5, tint(white, 0.45), 0) end
end

local function goingBy(x, y, w, h)
  frameOf(x, y, w, h, cyan)
  local v = trace.get(2, levelsOf)
  local n = v and #v // 2 or 0
  if n > 1 then
    local a, b = {}, {}
    for i = 1, n, 2 do
      local gx = x + 4 + (w - 8) * (i - 1) / (n - 1)
      a[#a + 1] = gx a[#a + 1] = y + h - 4 - tall(v[i]) * (h - 10)
      b[#b + 1] = gx b[#b + 1] = y + h - 4 - tall(v[n + i]) * (h - 10)
    end
    path(b, hot, 4, 7, y + h - 4, tint(hot, 0.20))
    path(a, cyan, 3, 4)
  end
end

local function buttons(x, y, w, h)
  flip("hold", x, y, w, h, white, "", { "HOLD", "HELD" })
  pad("clear", x + w + 10, y, w, h, hot, "CLEAR")
end

function onRack(w, h)
  front(w, h, violet, "foot", function()
    camo(58, 0, 0, 420, 250, "#5a2ec4", 1, 0.44)
    logo("ENDLESS", 24, 30, 330, 80, "ghost", violet, cyan)
    tag("SUSTAINER", 26, 122, 160, 15, white)
    buttons(26, 162, 140, 50)
    partials(386, 34, 330, 178)
    goingBy(742, 34, 190, 178)
    kn("sustain", 1010, 126, 44, hot)
    kn("length", 1140, 126, 44, violet)
    row({ "attack", "bloom" }, 1256, 126, 90, 31, cyan)
    row({ "heat", "level", "mix" }, 1428, 126, 84, 30, { orange, white, white })
  end)
end

local view = { name = "ENDLESS", line = "SUSTAINER / NOTES THAT STAY", seed = 58, style = "ghost", c = violet, c2 = cyan, cam = "#5a2ec4", lcd = "ice",
  chain = function() return param.text("length") end,
  picture = function(x, y, w, h)
    local a = w * 0.62
    partials(x, y, a, h)
    goingBy(x + a + 22, y, w - a - 22, h)
    write("STRING", x + a + 34, y + 16, 130, 3, cyan, -1) write("PEDAL", x + a + 170, y + 16, 110, 3, hot, -1)
  end,
  groups = { { { "RING", violet, { { "length" }, { "ring" }, { "bloom" }, { "damp" }, { "sense" }, { "notes", keys = true, u = 1.8 }, { "hold", keys = { "OFF", "HELD" }, u = 1.6 }, { "clear", pad = "CLEAR", u = 1.4 } } },
      { "GHOSTS", hot, { { "down" }, { "up" }, { "drift" }, { "width" } } } },
    { { "PEDAL", cyan, { { "sustain" }, { "attack" }, { "gate" }, { "heat" }, { "tone" } } }, { "OUT", white, { { "level" }, { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
