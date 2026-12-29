-- DRIVE's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

local CLIP, DIODE, GERM, RAT, MUFF, FOLD, TBEND = 0, 1, 2, 3, 4, 5, 6
-- a sketch of what each model does to a wave
local function bend(v, model, gain)
  v = v * gain
  if model == CLIP then return max(-1, min(1, v)) end
  if model == FOLD then return sin(v * 1.6) end
  if model == DIODE then return v / (1 + abs(v)) end
  if model == GERM or model == TBEND then return v > 0 and 1 - math.exp(-v) or -0.7 * (1 - math.exp(v * 1.6)) end
  if model == MUFF then v = v * 1.5 end
  local a, b = math.exp(v), math.exp(-v)
  return (a - b) / (a + b)
end
-- the wave going in, thin, and coming out
local function waves(x, y, w, h)
  frameOf(x, y, w, h, red)
  local big = w > 800
  local model, gain = at("model"), 1 + param.get("drive") * 9
  local cy, a, clean, dirty = y + h / 2, h * 0.38, {}, {}
  for i = 0, 150 do
    local t = i / 150
    local v, px1 = sin(t * 2 * math.pi * (big and 4 or 2) - frame * 0.06), x + 4 + (w - 8) * t
    clean[#clean + 1] = px1 clean[#clean + 1] = cy - v * a * 0.6
    dirty[#dirty + 1] = px1 dirty[#dirty + 1] = cy - bend(v, model, gain) * a
  end
  path(clean, tint(cyan, 0.6), 1.5)
  path(dirty, hot, big and 5 or 3.5, 9, cy, tint(red, 0.20))
  write(param.text("model"), x + 10, y + 18, 200, big and 5 or 3, white, -1)
end

function onRack(w, h)
  front(w, h, red, "slash", function()
    camo(53, 0, 0, 430, 172, red, 1)
    logo("DRIVE", 24, 22, 380, 112, "ghost", red, hot)
    tag("SEVEN WAYS TO BREAK IT", 26, 146, 330, 16, white)
    picks("model", 30, 196, 210, 44, red)
    waves(440, 34, 330, 180)
    kn("drive", 874, 132, 56, red)
    row({ "tone", "level" }, 1012, 128, 106, 37, orange)
    row({ "gate", "locut", "hicut" }, 1232, 128, 98, 33, cyan)
    kn("mix", 1534, 128, 36, white)
  end)
end

local view = { name = "DRIVE", line = "SEVEN WAYS TO BREAK IT", seed = 53, style = "ghost", c = red, c2 = hot, lcd = "dark", picture = waves,
  chain = function() return param.text("model") end,
  groups = { { { "PEDAL", red, { { "model", keys = true, u = 4.6 }, { "drive" }, { "tone" }, { "level" } } },
    { "FRAME", cyan, { { "gate" }, { "locut" }, { "hicut" } } }, { "OUT", white, { { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
