-- ALIENATOR's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view
-- (scripture/brain/cells/alienator.md). The twelve bits of the word are lamps that light as they toggle; a tap on
-- one sets BITS down to it (BINARY: that bit out). Beside them a wave through the chosen mode.

local MAG, BIN = 0, 1
local shortModes = { "MAG", "BIN", "FOLD 1", "FOLD 2", "FOLD 3", "FOLD 4", "SWAP 1", "SWAP 2" }
local periodBeats = { 0.125, 0.25, 1 / 3, 0.5, 1, 2, 4, 8 }
local lengthBeats = { 0, 0.25, 0.5, 1, 2, 4, 8, 16 }   -- LENGTH's first: the PERIOD
local targets = { "rate", "cutoff", "bits", "drive" }
local leds = {}
for b = 0, 11 do leds[b] = 0 end

local function beat() return core.running() and core.beat() or frame / 60 * core.tempo() / 60 end
local function kept(b) if at("mode") == BIN then return b ~= 12 - at("bits") end return b >= 12 - at("bits") end
local function word12(x, y, w, h)         -- bit 11 first
  frameOf(x, y, w, h, red)
  local each = (w - 12) / 12
  for i = 0, 11 do
    local b, bx = 11 - i, x + 6 + i * each
    if tap(bx, y, each, h) then param.set("bits", 12 - b) touched = "bits" end
    leds[b] = max(leds[b] * 0.8, meter.get("bit." .. b) > 0.5 and 1 or 0)
    local lit = kept(b)
    rect(bx + 2, y + 8, each - 4, h - 34, { colour = tint(lit and red or grey, lit and 0.25 + 0.75 * leds[b] or 0.12), fill = true, glow = lit and 9 * leds[b] or 0 })
    write(tostring(b), bx, y + h - 13, each, 2, lit and white or grey, 0)
  end
end
-- one cycle in and out, a sketch: quantised to the bits, folded or its halves swapped
local function crush(v)
  local m, steps = at("mode"), 2 ^ (at("bits") - 1)
  if m == BIN then return floor(v * 6 + 0.5) / 6 + (floor((v + 1) * 2 ^ min(6, at("bits"))) % 2 - 0.5) * 0.35 end
  if m >= 2 and m <= 5 then v = v * (1.4 + (m - 2) * 0.9) v = 1 - abs((v + 1) % 4 - 2) end
  if m >= 6 then v = v + (m == 6 and 1 or 0.5) if v > 1 then v = v - 2 end end
  return floor(v * steps + 0.5) / steps
end
local function wave(x, y, w, h)
  frameOf(x, y, w, h, cyan)
  local big, cy, a = w > 500, y + h / 2, h * 0.36
  local hold = 1 + floor((1 - param.get("rate")) * 14)
  draw.keep(string.format("wave%g:%d:%d:%d", w, at("mode"), at("bits"), hold), function()
    local clean = {}
    for i = 0, 60 do clean[#clean + 1], clean[#clean + 2] = x + 4 + (w - 8) * i / 60, cy - sin(i / 60 * 4 * math.pi) * a end
    path(clean, tint(white, 0.35), 1.5)
    columns(x + 4, w - 8, 3, function(t)
      return cy - max(-1.25, min(1.25, crush(sin(floor(t * 180 / hold) * hold / 180 * 4 * math.pi)))) * a
    end, red)
  end)
  write(infoOf("mode").options[at("mode") + 1], x + 10, y + 16, w - 20, big and 4 or 2.5, white, -1)
end
local function shapeAt(p)
  local k = at("lfo.shape")
  if k == 1 then return p < 0.5 and 4 * p - 1 or 3 - 4 * p elseif k == 2 then return 2 * p - 1 elseif k == 3 then return p < 0.5 and 1 or -1
  elseif k == 4 then return ({ 0.6, -0.3, 0.9, -0.8 })[floor(p * 4) % 4 + 1] end
  return sin(2 * math.pi * p)
end
local function lfo(x, y, w, h)
  local on = param.get("lfo.depth") > 0
  local c = on and hot or grey
  frameOf(x, y, w, h, c)
  local p = {}
  for i = 0, 64 do p[#p + 1] = x + 4 + (w - 8) * i / 64 p[#p + 1] = y + h / 2 - shapeAt(i / 64) * h * 0.36 end
  path(p, c, 3, on and 6 or 0)
  local long = at("lfo.length") == 0 and periodBeats[at("period") + 1] or lengthBeats[at("lfo.length") + 1]
  local t = beat() % long / long
  rect(x + 4 + (w - 12) * t, y + 2, 4, h - 4, { colour = tint(white, on and 0.8 or 0.3), fill = true })
  write(on and "LFO > " .. param.text("lfo.target") or "LFO OFF", x + 10, y + 16, w - 20, 2.5, white, -1)
end
local function gate(x, y)                 -- the rhythm's lamp
  local lit = at("rhythm") == 0 and 0.35 or meter.get("gate") > 0.5 and 1 or 0.1
  rect(x, y, 22, 22, { colour = tint(red, lit), fill = true, glow = 14 * lit })
end

function onRack(w, h)
  front(w, h, red, "slash", function()
    camo(173, 0, 0, 470, 250, "#a8283a", 1, 0.44)
    logo("ALIENATOR", 24, 30, 390, 72, "split", red, cyan)
    tag("TWELVE BITS, REWIRED", 26, 116, 270, 15, white)
    picks("mode", 26, 176, 220, 44, red)
    flip("rhythm", 268, 176, 120, 44, orange, "RHYTHM", { "STEADY", "BLINK" })
    gate(400, 187)
    word12(446, 32, 330, 106)
    wave(446, 160, 330, 62)
    row({ "drive", "rate", "bits" }, 850, 126, 104, 36, { red, red, orange })
    row({ "cutoff", "reso" }, 1172, 126, 104, 36, cyan)
    keys("filter", 1328, 92, 66, 60, cyan, nil, "FILTER", 1)
    row({ "output", "mix" }, 1454, 126, 104, 36, white)
  end)
end

local view = { name = "ALIENATOR", line = "TWELVE BITS, REWIRED", seed = 173, style = "split", c = red, c2 = cyan, lcd = "rose",
  picture = function(x, y, w, h)
    word12(x, y, w * 0.40, h) wave(x + w * 0.40 + 22, y, w * 0.32 - 22, h) lfo(x + w * 0.72 + 22, y, w * 0.28 - 22, h)
    gate(x + w - 34, y + h - 34)
  end,
  chain = function() return shortModes[at("mode") + 1] .. " " .. (at("mode") == BIN and "BIT " .. 12 - at("bits") .. " OUT" or at("bits") .. " BITS") end,
  groups = function()
    local still = param.get("lfo.depth") <= 0
    return { { { "BITS", red, { { "mode", keys = shortModes, u = 3.6, across = 4 }, { "bits" }, { "drive" }, { "rate" } } },
        { "FILTER", cyan, { { "cutoff" }, { "reso" }, { "filter", keys = true, u = 1.5 } } }, { "OUT", white, { { "output" }, { "mix" } } } },
      { { "RHYTHM", orange, { { "rhythm", keys = true, u = 1.7 }, { "period", keys = true, u = 3, across = 4 } } },
        { "LFO", hot, { { "lfo.depth" }, { "lfo.target", keys = true, u = 1.7, across = 2 }, { "lfo.shape", keys = true, u = 2.4, across = 3 }, { "lfo.length", keys = true, u = 3, across = 4, idle = still } } } } }
  end }
function onDraw(w, h) full(w, h, view) end
