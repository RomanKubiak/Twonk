-- BBE 362's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view, after the unit's front
-- (scripture/brain/cells/bbe362.md). FUNCTION out bypasses it, POWER takes its rails down.

local lime = green
local function works() return at("function") == 1 and at("power") == 1 end
-- the ends of the unit's plate, bars thick outside and thin inside, one side a channel, lit with its highs;
-- between them the clip lamps and what LO CONTOUR and PROCESS lift
local function bars(x, y, w, h)
  frameOf(x, y, w, h, blue)
  local big = w > 800
  local rows, n = big and 12 or 9, big and 16 or 9
  local wide, each = w * 0.30, (h - 16) / rows
  local lift = works() and param.get("process") or 0
  for side = 0, 1 do
    local high = min(1, meter.get(side == 0 and "high.a" or "high.b")) * lift
    draw.keep("bars" .. side .. ":" .. w .. ":" .. floor(high * 12), function()
      for i = 0, rows - 1 do
        local long = wide * (i < rows * 0.4 and 1 or i < rows * 0.6 and 0.92 or 0.84)
        for k = 0, n - 1 do
          local u = k / n
          local thick = each * (0.82 - 0.66 * u)
          local bx = side == 0 and x + 8 + long * u or x + w - 8 - long * (u + 1 / n)
          local burn = max(0, min(1, high * 1.6 - u * 0.9))
          rect(bx, y + 8 + i * each + (each - thick) / 2, long / n - 2, thick, { colour = tint(burn > 0.5 and cyan or blue, 0.45 + 0.55 * burn), fill = true })
        end
      end
    end)
  end
  local mx, mw = x + 8 + wide + 14, w - 2 * wide - 44
  local lo, hi = works() and param.get("lo") or 0, lift
  local p = {}
  for i = 0, 60 do
    local t = i / 60
    p[#p + 1] = mx + mw * t
    p[#p + 1] = y + h * 0.66 - h * 0.42 * (lo / (1 + math.exp((t - 0.24) * 26)) + hi / (1 + math.exp((0.72 - t) * 26)))
  end
  path(p, works() and lime or grey, big and 5 or 3.5, 8, y + h * 0.66, tint(lime, 0.16))
  for i, side in ipairs({ "a", "b" }) do
    local on = min(1, meter.get("clip." .. side))
    local cx = i == 1 and mx or mx + mw - 20
    rect(cx, y + h - 32, 20, 20, { colour = tint(red, 0.18 + 0.82 * on), fill = true, glow = 14 * on })
    write((big and "CLIP " or "") .. side:upper(), i == 1 and cx + 28 or cx - 88, y + h - 22, 80, 2, grey, i == 1 and -1 or 1)
  end
end

function onRack(w, h)
  front(w, h, cyan, "pins", function()
    camo(163, 0, 130, 380, 120, "#2456c9", 1)
    logo("BBE", 24, 42, 160, 74, "ghost", hot, cyan)
    logo("362", 208, 42, 140, 74, "ghost", cyan, hot)
    tag("SONIC MAXIMIZER", 26, 134, 260, 16, white)
    bars(398, 44, 480, 168)
    kn("lo", 984, 134, 52, green)
    kn("process", 1142, 134, 52, cyan)
    row({ "input", "output" }, 1290, 134, 106, 34, white)
    flip("function", 1482, 58, 130, 48, red, "FUNCTION", { "BYPASS", "PROCESS" })
    flip("power", 1482, 146, 130, 48, orange, "POWER")
  end)
end

local view = { name = "BBE 362", line = "SONIC MAXIMIZER", seed = 163, style = "ghost", c = hot, c2 = cyan, cam = "#2456c9", lcd = "ice", picture = bars,
  chain = function() return at("power") == 0 and "OFF" or works() and "PROCESS" or "BYPASS" end,
  groups = { { { "PROCESS", cyan, { { "lo" }, { "process" }, { "function", keys = { "BYPASS", "PROCESS" }, u = 2 }, { "power", keys = true, u = 1.6 } } },
    { "INSERT", white, { { "input" }, { "output" } } } } } }
function onDraw(w, h) full(w, h, view) end
