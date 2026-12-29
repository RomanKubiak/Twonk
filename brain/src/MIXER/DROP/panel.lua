-- DROP's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

-- the pitch going down (or up) the stairs from the line where it was
local function stairway(x, y, w, h)
  frameOf(x, y, w, h, yellow)
  local big = w > 800
  local n, info, shift = big and 24 or 12, infoOf("shift"), at("on") == 1 and param.get("shift") or 0
  local function height(v) return y + h * ((info.max - v) / (info.max - info.min)) * 0.86 + h * 0.07 end
  local zero, to = height(0), height(shift)
  line(x, zero, x + w, zero, tint(white, 0.4), 1)
  for i = 0, n - 1 do
    local yy, sx, sw = zero + (to - zero) * max(0, min(1, (i - n * 0.2) / (n * 0.5))), x + 8 + i * (w - 16) / n, (w - 16) / n - 3
    rect(sx, yy - 4, sw, 8, { colour = i % 2 == 0 and hot or yellow, fill = true, glow = 6 })
    rect(sx, min(yy, zero), sw, abs(yy - zero), { colour = tint(hot, 0.16), fill = true })
  end
  write(param.text("shift"), x + w - 190, y + 22, 180, big and 6 or 4, white, 1)
end

function onRack(w, h)
  front(w, h, yellow, "slash", function()
    camo(101, 0, 0, 420, 250, hot, 1, 0.44)
    logo("DROP", 24, 24, 300, 100, "split", yellow)
    tag("PITCH SHIFTER / WHAMMY / LO-FI", 26, 132, 320, 14, white)
    flip("on", 30, 176, 190, 50, hot, "", { "DROP OFF", "DROP ON" })
    stairway(360, 34, 290, 180)
    segments(string.format("%3d", floor(param.get("shift") + 0.5)), 688, 70, 84, red)
    say("SEMITONES", 678, 174, 180, 13, white)
    row({ "shift", "fine", "glide" }, 930, 124, 91, 31, yellow)
    kn("window", 1203, 124, 31, cyan)
    row({ "rate", "bits" }, 1294, 124, 91, 31, hot)
    row({ "tone", "mix" }, 1476, 124, 91, 31, white)
  end)
end

local view = { name = "DROP", line = "PITCH SHIFTER / WHAMMY / LO-FI", seed = 101, style = "split", c = yellow, cam = hot, lcd = "amber", picture = stairway,
  chain = function() return param.text("shift") end,
  groups = { { { "PITCH", yellow, { { "shift" }, { "fine" }, { "step", keys = true, u = 1.4 } } },
    { "PEDAL", hot, { { "on", keys = true, u = 1.2 }, { "glide" } } }, { "SPLICE", cyan, { { "window" }, { "splice", keys = true, u = 1.4 } } },
    { "LO-FI", red, { { "rate" }, { "bits" } } }, { "OUT", white, { { "tone" }, { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
