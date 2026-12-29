-- GRAINS' panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

-- the last seconds of sound, and the grains cut out of them where POSITION and DRIFT say: a sketch of the settings
local function cloud(x, y, w, h)
  frameOf(x, y, w, h, cyan)
  local big, still = w > 800, at("freeze") == 1
  local n, run = big and 150 or 60, still and 0 or frame * 0.01
  for i = 0, n - 1 do
    local t = i / n
    local v = (0.2 + 0.8 * abs(sin(t * 21 + run) * sin(t * 5.3 + 1 + run))) * h * 0.30
    rect(x + 4 + (w - 8) * t, y + h * 0.66 - v / 2, (w - 8) / n - 2, v, { colour = tint(still and cyan or blue, 0.55), fill = true })
  end
  local many = 3 + floor((big and 44 or 17) * shareOf("density") * (0.2 + 0.8 * shareOf("chance")))
  if at("mute") == 1 then many = 0 end
  local from, wide, long = 1 - shareOf("position"), 0.04 + 0.9 * shareOf("drift"), 0.5 + shareOf("length")
  for k = 1, many do
    local age = (frame * 0.012 + share(k * 5.1)) % 1
    local gx = x + w * max(0.05, min(0.95, from - wide * share(k * 3.1 + floor(frame * 0.012 + share(k * 5.1)))))
    local gy, gw, a = y + h * (0.14 + 0.62 * share(k * 1.7)), (big and 60 or 24) * long, sin(age * math.pi)
    local c, p = k % 3 == 0 and cyan or hot, {}
    for i = 0, 12 do p[#p + 1] = gx + gw * (i / 12 - 0.5) p[#p + 1] = gy - (big and 26 or 14) * sin(i / 12 * math.pi) ^ 2 end
    path(p, tint(c, a), 2, 3, gy, tint(c, a * 0.35))
  end
  write("NOW", x + w - 60, y + h - 12, 52, 2, grey, 1)
  write("PAST", x + 8, y + h - 12, 60, 2, grey, -1)
end

function onRack(w, h)
  front(w, h, cyan, "foot", function()
    camo(113, 0, 0, 390, 230, hot, 1, 0.45)
    logo("GRAINS", 24, 30, 340, 80, "ghost", hot, cyan)
    tag("GRANULAR SAMPLER / TIME SHREDDER", 26, 120, 360, 14, white)
    flip("freeze", 30, 170, 104, 46, cyan, "FREEZE") flip("sync", 150, 170, 84, 46, green, "SYNC") flip("mute", 250, 170, 84, 46, red, "MUTE")
    cloud(400, 32, 340, 172)
    row({ "density", "length", "position", "drift" }, 800, 122, 98, 33, hot)
    row({ "pitch", "reverse", "pan" }, 1192, 122, 98, 33, cyan)
    kn("feedback", 1486, 122, 33, orange)
    kn("mix", 1582, 122, 33, white)
  end)
end

local offOn = { "OFF", "ON" }
local view = { name = "GRAINS", line = "GRANULAR SAMPLER / TIME SHREDDER", seed = 113, style = "ghost", c = hot, lcd = "void", picture = cloud,
  chain = function() return param.text("density") end,
  groups = function()
    local timed = at("sync") == 1
    return { { { "START", hot, { { "density", idle = timed }, { "chance" }, { "jitter" }, { "sync", keys = offOn, u = 1.2 },
          { "note", keys = { "64", "32", "16", "8", "4", "2", "1" }, u = 2.7 }, { "rhythm", keys = { "STR", "DOT", "TRI" }, u = 1.6 }, { "mute", keys = offOn, u = 1.2 } } },
        { "PAST", cyan, { { "position" }, { "drift" }, { "freeze", keys = offOn, u = 1.2 } } } },
      { { "GRAIN", orange, { { "length" }, { "length.rnd" }, { "shape" }, { "pan" }, { "volume.rnd" } } },
        { "PITCH", violet, { { "pitch" }, { "pitch.rnd" }, { "reverse" } } }, { "OUT", white, { { "gain" }, { "feedback" }, { "level" }, { "mix" } } } } }
  end }
function onDraw(w, h) full(w, h, view) end
