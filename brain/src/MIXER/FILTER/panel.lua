-- FILTER's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. Only what the chosen
-- MODEL uses is there (scripture/brain/cells/filter.md): the LADDER has its six MODEs; the POLIVOKS its OUTPUT,
-- and LP > BP while that is MIX; the SVF its SVF MODE; the SALLEN-KEY and the TB-303 are low passes only.

local LADDER, POLIVOKS, SALLEN, SVF, ACID = 0, 1, 2, 3, 4
local models = { "LADDER", "POLIVOKS", "SALLEN-KEY", "SVF", "TB-303" }
-- the choice that goes with the model, or nil; and what it is called when the display is small
local function modeOf()
  local m = at("model")
  return m == LADDER and "mode" or m == POLIVOKS and "polimode" or m == SVF and "svfmode" or nil
end
local function shapeName() local id = modeOf() return id and param.text(id) or "LP" end

-- the response, a sketch: which side falls and how steeply, and the peak at the cutoff
local LOW, HIGH, BAND, NOTCH = 0, 1, 2, 3
local function shape()
  local m = at("model")
  if m == LADDER then local v = at("mode") return v // 2, v % 2 == 0 and 12 or 24 end
  if m == POLIVOKS then return at("polimode") == 1 and BAND or LOW, 12, at("polimode") == 2 and param.get("blend") or 0 end
  if m == SVF then return ({ LOW, HIGH, BAND, NOTCH, BAND })[at("svfmode") + 1], 12 end
  return LOW, m == ACID and 18 or 12
end
local function response(x, y, w, h)
  frameOf(x, y, w, h, cyan)
  local cut, res = param.get("cutoff"), param.get("reso")
  local kind, slope, blend = shape()
  local p, n = {}, 72
  for i = 0, n do
    local f = i / n
    local d = (f - cut) * 10
    local db
    if kind == LOW then db = -max(0, d) * slope - max(0, -d) * 6 * (blend or 0)
    elseif kind == HIGH then db = -max(0, -d) * slope
    elseif kind == BAND then db = -abs(d) * slope * 0.5
    else db = -30 * math.exp(-d * d * 6) end
    if kind ~= NOTCH then db = db + res * 20 * math.exp(-d * d * 3) end
    p[#p + 1] = x + 4 + (w - 8) * f
    p[#p + 1] = max(y + 4, min(y + h - 4, y + h * 0.36 - db * h * 0.0105))
  end
  path(p, hot, w > 800 and 5 or 4, 7, y + h - 4, tint(hot, 0.18))
  local cx = x + 4 + (w - 8) * cut
  for k = 0, 9 do rect(cx - 1, y + k * h / 10, 2, h / 20, { colour = tint(white, 0.5), fill = true }) end
  local dot = w > 800 and 5 or 3
  write(param.text("cutoff"), x + w - 230, y + 18, 220, dot, white, 1)
  write(shapeName(), x + 10, y + 18, 150, dot, cyan, -1)
end

function onRack(w, h)
  front(w, h, cyan, "none", function()
    camo(11, 0, 0, 420, 124, hot, 1)
    logo("FILTER", 24, 24, 330, 74, "split", hot)
    tag("FIVE CIRCUITS, ONE CUTOFF", 26, 104, 320, 14, white)
    stairs(models, function(i) return at("model") == i - 1 end, 40, 226, 62, 22, hot)
    response(424, 34, 340, 180)
    kn("cutoff", 866, 130, 56, hot)
    row({ "reso", "drive", "feedback" }, 1000, 128, 104, 36, { hot, red, red })
    kn("mix", 1318, 128, 36, white)
    local id = modeOf()
    if id then
      keys(id, 1394, 46, 76, 46, cyan, nil, "MODE", 3)
      if id == "polimode" and at(id) == 2 then kn("blend", 1508, 130, 18, cyan) end
    else write("LOW PASS ONLY", 1394, 90, 228, 2, grey, 0) end
    picks("model", 1396, 180, 224, 44, hot)
  end)
end

local view = { name = "FILTER", line = "FIVE CIRCUITS, ONE CUTOFF", seed = 11, style = "split", c = hot, lcd = "ice", picture = response,
  chain = function() return models[at("model") + 1] end,
  groups = function()
    local id = modeOf()
    local own = { { "cutoff" }, { "reso" }, { "model", keys = { "LADDER", "POLIVOKS", "SALLEN", "SVF", "TB-303" }, u = 4 } }
    if id then own[#own + 1] = { id, keys = true, u = id == "polimode" and 1.8 or 3.2, name = "MODE" } end
    if id == "polimode" then own[#own + 1] = { "blend", idle = at(id) ~= 2 } end
    return { { { "FILTER", hot, own }, { "DRIVE", red, { { "drive" }, { "feedback" } } }, { "OUT", white, { { "mix" } } } } }
  end }
function onDraw(w, h) full(w, h, view) end
