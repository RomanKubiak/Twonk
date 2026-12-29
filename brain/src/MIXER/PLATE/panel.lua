-- REVERB's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

-- the plate's tail: after PREDELAY the reflections, SIZE apart, falling as DECAY has it and losing their top
-- with DAMP; MOD sways them; it lights with what goes in
local function tail(x, y, w, h)
  frameOf(x, y, w, h, cyan)
  local big = w > 800
  local n = big and 90 or 44
  local each, foot = (w - 16) / n, y + h - (big and 30 or 22)
  local gap = param.get("predelay") * n * 0.22
  local decay, damp, size, sway = param.get("decay"), param.get("damp"), param.get("size"), param.get("mod")
  local loud = 0.45 + 0.55 * level("in")
  local far = 3 + decay ^ 2 * n * 0.9
  for i = 0, n - 1 do
    local bx, t = x + 8 + i * each, i - gap
    if i == 0 then rect(bx, foot - (h - 60) * loud, each - 3, (h - 60) * loud, { colour = white, fill = true, glow = 8 })
    elseif t > 0 then
      local v = math.exp(-t / far) * (0.55 + 0.45 * share(floor(i / (0.6 + size * 1.6)) + 3)) * (1 - 0.25 * sway * (0.5 + 0.5 * sin(frame * 0.05 + i * 0.4)))
      local tall = max(2, (h - 60) * 0.85 * v * loud)
      local dull = min(1, damp * t / n * 2.5)
      rect(bx, foot - tall, each - 3, tall, { colour = tint(cyan, 0.95 - 0.35 * dull), fill = true, glow = i % 5 == 0 and 5 or 0 })
      rect(bx, foot - tall, each - 3, tall * dull, { colour = tint(violet, 0.9), fill = true })
      rect(bx, foot + 4, each - 3, tall * 0.12, { colour = tint(cyan, 0.3), fill = true })
    end
  end
  write(param.text("decay"), x + w - 170, y + 16, 160, big and 4 or 2.5, white, 1)
  write("DRY", x + 10, y + h - 9, 60, 2, grey, -1)
end

function onRack(w, h)
  front(w, h, cyan, "foot", function()
    camo(149, 0, 0, 430, 226, "#1a86a8", 1, 0.44)
    logo("REVERB", 24, 38, 330, 84, "ghost", hot, cyan)
    tag("DATTORRO PLATE", 26, 142, 230, 15, white)
    tail(392, 34, 400, 172)
    kn("predelay", 876, 124, 35, white)
    row({ "decay", "damp", "size", "mod" }, 1006, 124, 112, 38, cyan)
    kn("mix", 1500, 126, 48, hot)
  end)
end

local view = { name = "REVERB", line = "DATTORRO PLATE", seed = 149, style = "ghost", c = hot, c2 = cyan, cam = "#1a86a8", lcd = "ice", picture = tail,
  chain = function() return "DECAY " .. param.text("decay") end,
  groups = { { { "IN", white, { { "predelay" } } }, { "TANK", cyan, { { "decay" }, { "damp" }, { "size" }, { "mod" } } }, { "OUT", hot, { { "mix" } } } } } }
function onDraw(w, h) full(w, h, view) end
