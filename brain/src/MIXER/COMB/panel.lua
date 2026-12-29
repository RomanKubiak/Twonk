-- COMB's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view (scripture/brain/cells/comb.md).
-- The teeth are the response as the plugin draws it, with the level compensation and GAIN, 20 Hz .. 20 kHz,
-- -16 .. +16 dB. FREQ turns on a log scale, as the ear hears it.

ranges.freq = { 20, 20000, "log" }
local names = { [0] = "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local function pitch()     -- FREQ as it sounds: with NOTE the nearest one
  local f = max(param.get("freq"), 1)
  local n = floor(69 + 12 * log(f / 440, 2) + 0.5)
  return at("note") == 1 and 440 * 2 ^ ((n - 69) / 12) or f, names[n % 12] .. n // 12 - 1
end
-- the response in dB at f, as the plugin's display has it (CombFilterDSP.hpp, responseDb)
local function response(freq, fb, mode, gain, f)
  local rate = 48000
  local th = 2 * math.pi * f / rate * max(1, min(rate / 20 + 2, rate / freq))
  local m
  if mode == 0 then m = 1 + 2 * fb * cos(th) + fb * fb else m = 1 / (1 - 2 * fb * cos(th) + fb * fb) end
  local norm = mode == 0 and 1 / (1 + fb) or 1 - fb
  return 10 * log(max(m, 1e-10), 10) + 20 * log(max(10 ^ (gain / 20) * norm, 1e-5), 10)
end
local function teeth(x, y, w, h)
  local mode, big = at("mode"), w > 800
  local c = mode == 0 and cyan or hot
  local freq, note = pitch()
  frameOf(x, y, w, h, c)
  local fb, gain = param.get("feedback"), param.get("gain")
  draw.keep(string.format("teeth%g:%.2f:%.4f:%.2f:%d", w, freq, fb, gain, mode), function()
    for _, f in ipairs({ 100, 1000, 10000 }) do
      local gx = x + w * log(f / 20, 10) / 3
      line(gx, y + 2, gx, y + h - 2, tint(c, 0.35), 1)
      write(f >= 1000 and f // 1000 .. "K" or tostring(f), gx + 6, y + h - 12, 60, 2, grey, -1)
    end
    columns(x + 4, w - 8, big and 4 or 3, function(t)
      return max(y + 5, min(y + h - 5, y + h * (0.5 - response(freq, fb, mode, gain, 20 * 1000 ^ t) / 32)))
    end, c, y + h - 4)
  end)
  local fx = x + w * log(freq / 20, 10) / 3
  for k = 0, 11 do rect(fx - 1, y + k * h / 12, 3, h / 24, { colour = tint(yellow, 0.9), fill = true }) end
  write(note, x + w - 130, y + (big and 26 or 18), 120, big and 6 or 3.5, white, 1)
end

function onRack(w, h)
  front(w, h, cyan, "slash", function()
    camo(157, 0, 0, 400, 250, hot, 1, 0.44)
    logo("COMB", 24, 34, 290, 88, "ghost", hot, cyan)
    tag("ONE DELAY, MANY TEETH", 26, 138, 270, 15, white)
    keys("mode", 26, 188, 112, 40, at("mode") == 0 and cyan or hot, { "FWD", "BACK" }, "")
    teeth(372, 34, 500, 180)
    kn("freq", 962, 128, 52, yellow)
    row({ "feedback", "gain", "mix" }, 1104, 126, 112, 37, { cyan, green, white })
    keys("note", 1420, 90, 98, 52, yellow, { "FREE", "NOTE" }, "PITCH")
  end)
end

local view = { name = "COMB", line = "ONE DELAY, MANY TEETH", seed = 157, style = "ghost", c = hot, c2 = cyan, lcd = "ice", picture = teeth,
  chain = function() return param.text("freq") end,
  groups = { { { "COMB", cyan, { { "freq" }, { "note", keys = { "ANY PITCH", "NOTES" }, u = 2.2, name = "PITCH" }, { "feedback" }, { "mode", keys = { "FWD ADD", "BACK RING" }, u = 2.2 }, { "gain" } } },
    { "OUT", white, { { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
