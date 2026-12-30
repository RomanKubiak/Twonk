-- FCOMP's panel, on the rack kit (src/CELLS/runtime/rack.lua) and the table of its models (models.lua, written by
-- tables.cpp): its strip and its full view. A model's values have the names, steps and places its hardware has: what it
-- does not have is not shown, what its circuit fixes is told and cannot be turned.

local WALL = { cyan, green, hot, yellow, orange, violet, cyan, red, green, hot, yellow, violet, orange, green }
local function model() return MODELS[at("mode") + 1] end
local function shade() return WALL[at("mode") + 1] end
-- what the model says of a value now: nil where it has none
local function specOf(id)
  local p = model().p[id]
  if p and p.by then
    local by, words = model().p[p.by], param.text(p.by)
    for i, step in ipairs(by and by.s or {}) do if step[3] == words then return p.at[i] or p end end
  end
  return p
end
local function nameOf(id)
  local p = model().p[id]
  local q = specOf(id)
  return q and q.n or p and p.n or infoOf(id).label
end
-- two quick taps give what the model starts with
local letGoPlain = letGo
letGo = function(id)
  local p = model().p[id] and specOf(id)
  if p and p.d then param.set(id, p.d) else letGoPlain(id) end
end
touchedLine = function(idle)
  if not touched then return idle end
  local info = infoOf(touched)
  return nameOf(touched) .. " " .. param.text(touched) .. (info.controller and "  CC " .. info.controller or "")
end
-- another model, with its own start for everything it has
local function change(k)
  param.set("mode", k - 1)
  for _, id in ipairs({ "tmode", "voice", "det", "stmode", "automu", "ratio", "knee", "thr", "range", "atk", "rel", "hold", "look", "drive", "makeup", "mix", "schpf", "sce", "link", "s2thr", "s2atk", "s2rel" }) do
    local p = MODELS[k].p[id]
    param.set(id, p and p.d or infoOf(id).default)
  end
  touched = "mode"
end

