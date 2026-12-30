-- The rack strips' kit, over neon.lua: an insert's small view, a strip of a rack unit's front after ART's
-- effects of the nineties - black and brushed, torn pink camouflage, slanted names cut in stripes, lit
-- displays - with GLITCH's tears. A cell built with twonk_cell(... RACK) finds both kits in front of its
-- panel.lua, where onRack(w, h) draws the strip (front) and onDraw(w, h) the full view (full, for one laid
-- out by its groups). Both draw in units of their own: a strip RW by RH, a full view RW by FH.

local RW, RH, FH = 1734, 250, 762
local grey, coal, hot = "#8d8a99", "#0b0a0f", "#ff3d9a"
-- the displays: the light behind, the characters
local LCDS = { green = { "#9be04a", "#12300a" }, amber = { "#ffa62b", "#331800" }, ice = { "#7fd4ff", "#04243a" },
  rose = { "#ff7ac0", "#3a0520" }, dark = { "#14060d", "#ff3d9a" }, void = { "#04110f", "#36f5c0" } }

-- What stands still, or has few ways to stand, is drawn through draw.keep: told once, drawn again without the Lua.

-- words in the core's own letters, size high, in x..x+w
local function say(t, x, y, w, size, c, align)
  draw.text(t, ox + x * s, oy + y * s, { w = w * s, h = size * 1.3 * s, size = size * s, colour = c or white, align = align or "center" })
end
local function tag(t, x, y, w, size, c)       -- a caption, on black wherever the camouflage runs under it
  local wide = #t * size * 0.70 + 12
  rect(x - 6, y - 3, wide, size * 1.3 + 6, { colour = coal, fill = true })
  say(t, x, y, w, size, c, "left")
end
local function noise(x, y, k)
  local function n(i, j) return share(i * 157.31 + j * 311.7 + k * 74.7) end
  local i, j = floor(x), floor(y)
  local a, b = x - i, y - j
  a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b)
  return (n(i, j) * (1 - a) + n(i + 1, j) * a) * (1 - b) + (n(i, j + 1) * (1 - a) + n(i + 1, j + 1) * a) * b
