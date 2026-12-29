-- SPRING's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

-- the tank: three springs, shivering with what is in them, their turns closer the longer they are
local function tank(x, y, w, h)
  frameOf(x, y, w, h, green)
  local big = w > 800
  local long, moved = param.get("length"), 0.15 + param.get("chaos") + 2 * level("out") + (at("shake") == 1 and 3 or 0)
  for k = 0, 2 do
    local p, n = {}, big and 420 or 190
    local cy, r = y + h * (0.22 + 0.28 * k), h * (big and 0.10 or 0.085)
    local turns = (big and 44 or 20) * (0.7 + 0.6 * long) + k * 3
    for i = 0, n do
      local t = i / n
      local a = t * turns * 2 * math.pi
      p[#p + 1] = x + 26 + (w - 52) * t + cos(a) * r * 0.5
      p[#p + 1] = cy + sin(a) * r + sin(t * 9 - frame * 0.22 + k) * r * 0.45 * sin(t * math.pi) * min(1.3, moved)
    end
    path(p, ({ hot, green, cyan })[k + 1], big and 3 or 2, 4)
    for _, bx in ipairs({ x + 8, x + w - 22 }) do rect(bx, cy - r * 0.8, 14, r * 1.6, { colour = "#77747f", fill = true }) end
  end
end

function onRack(w, h)
  front(w, h, green, "pins", function()
    camo(21, 0, 120, 360, 130, "#1fae54", 1)
    logo("SPRING", 24, 40, 300, 70, "ghost", hot, green)
    tag("THREE SPRINGS IN A STEEL TANK", 26, 118, 310, 14, white)
    pad("shake", 26, 152, 170, 66, hot, "KNOCK")
    tank(352, 46, 250, 168)
    row({ "drive", "predelay" }, 662, 130, 90, 30, orange)
    row({ "length", "decay", "damp", "shape", "scatter", "chaos" }, 842, 130, 90, 30, green)
    row({ "tone", "width", "mix" }, 1390, 130, 90, 30, white)
  end)
end

local view = { name = "SPRING", line = "THREE SPRINGS IN A STEEL TANK", seed = 21, style = "ghost", c = hot, c2 = green, lcd = "green", picture = tank,
  chain = function() return param.text("decay") end,
  groups = { { { "IN", orange, { { "drive" }, { "predelay" }, { "shake", pad = "KNOCK", u = 1.3 } } },
    { "SPRINGS", green, { { "length" }, { "decay" }, { "damp" }, { "shape" }, { "scatter" }, { "chaos" } } },
    { "OUT", white, { { "tone" }, { "width" }, { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
