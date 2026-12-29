-- VACMOD's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

-- the two that are multiplied, and what comes of it: a sketch, the carrier as fast and as loud as it is set
local function product(x, y, w, h)
  frameOf(x, y, w, h, orange)
  local big = w > 800
  local fast, loud = 3 + 14 * param.get("car.freq") * (big and 2 or 1), 0.3 + 0.7 * param.get("car.level")
  local a, b, c, n = {}, {}, {}, big and 420 or 200
  for i = 0, n do
    local t = i / n
    local m, k, px1 = sin(t * 3 * math.pi + frame * 0.04), sin(t * 2 * math.pi * fast - frame * 0.05) * loud, x + 4 + (w - 8) * t
    a[#a + 1] = px1 a[#a + 1] = y + h * 0.18 - m * h * 0.10
    b[#b + 1] = px1 b[#b + 1] = y + h * 0.42 - k * h * 0.09
    c[#c + 1] = px1 c[#c + 1] = y + h * 0.76 - m * k * h * 0.20
  end
  path(a, cyan, 2, 3) path(b, orange, 2, 3) path(c, hot, big and 4 or 3, 7)
  write("MODULATOR", x + 8, y + 10, 160, 2, cyan, -1)
  write("X CARRIER", x + 8, y + h * 0.31, 160, 2, orange, -1)
  write("= OUT", x + 8, y + h * 0.57, 160, 2, hot, -1)
end

function onRack(w, h)
  front(w, h, orange, "foot", function()
    camo(71, 0, 130, 430, 100, hot, 1, 0.38)
    logo("VACMOD", 24, 28, 340, 84, "split", orange)
    tag("RING MODULATOR + ATARI PUNK CONSOLE", 26, 120, 380, 14, white)
    picks("modulator", 22, 172, 128, 46, cyan) picks("carrier", 156, 172, 118, 46, orange) picks("clip", 280, 172, 130, 46, hot)
    product(430, 32, 330, 172)
    row({ "drive", "car.freq", "car.level", "balance", "feedback" }, 828, 122, 100, 34, orange, { "DRIVE", "FREQ", "CARRIER" })
    bracket("PUNK", 1278, 14, 206, hot)
    row({ "apc.pitch", "apc.pulse" }, 1330, 134, 104, 32, hot)
    kn("output", 1556, 126, 37, white)
  end, "in.left", "out")
end

local view = { name = "VACMOD", line = "RING MODULATOR + ATARI PUNK CONSOLE", seed = 71, style = "split", c = orange, cam = hot, lcd = "amber", a = "in.left",
  picture = product, chain = function() return param.text("modulator") .. " X " .. param.text("carrier") end,
  groups = { { { "ROUTING", cyan, { { "modulator", keys = true, u = 2.7 }, { "carrier", keys = true, u = 1.7 } } },
      { "BOARD", orange, { { "clip", keys = true, u = 2.7 }, { "drive" }, { "car.freq" }, { "car.level" }, { "balance" }, { "feedback" }, { "output" } } } },
    { { "ATARI PUNK CONSOLE", hot, { { "apc.pitch" }, { "apc.pulse" } } },
      { "MIDI", green, { { "midi", keys = true, u = 1.8 }, { "notes", keys = true, u = 1.6 }, { "bend", keys = true, u = 1.8 } } } } } }
function onDraw(w, h) full(w, h, view) end
