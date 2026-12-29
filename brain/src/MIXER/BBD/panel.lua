-- BBD's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

-- the buckets: a charge handed down the line, losing its top as it goes, more the older the chip
local function buckets(x, y, w, h)
  frameOf(x, y, w, h, hot)
  local big = w > 800
  local n = big and 32 or 13
  local each, foot, tall = (w - 20) / n, y + h - (big and 40 or 26), h - (big and 90 or 56)
  local age, loud = param.get("age"), 0.35 + 0.65 * level("in")
  for i = 0, n - 1 do
    local v = (0.5 + 0.5 * sin(i * 0.62 - frame * 0.10)) * loud
    v = v * (1 - age * 0.55 * i / n) + age * 0.16 * share(i + frame // 6)
    local bx = x + 10 + i * each
    rect(bx + 2, foot - tall, each - 5, tall, { colour = tint(hot, 0.30), thick = 1.5 })
    rect(bx + 5, foot - tall * v + 2, each - 11, tall * v - 2, { colour = tint(i % 2 == 0 and hot or cyan, 0.85 - 0.35 * i / n), fill = true, glow = i % 4 == 0 and 5 or 0 })
    if i < n - 1 then rect(bx + each - 4, foot - tall * 0.5, 5, 4, { colour = white, fill = true }) end
    rect(bx + 3, foot + 5, each - 7, 5, { colour = tint(white, (i + frame // 8) % 2 == 0 and 1 or 0.2), fill = true })
  end
  write("CLOCK", x + 10, y + h - 9, 80, 2, grey, -1)
  write(param.text("time"), x + w - 170, y + 14, 160, big and 4 or 2.5, white, 1)
  write(param.text("stages") .. " STAGES", x + 10, y + 14, 220, big and 4 or 2.5, hot, -1)
end

function onRack(w, h)
  front(w, h, hot, "foot", function()
    camo(3, 0, 40, 440, 190, hot, 1)
    logo("BBD", 24, 40, 230, 96, "split", hot)
    tag("BUCKET BRIGADE DELAY LINE", 26, 146, 300, 15, white)
    picks("stages", 26, 190, 200, 42, hot)
    buckets(330, 34, 330, 166)
    row({ "time", "feedback", "age", "drive" }, 734, 124, 102, 35, hot)
    row({ "rate", "depth", "spread" }, 1142, 124, 102, 35, cyan)
    row({ "tone", "mix" }, 1448, 124, 102, 35, white)
  end)
end

local view = { name = "BBD", line = "BUCKET BRIGADE DELAY LINE", seed = 3, style = "split", c = hot, lcd = "rose", picture = buckets,
  chain = function() return param.text("time") end,
  groups = { { { "CHIP", hot, { { "time" }, { "stages", keys = true, u = 3 }, { "feedback" }, { "age" }, { "drive" } } },
    { "LFO", cyan, { { "rate" }, { "depth" }, { "spread" } } }, { "OUT", white, { { "tone" }, { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