end
-- torn camouflage in x..x+w, thinning to the right (or the left: dir -1); kept once made
local camos = {}
local function camo(k, x, y, w, h, c1, dir, dense)
  local key = k .. ":" .. w .. ":" .. h
  local runs = camos[key]
  if not runs then
    runs = {}
    local cw, ch = 7, 7
    for r = 0, floor(h / ch) - 1 do
      local tear = share(r * 3.7 + k) > 0.80 and floor((share(r * 9.1 + k) - 0.5) * 12) or 0
      local from, was = 0, 0
      local cols = floor(w / cw)
      for c = 0, cols do
        local t = dir == -1 and 1 - c / cols or c / cols
        local cc = c + tear
        local a, b = noise(cc * 0.085 + r * 0.05, r * 0.21, k), noise(cc * 0.10 - r * 0.06, r * 0.26, k + 9)
        local edge = (dense or 0.42) + 0.42 * t ^ 1.6
        local v = c == cols and 0 or a > edge and 1 or b > edge + 0.03 and 2 or a > edge - 0.07 and 3 or 0
        if v ~= was then
          if was > 0 then runs[#runs + 1] = { x = from * cw, y = r * ch, w = (c - from) * cw, h = ch, v = was } end
          from, was = c, v
        end
      end
    end
    camos[key] = runs
  end
  local cols = { c1, "#5d5a68", "#2a2733" }
  draw.keep("camo" .. key .. ":" .. x .. ":" .. y .. c1, function()
    for _, q in ipairs(runs) do rect(x + q.x, y + q.y, q.w, q.h + 0.5, { colour = cols[q.v], fill = true }) end
  end)
end
-- the name in tall slanted letters cut in stripes; styles: "stripe", "solid", "ghost", "split"
local function drawLogo(text, x, y, w, h, style, c, c2, jolt)
  local n = #text
  local dot = min(h * 0.17, w / (6 * n + 1))
  local cuts, rh = 3, h / 5
  local function pass(dx, dy, colour, thin)
    for i = 1, n do
      local glyph = font[text:sub(i, i)]
      for r = 0, 4 do
        local bits = glyph and tonumber(glyph:sub(r * 2 + 1, r * 2 + 2), 16) or 0
        local b = 4
        while b >= 0 do
          if (bits >> b) & 1 == 1 then
            local e = b
            while e >= 0 and (bits >> e) & 1 == 1 do e = e - 1 end
            for q = 0, cuts - 1 do
              local row = r * cuts + q
              local t = row / (5 * cuts)
              local slip = abs(row - jolt) < 2 and dot * 1.4 or (row == 4 + n % 3 or row == 11) and (share(row * 2.1 + n) > 0.5 and 1 or -1) * dot * 0.55 or 0
              local fill = thin and (1 - 0.62 * t) or 1.02
              rect(x + dx + slip + (i - 1) * 6 * dot + (4 - b) * dot + (1 - t) * h * 0.22, y + dy + row * rh / cuts, (b - e) * dot + 0.6, rh / cuts * fill,
                { colour = type(colour) == "function" and colour(t) or colour, fill = true })
            end
            b = e
          end
          b = b - 1
        end
      end
    end
  end
  c, c2 = c or hot, c2 or cyan
  local g = max(3, dot * 0.55)       -- black round the letters, so that they stand off whatever is behind
  for i = 1, n do
    local glyph = font[text:sub(i, i)]
    for r = 0, 4 do
      local bits = glyph and tonumber(glyph:sub(r * 2 + 1, r * 2 + 2), 16) or 0
      local b = 4
      while b >= 0 do
        if (bits >> b) & 1 == 1 then
          local e = b
          while e >= 0 and (bits >> e) & 1 == 1 do e = e - 1 end
          rect(x + (i - 1) * 6 * dot + (4 - b) * dot + (1 - (r + 0.5) / 5) * h * 0.22 - g, y + r * rh - g, (b - e) * dot + 2 * g, rh + 2 * g, { colour = coal, fill = true })
          b = e
        end
        b = b - 1
      end
    end
  end
  if style == "ghost" then pass(-5, 0, tint(c2, 0.75)) pass(5, 2, tint(c, 0.95)) pass(0, 0, white)
  elseif style == "stripe" then pass(4, 4, "#000000") pass(0, 0, c, true)
  elseif style == "split" then pass(4, 4, "#000000") pass(0, 0, function(t) return t < 0.52 and white or c end)
  else pass(5, 5, "#000000") pass(2, 1, white) pass(0, 0, c) end
end
local function logo(text, x, y, w, h, style, c, c2)
  local jolt = share(floor(frame / 5) + #text) > 0.985 and floor(share(frame // 5 + 3) * 15) or -9   -- now and then it tears further
  draw.keep("logo" .. text .. x .. ":" .. y .. style .. (c or "") .. jolt, function() drawLogo(text, x, y, w, h, style, c, c2, jolt) end)
end
local function screw(x, y) 
  rect(x - 15, y - 8, 30, 16, { colour = "#000000", fill = true, round = 8 * s })
  draw.circle(ox + x * s, oy + y * s, 7 * s, { colour = "#77747f", fill = true })
  line(x - 4, y - 3, x + 4, y + 3, "#1c1a20", 2)
end
-- the brushed plate; style: "pins" thin lines along the top, "foot" along the foot, "slash" slanted ones there
local function plate(h, c, style) draw.keep("plate", function()
  draw.rect(0, 0, ox * 2 + RW * s, oy * 2 + h * s, { colour = coal, fill = true })
  for y = 3, h, 6 do rect(0, y, RW, 1, { colour = tint("#ffffff", 0.03 + 0.03 * share(y)), fill = true }) end
  rect(0, 0, RW, 2, { colour = "#4a4652", fill = true })
  rect(0, h - 3, RW, 3, { colour = "#000000", fill = true })
  if style == "pins" then for i = 0, 5 do rect(330, 8 + i * 4, RW - 380, 1.6, { colour = i % 3 == 0 and c or "#5d5a68", fill = true }) end
  elseif style == "foot" then for i = 0, 3 do rect(20, h - 22 + i * 4, RW - 70, 1.6, { colour = i == 0 and c or "#5d5a68", fill = true }) end
  elseif style == "slash" then for i = 0, 44 do line(RW - 720 + i * 14, h - 5, RW - 706 + i * 14, h - 23, tint(i % 3 == 0 and c or "#5d5a68", 0.25 + 0.75 * i / 44), 3) end end
  screw(RW - 22, 22) screw(RW - 22, h - 24)
end) end
-- a lit display of two (or more) lines of dotted characters
local function lcd(x, y, w, h, look, lines, dot) draw.keep("lcd" .. x .. ":" .. y .. look .. table.concat(lines, "\n"), function()
  local k = LCDS[look]
  rect(x - 7, y - 7, w + 14, h + 14, { colour = "#000000", fill = true, round = 3 })
  rect(x - 7, y - 7, w + 14, h + 14, { colour = "#3a3742", thick = 2, round = 3 })
  rect(x, y, w, h, { colour = k[1], fill = true, glow = 9 })
  local each = h / #lines
  for i, t in ipairs(lines) do write(t, x + 10, y + each * (i - 0.5), w - 20, dot or 3, k[2], -1) end
  for yy = y, y + h - 2, 5 do rect(x, yy, w, 1, { colour = "#00000022", fill = true }) end
end) end
local function touchedLine(idle)
  if not touched then return idle end
  local info = infoOf(touched)
  return info.label .. " " .. param.text(touched) .. (info.controller and "  CC " .. info.controller or "")
end
local SEG = { ["0"] = 63, ["1"] = 6, ["2"] = 91, ["3"] = 79, ["4"] = 102, ["5"] = 109, ["6"] = 125, ["7"] = 7, ["8"] = 127, ["9"] = 111, ["-"] = 64, [" "] = 0 }
local function segments(text, x, y, h, c) draw.keep("seg" .. x .. ":" .. y .. text, function()
  local w, t = h * 0.52, h * 0.11
  rect(x - 10, y - 9, #text * (w + h * 0.2) + 14, h + 18, { colour = "#1a0207", fill = true, round = 3 })
  rect(x - 10, y - 9, #text * (w + h * 0.2) + 14, h + 18, { colour = "#3a3742", thick = 2, round = 3 })
  for i = 1, #text do
    local bits, at = SEG[text:sub(i, i)] or 0, x + (i - 1) * (w + h * 0.2)
    local g = { { t, 0, w - 2 * t, t }, { w - t, t, t, h / 2 - t }, { w - t, h / 2, t, h / 2 - t }, { t, h - t, w - 2 * t, t }, { 0, h / 2, t, h / 2 - t }, { 0, t, t, h / 2 - t }, { t, h / 2 - t / 2, w - 2 * t, t } }
    for k = 0, 6 do
      local on = (bits >> k) & 1 == 1
      rect(at + g[k + 1][1], y + g[k + 1][2], g[k + 1][3], g[k + 1][4], { colour = on and c or tint(c, 0.10), fill = true, glow = on and 5 or 0 })
    end
  end
end) end
-- a black knob with a white cap line and a ring of lamps; its name over it, its value under it. Dragged up
-- or right; two quick taps give the default back. `room`: how wide the value may be in square letters
local function kn(id, x, y, r, c, name, idle, room)
  seize(id, x - r * 1.35, y - r * 1.6, r * 2.7, r * 3.3)
  local mine = held(id)
  if mine then local dx, dy = dragged(); if dx then place(id, grab.value + (dx - dy) / 320) end end
  if idle then c = grey end   -- what does nothing as the rest is set
  local t = shareOf(id)
  local info = infoOf(id)
  local zero = info.min < 0 and -info.min / (info.max - info.min) or 0
  local n, dot = r > 44 and 24 or 16, max(3, r * 0.115)
  local from, upto = math.ceil((min(zero, t) - 1e-4) * n), floor((max(zero, t) + 1e-4) * n)
  local cx, cy = ox + x * s, oy + y * s
  draw.keep("kn" .. x .. ":" .. y .. ":" .. r .. c .. from .. ":" .. upto .. (mine and "m" or ""), function()
    for i = 0, n do
      local a = rad(-140 + 280 * i / n)
      local on = i >= from and i <= upto
      rect(x + sin(a) * r * 1.24 - dot / 2, y - cos(a) * r * 1.24 - dot / 2, dot, dot, { colour = on and c or "#4b4756", fill = true })
    end
    draw.circle(cx, cy + 3 * s, r * 1.04 * s, { colour = "#000000", fill = true })
    draw.circle(cx, cy, r * s, { colour = "#24212b", fill = true })
    for i = 0, 17 do local a = i * 2 * math.pi / 18; draw.line(cx + sin(a) * r * 0.84 * s, cy - cos(a) * r * 0.84 * s, cx + sin(a) * r * 0.98 * s, cy - cos(a) * r * 0.98 * s, { colour = "#0a090d", thick = max(1, 3 * s) }) end
    draw.circle(cx, cy, r * 0.76 * s, { colour = mine and "#3b3546" or "#16141b", fill = true })
    draw.circle(cx, cy, r * 0.76 * s, { colour = "#4a4555", thick = 1.5 })
  end)
  local a = rad(-140 + 280 * t)
  draw.line(cx + sin(a) * r * 0.18 * s, cy - cos(a) * r * 0.18 * s, cx + sin(a) * r * 0.92 * s, cy - cos(a) * r * 0.92 * s, { colour = white, thick = max(2, r * 0.13 * s) })
  say(name or info.label, x - r * 1.7, y - r * 1.36 - 21, r * 3.4, 14, white)
  do
    local v = param.text(id)
    room = room or max(r * (r > 44 and 3.2 or 2.9), 80)
    v = v:gsub("^NOTCH ", "")
    if #v * 12 > room * s then v = v:gsub(" ", "") end
    if #v * 12 > room * s + 10 then say(param.text(id), x - r * 1.7, y + r * 1.30 + 1, r * 3.4, 12, c) else write(v, x - room / 2 - 4, y + r * 1.30 + 9, room + 8, 2, c, 0) end
  end
end
local function row(ids, x, y, step, r, c, names) for i, id in ipairs(ids) do kn(id, x + (i - 1) * step, y, r, type(c) == "table" and c[i] or c, names and names[i]) end end
-- square buttons, the one that is on lit; `across` of them in a row; `names`: shorter than the cell's own
local function keys(id, x, y, w, h, c, names, name, across)
  local v = at(id)
  names = names or infoOf(id).options
  across = across or #names
  if name ~= "" then tag(name or infoOf(id).label, x + 2, y - 21, w * across, 13, white) end
  for i, t in ipairs(names) do
    local bx, by = x + (i - 1) % across * w, y + (i - 1) // across * h
    local lit = v == i - 1
    if tap(bx, by, w, h) then param.set(id, i - 1) touched = id lit = true v = i - 1 end
    rect(bx + 2, by + 2, w - 4, h - 4, { colour = lit and tint(c, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 7 or 0 })
    rect(bx + 2, by + 2, w - 4, h - 4, { colour = lit and white or "#55505f", thick = 1.5, round = 3 * s })
    if #t * 12 > (w - 6) * s then say(t, bx + 2, by + h / 2 - 8, w - 4, 12, lit and coal or white)
    else write(t, bx + 3, by + h / 2, w - 6, 2, lit and coal or white, 0) end
  end
end
local function flip(id, x, y, w, h, c, name, names)      -- one button turning something on
  local v = at(id)
  if tap(x, y, w, h) then v = 1 - v param.set(id, v) touched = id end
  if name ~= "" then rect(x + w / 2 - #name * 5 - 5, y - 23, #name * 10 + 10, 20, { colour = coal, fill = true }) say(name, x - 20, y - 21, w + 40, 13, white) end
  rect(x, y, w, h, { colour = v == 1 and tint(c, 0.92) or "#1d1a24", fill = true, round = 4 * s, glow = v == 1 and 9 or 0 })
  rect(x, y, w, h, { colour = v == 1 and white or "#55505f", thick = 1.5, round = 4 * s })
  write(names and names[v + 1] or v == 1 and "ON" or "OFF", x + 3, y + h / 2, w - 6, 2, v == 1 and coal or white, 0)
end
-- one of several in a small space: what is picked between two arrows; a tap on either half steps
local function picks(id, x, y, w, h, c, name)
  if tap(x, y, w, h) then
    local n = floor(infoOf(id).max + 1)
    param.set(id, (at(id) + (over(x, y, w / 2, h) and -1 or 1)) % n)
    touched = id
  end
  if name ~= "" then tag(name or infoOf(id).label, x + 2, y - 21, w, 13, white) end
  rect(x, y, w, h, { colour = "#1d1a24", fill = true, round = 3 * s })
  rect(x, y, w, h, { colour = tint(c, 0.8), thick = 1.5, round = 3 * s })
  local text = param.text(id)
  write("<", x + 6, y + h / 2, 14, 2, c, 0)
  write(">", x + w - 20, y + h / 2, 14, 2, c, 0)
  if #text * 12 > (w - 44) * s then say(text, x + 20, y + h / 2 - 8, w - 40, 12, white) else write(text, x + 22, y + h / 2, w - 44, 2, white, 0) end
end
-- lamps in steps up to the right with their words, as on the SGX
local function stairs(names, lit, x, y, dx, dy, c)
  for i, t in ipairs(names) do
    local on = lit(i)
    local lx, ly = x + (i - 1) * dx, y - (i - 1) * dy
    rect(lx, ly, 13, 7, { colour = on and red or "#4a0d18", fill = true, glow = on and 8 or 0 })
    say(t, lx + 19, ly - 5, 130, 12, on and white or grey, "left")
  end
end
-- in and out, standing at the right end: up at once, down slowly
local shownLevel = {}
local function level(id)
  local t = max(0, min(1, 1 + log(max(meter.get(id), 1e-5), 10) / 3))
  shownLevel[id] = max(t, (shownLevel[id] or 0) - 0.02)
  return shownLevel[id]
end
local function levels(y, h, a, b)
  local x, n = RW - 90, 14
  for i, id in ipairs({ a or "in", b == nil and "out" or b or nil }) do   -- b false: nothing comes out
    local lit = floor(level(id) * n + 0.5)
    draw.keep("level" .. i .. ":" .. lit, function() for k = 0, n - 1 do
      rect(x + (i - 1) * 24, y + h - (k + 1) * h / n, 17, h / n - 3, { colour = tint(k > 11 and red or k > 9 and yellow or green, k < lit and 1 or 0.16), fill = true })
    end end)
    say(i == 1 and "IN" or "OUT", x + (i - 1) * 24 - 6, y + h + 3, 29, 11, grey)
  end
end
local function pill(text, x, y, w) rect(x - 4, y - 4, w + 8, 26, { colour = coal, fill = true, round = 13 * s }) rect(x, y, w, 18, { colour = hot, fill = true, round = 9 * s }) say(text, x, y + 1, w, 12, coal) end
-- a group's heading: its name between two thin lines
local function bracket(text, x, y, w, c)
  local tw = #text * 9 + 18
  line(x, y + 9, x + (w - tw) / 2, y + 9, c, 1.5) line(x + (w + tw) / 2, y + 9, x + w, y + 9, c, 1.5)
  line(x, y + 9, x, y + 16, c, 1.5) line(x + w, y + 9, x + w, y + 16, c, 1.5)
  say(text, x, y, w, 14, white)
end
-- a full view: the unit's head, its picture large, its values in their groups
-- a unit's strip: its plate, then what `inside` draws, its levels, the tube's lines
local function front(w, h, c, style, inside, a, b)
  begin(w, h, RW, RH)
  plate(RH, c, style)
  inside()
  levels(50, 150, a, b)
end
-- a full view laid out from a table: { name, line, seed, style, c, c2, cam, lcd, chain(), a, b (its level meters),
-- picture(x, y, w, h), groups = rows of { title, colour, items } or a function giving them }. An item is
-- { id } a knob, { id, idle = true } one that does nothing now, { id, keys = true or shorter names, u = its width
-- in knobs, across = in a row }, { id, pad = name } a button held down, { id, draw = f(x, y, w), u = } drawn by the panel
local function full(w, h, o)
  begin(w, h, RW, FH)
  plate(FH, o.c, "none")
  camo(o.seed, 0, 0, 560, 126, o.cam or o.c, 1, 0.40)
  camo(o.seed + 3, RW - 670, FH - 28, 620, 28, o.cam or o.c, -1, 0.40)
  logo(o.name, 26, 22, 400, 62, o.style, o.c, o.c2)
  tag(o.line, 30, 98, 500, 14, white)
  lcd(600, 26, 620, 74, o.lcd, { o.name .. "  " .. o.chain(), touchedLine("TURN A KNOB") }, 4)
  write("TWONK", 1400, 62, 160, 4, hot, 0, 6)
  levels(18, 86, o.a, o.b)
  local rows = type(o.groups) == "function" and o.groups() or o.groups
  local rowH = #rows == 1 and 202 or 172
  local gy = FH - 34 - #rows * rowH
  o.picture(24, 136, RW - 48, gy - 154)
  for r, list in ipairs(rows) do
    local units = 0
    for _, g in ipairs(list) do for _, it in ipairs(g[3]) do units = units + (it.u or 1) end units = units + 0.25 end
    local each = min(150, (RW - 48) / units)
    local x, y = 24 + (RW - 48 - units * each) / 2, gy + (r - 1) * rowH
    for _, g in ipairs(list) do
      local gu = 0
      for _, it in ipairs(g[3]) do gu = gu + (it.u or 1) end
      bracket(g[1], x + 4, y, gu * each + each * 0.25 - 14, g[2])
      local ix = x + each * 0.06
      for _, it in ipairs(g[3]) do
        local w = (it.u or 1) * each
        if it.draw then it.draw(ix + 5, y + 46, w - 14)
        elseif it.pad then pad(it[1], ix + 8, y + 50, w - 16, 64, hot, it.pad)
        elseif it.keys then
          local names = it.keys ~= true and it.keys or infoOf(it[1]).options
          keys(it[1], ix + 5, y + 46, (w - 14) / (it.across or #names), 48, g[2], names, it.name, it.across)
        else
          local r1 = min(each * 0.34, (rowH - 78) / 2.62)
          kn(it[1], ix + w / 2, y + 42 + r1 * 1.36, r1, g[2], it.name, it.idle)
        end
        ix = ix + w
      end
      x = x + (gu + 0.25) * each
    end
  end
end
-- a curve too dense for a line, a pixel column at a time: at(t), 0..1 across, gives its height
local function columns(x, w, each, at, c, foot)
  local n, last = floor(w / each), at(0)
  local shade, o = foot and tint(c, 0.14), { colour = c, fill = true }
  for i = 0, n - 1 do
    local top, low = last, last
    for k = 1, 3 do last = at((i + k / 3) / n) top, low = min(top, last), max(low, last) end
    if foot and foot > low then rect(x + i * each, low, each, foot - low, { colour = shade, fill = true }) end
    rect(x + i * each, top - 1.5, each - 0.5, low - top + 3, o)
  end
end
local function frameOf(x, y, w, h, c) rect(x - 6, y - 6, w + 12, h + 12, { colour = "#000000", fill = true, round = 4 }) screen(x, y, w, h, c) end
