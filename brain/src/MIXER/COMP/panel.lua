-- COMP's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. The curve is the one
-- of brain/src/MIXER/COMP/Compressor.cpp, -60 .. 0 dB; beside it the gain taken away over the last seconds.

local function threshold() return -60 + 60 * param.get("thresh") end
local function slope() local v = param.get("ratio") return v >= 0.99 and 0 or (1 - v) ^ 2 end
local function dB(v) return 20 * log(max(v, 1e-6), 10) end
local past, at0, told = {}, 0, -1     -- the reduction in dB, a ring; when it was last read
local LONG = 160
for i = 0, LONG - 1 do past[i] = 0 end
local shown = 0
local function listen()
  if told == frame then return end
  told = frame
  local now = max(0, -dB(meter.get("reduction")))
  shown = max(now, shown * 0.88)
  if frame % 2 == 0 then at0 = (at0 + 1) % LONG past[at0] = shown end
end

local function transfer(x, y, w, h)
  frameOf(x, y, w, h, orange)
  local t, k = threshold(), slope()
  local function to(v) return x + 4 + (w - 8) * (v + 60) / 60 end
  local function up(v) return y + h - 4 - (h - 8) * (v + 60) / 60 end
  line(to(-60), up(-60), to(0), up(0), tint(white, 0.25), 1)
  path({ to(-60), up(-60), to(t), up(t), to(0), up(t - t * k) }, orange, w > 260 and 5 or 3.5, 8, y + h - 4, tint(orange, 0.18))
  local inn = max(-60, min(0, dB(meter.get("in"))))
  local out = inn > t and t + (inn - t) * k or inn
  rect(to(inn) - 6, up(out) - 6, 12, 12, { colour = white, fill = true, glow = 8 })
end
local function history(x, y, w, h)
  frameOf(x, y, w, h, hot)
  local each = (w - 8) / LONG
  local p = {}
  for i = 0, LONG - 1 do
    p[#p + 1] = x + 4 + i * each
    p[#p + 1] = y + 4 + min(1, past[(at0 + 1 + i) % LONG] / 24) * (h - 8)
  end
  path(p, hot, 3, 6, y + 4, tint(hot, 0.25))
  for i = 1, 3 do write("-" .. i * 6, x + w - 50, y + h * i / 4 - 8, 44, 2, grey, 1) end
end
local function picture(x, y, w, h)
  listen()
  local a = min(h * 1.35, w * 0.4)
  transfer(x, y, a, h)
  history(x + a + 22, y, w - a - 22, h)
  write("GAIN TAKEN AWAY", x + a + 34, y + h - 16, 300, w > 800 and 3 or 2, white, -1)
end

function onRack(w, h)
  front(w, h, orange, "slash", function()
    listen()
    camo(139, 0, 0, 400, 250, "#c4551a", 1, 0.44)
    logo("COMP", 24, 32, 300, 88, "split", orange)
    tag("PEAK COMPRESSOR", 26, 136, 250, 15, white)
    rect(18, 176, 316, 44, { colour = coal, fill = true })
    write("GR", 26, 198, 40, 3, hot, -1)
    for i = 0, 15 do rect(72 + i * 16, 184, 12, 28, { colour = tint(i > 11 and red or i > 7 and orange or yellow, shown > i * 1.25 + 0.4 and 1 or 0.16), fill = true }) end
    transfer(366, 34, 226, 180)
    history(618, 34, 210, 180)
    row({ "thresh", "ratio", "attack", "release" }, 906, 126, 108, 37, { orange, orange, cyan, cyan })
    row({ "makeup", "mix" }, 1350, 126, 104, 35, white)
    keys("sidechain", 1512, 76, 112, 46, hot, { "INT", "EXT" }, "SIDECHAIN", 1)
  end)
end

local view = { name = "COMP", line = "PEAK COMPRESSOR", seed = 139, style = "split", c = orange, lcd = "amber", picture = picture,
  chain = function() return param.text("ratio") .. "  " .. param.text("thresh") end,
  groups = { { { "DETECTOR", orange, { { "thresh" }, { "ratio" }, { "attack" }, { "release" }, { "sidechain", keys = true, u = 2.2 } } },
    { "OUT", white, { { "makeup" }, { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