local curve, heard = {}, {}
local COLUMNS = 160
local function put(v, lo, hi) return max(0, min(1, (v - lo) / (hi - lo))) end
-- what comes out over what goes in, and where the sound is on it
local function transfer(x, y, w, h, c)
  frameOf(x, y, w, h, c)
  local t = trace.get(1, curve)
  if not t or #t < 122 then return end
  local function px_(v) return x + w * put(v, -54, 6) end
  local function py_(v) return y + h - h * put(v, -54, 6) end
  line(x, y + h, x + w, y, tint(white, 0.18), 1.5)
  if t[122] > -54 and t[122] < 6 then line(px_(t[122]), y, px_(t[122]), y + h, tint(yellow, 0.55), 1.5) end
  local points = {}
  for i = 1, 121, w < 220 and 3 or 2 do points[#points + 1] = px_(-54.5 + i * 0.5) points[#points + 1] = py_(t[i]) end
  path(points, c, 3, 7, y + h, tint(c, 0.16))
  local v = meter.get("x")
  if v > -54 and level("in") > 0 then
    local i = max(1, min(121, floor((v + 54) * 2 + 1.5)))
    local cx, cy = px_(v), py_(t[i])
    rect(cx - 6, cy - 6, 12, 12, { colour = white, fill = true, glow = 12 })
  end
end
-- the last seconds: in behind, out before it, what was taken away hanging from the top
local function past(x, y, w, h, c)
  frameOf(x, y, w, h, c)
  for i = 1, 2 do line(x, y + h * i / 3, x + w, y + h * i / 3, tint(white, 0.12), 1) end
  local t = trace.get(2, heard)
  if not t or #t < 3 * COLUMNS then return end
  local each = w / COLUMNS
  for k = 1, COLUMNS do
    local a, b = h * put(t[k], -48, 6), h * put(t[COLUMNS + k], -48, 6)
    if a > 1 then rect(x + (k - 1) * each, y + h - a, each + 0.3, a, { colour = tint(grey, 0.34), fill = true }) end
    if b > 1 then rect(x + (k - 1) * each, y + h - b, each + 0.3, b, { colour = tint(c, 0.42), fill = true }) end
  end
  local points = {}
  for k = 1, COLUMNS do points[#points + 1] = x + (k - 0.5) * each points[#points + 1] = y + h * put(t[2 * COLUMNS + k], 0, 30) + 2 end
  path(points, hot, 3, 8, y, tint(hot, 0.22))
end
-- the needle: decibels taken away
local needle = 0
local function dial_(x, y, w, h, c)
  frameOf(x, y, w, h, c)
  local v = meter.get("reduction")
  needle = needle + (v - needle) * (v > needle and 0.6 or 0.25)
  local cx, cy, r = x + w / 2, y + h * 1.02, min(h * 0.80, w * 0.56)
  local function where(d) return rad(48 - 96 * min(1, (d / 24) ^ 0.72)) end
  for _, d in ipairs({ 0, 1, 2, 3, 5, 7, 10, 15, 20 }) do
    local a = where(d)
    line(cx + sin(a) * r * 0.90, cy - cos(a) * r * 0.90, cx + sin(a) * r, cy - cos(a) * r, d >= 10 and red or c, 3)
    if d ~= 1 and d ~= 2 then write(tostring(d), cx + sin(a) * r * 1.12 - 20, cy - cos(a) * r * 1.12, 40, 2, white, 0) end
  end
  local a = where(needle)
  line(cx + sin(a) * r * 0.30, cy - cos(a) * r * 0.30, cx + sin(a) * r * 0.97, cy - cos(a) * r * 0.97, white, 4, 10)
  write(string.format("%.1f DB", needle), x + 10, y + h - 16, w - 20, 2.5, needle > 0.1 and hot or grey, 0, 4)
end

-- a value with a few steps as buttons under its name; what is lit is what the model reads it as
local function steps(id, p, x, y, w, c)
  local n, words = #p.s, param.text(id)
  local across = n <= 3 and 1 or n <= 6 and 2 or 3
  local bw, bh = w / across, 102 / math.ceil(n / across)
  say(nameOf(id), x - 10, y - 21, w + 20, 14, white)
  for i, step in ipairs(p.s) do
    local bx, by, lit = x + (i - 1) % across * bw, y + (i - 1) // across * bh, step[3] == words
    if tap(bx, by, bw, bh) then param.set(id, step[1]) touched = id end
    rect(bx + 2, by + 2, bw - 4, bh - 4, { colour = lit and tint(c, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 7 or 0 })
    rect(bx + 2, by + 2, bw - 4, bh - 4, { colour = lit and white or "#55505f", thick = 1.5, round = 3 * s })
    if #step[2] * 12 > (bw - 6) * s then say(step[2], bx + 2, by + bh / 2 - 8, bw - 4, 12, lit and coal or white)
    else write(step[2], bx + 3, by + bh / 2, bw - 6, 2, lit and coal or white, 0) end
  end
end
local function told(id, x, y, w)              -- fixed in the circuit, or following another
  say(nameOf(id), x - 10, y - 21, w + 20, 14, grey)
  rect(x + 2, y + 30, w - 4, 40, { colour = "#0c0a10", fill = true, round = 3 * s })
  rect(x + 2, y + 30, w - 4, 40, { colour = "#3a3742", thick = 1.5, round = 3 * s })
  local words = param.text(id):gsub("[()]", "")
  if #words * 12 > (w - 10) * s then say(words, x + 4, y + 42, w - 8, 12, grey) else write(words, x + 5, y + 50, w - 10, 2, grey, 0) end
end
local function item(id, c)
  local p = specOf(id)
  if not p then return nil end
  if p.fixed then return { id, u = 0.85, draw = function(x, y, w) told(id, x, y, w) end } end
  if p.s and #p.s <= 8 then return { id, u = #p.s <= 3 and 0.8 or #p.s <= 6 and 1.15 or 1.5, draw = function(x, y, w) steps(id, p, x, y, w, c) end } end
  return { id, name = nameOf(id) }
end
local function of(ids, c, more)
  local out = {}
  for _, id in ipairs(ids) do out[#out + 1] = item(id, c) end
  for _, it in ipairs(more or {}) do out[#out + 1] = it end
  return out
end
local function switches(list, c)              -- the insert's own switches, one over the other
  return { list[1][1], u = 0.95, draw = function(x, y, w)
    for i, o in ipairs(list) do
      local by, bh = y - 20 + (i - 1) * 63, 58
      local on = at(o[1]) == 1
      if tap(x, by, w, bh) then param.set(o[1], on and 0 or 1) touched = o[1] end
      rect(x + 2, by + 2, w - 4, bh - 4, { colour = on and tint(c, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = on and 8 or 0 })
      rect(x + 2, by + 2, w - 4, bh - 4, { colour = on and white or "#55505f", thick = 1.5, round = 3 * s })
      say(o[2], x + 4, by + bh / 2 - 9, w - 8, 14, on and coal or white)
    end
  end }
end

-- the strip: the model between two arrows, the curve, the values most reached for
function onRack(w, h)
  front(w, h, shade(), "pins", function()
    local c = shade()
    camo(201, 0, 0, 420, 250, "#7a1f4f", 1, 0.46)
    logo("FCOMP", 24, 40, 260, 80, "split", c, cyan)
    tag("FOURTEEN COMPRESSORS", 26, 130, 260, 14, white)
    if tap(26, 172, 270, 46) then change((at("mode") + (over(26, 172, 135, 46) and -1 or 1)) % #MODELS + 1) end
    rect(26, 172, 270, 46, { colour = "#1d1a24", fill = true, round = 3 * s })
    rect(26, 172, 270, 46, { colour = c, thick = 2, round = 3 * s, glow = 5 })
    write("<", 32, 195, 20, 3, c, 0) write(">", 270, 195, 20, 3, c, 0)
    write(model().name, 56, 195, 210, 3, white, 0, 5)
    transfer(336, 40, 172, 172, c)
    past(536, 40, 250, 172, c)
    local x, list = 870, {}
    for _, id in ipairs({ "thr", "ratio", "atk", "rel", "drive", "makeup", "mix" }) do
      local p = specOf(id)
      if p and not p.fixed and #list < 6 then list[#list + 1] = id end
    end
    local each = min(150, 760 / #list)
    for i, id in ipairs(list) do kn(id, x + (i - 1) * each, 126, i < 3 and 42 or 36, i < 3 and c or i > #list - 2 and white or yellow, nameOf(id)) end
  end)
end

local view = { name = "FCOMP", line = "FOURTEEN COMPRESSORS", seed = 201, style = "split", c = cyan, c2 = hot, cam = "#7a1f4f", lcd = "rose",
  chain = function() return model().name end,
  picture = function(x, y, w, h)
    local c = shade()
    local bw, bh = 148, h / 7
    for i, m in ipairs(MODELS) do
      local bx, by, lit = x + (i - 1) // 7 * bw, y + (i - 1) % 7 * bh, at("mode") == i - 1
      if tap(bx, by, bw, bh) then change(i) end
      rect(bx + 2, by + 2, bw - 5, bh - 4, { colour = lit and tint(WALL[i], 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 9 or 0 })
      rect(bx + 2, by + 2, bw - 5, bh - 4, { colour = lit and white or tint(WALL[i], 0.55), thick = 1.5, round = 3 * s })
      say(m.name, bx + 4, by + bh / 2 - 9, bw - 9, 14, lit and coal or white)
    end
    local top, tall = y + 24, h - 24
    tag(model().line, x + 2 * bw + 26, y - 6, 900, 14, c)
    transfer(x + 2 * bw + 26, top + 4, tall * 1.15, tall - 8, c)
    local from = x + 2 * bw + 26 + tall * 1.15 + 26
    past(from, top + 4, x + w - 330 - from, tall - 8, c)
    dial_(x + w - 306, y + 4, 300, h - 8, c)
  end,
  groups = function()
    local c = shade()
    local one = { { "COMPRESS", c, of({ "thr", "ratio", "knee", "range" }, c) }, { "TIME", yellow, of({ "atk", "rel", "tmode", "hold", "look" }, yellow) } }
    if model().p.s2thr then one[3] = { "LIMITER", red, of({ "s2thr", "s2atk", "s2rel" }, red) } end
    local colour = of({ "voice", "drive" }, orange)
    local two = { { "DETECTOR", green, of({ "det", "schpf", "sce", "link", "stmode" }, green, { switches({ { "sidechain", "EXT KEY" }, { "listen", "LISTEN" } }, green) }) } }
    if #colour > 0 then two[2] = { "COLOUR", orange, colour } end
    two[#two + 1] = { "OUT", hot, of({ "makeup", "automu", "mix" }, hot, { { "output" }, switches({ { "delta", "DELTA" } }, hot) }) }
    table.insert(two[#two][3], { "quality", u = 0.8, draw = function(x, y, w)
      say("QUALITY", x - 10, y - 21, w + 20, 14, white)
      for i, t in ipairs({ "ECO", "STD", "HQ" }) do
        local lit, by = at("quality") == i - 1, y + (i - 1) * 34
        if tap(x, by, w, 34) then param.set("quality", i - 1) touched = "quality" end
        rect(x + 2, by + 2, w - 4, 30, { colour = lit and tint(hot, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 7 or 0 })
        rect(x + 2, by + 2, w - 4, 30, { colour = lit and white or "#55505f", thick = 1.5, round = 3 * s })
        write(t, x + 3, by + 17, w - 6, 2, lit and coal or white, 0)
      end
    end })
    return { one, two }
  end }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  view.c = shade()
  full(w, h, view)
end
