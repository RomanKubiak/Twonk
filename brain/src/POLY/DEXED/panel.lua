-- The DEXED's panel, drawn whole with the neon kit (src/CELLS/runtime/neon.lua) for a finger: a DX7 has its hundred and
-- forty-five numbers behind one slider; here the algorithm is a picture whose operators burn as loud as they sound,
-- an operator is opened by a tap on it, and its envelope and its keys' scaling are lines to pull.
-- See scripture/brain/cells/dexed.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 18, 100, 1604, 490      -- the open page's room
local open = "play"
local op, picking, shelf, leaf = 1, false, "built", 0
local heat, shake = 0, 0
local hues = { pink, cyan, orange, green, violet, yellow }   -- OP 1 to 6
local names = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local onOff = { "OFF", "ON" }
ranges["glide"], ranges["voices"], ranges["bend"] = { 0, 99, 1 }, { 1, 16, 1 }, { 0, 24, 1 }
for _, hand in ipairs({ "wheel", "touch", "breath", "foot" }) do ranges["by." .. hand] = { 0, 99, 1 } end
function nameOf(id) local info = infoOf(id) return info.group .. "  " .. info.label end

local function number() return max(0, min(31, at("algorithm"))) + 1 end   -- before the cell has said where it stands: the first
local function algorithm() return algorithms[number()] end
local function heard(a, n) for _, o in ipairs(a.heard) do if o == n then return true end end return false end
local function group(name, x, y, w, h, c)
  box(x, y, w, h, c, false)
  rect(x, y, w, 24, { colour = tint(c, 0.24), fill = true })
  write(name, x + 10, y + 13, w - 20, 2.5, c, -1, 5)
end

-- ---- the algorithm as a picture

-- where each operator stands: the column (from 0, halves too) and how far above those that are heard
local places = {}
local function placed(k)
  if places[k] then return places[k] end
  local a, p, columns, deepest = algorithms[k], {}, 0, 0
  local function put(n, depth)
    local sum, count = 0, 0
    for m = 1, 6 do
      if #a.to[m] == 1 and a.to[m][1] == n then put(m, depth + 1) sum, count = sum + p[m][1], count + 1 end
    end
    if count == 0 then p[n] = { columns, depth } columns = columns + 1 else p[n] = { sum / count, depth } end
    deepest = max(deepest, depth)
  end
  for _, n in ipairs(a.heard) do put(n, 0) end
  for m = 1, 6 do
    if #a.to[m] > 1 then
      local sum = 0
      for _, n in ipairs(a.to[m]) do sum = sum + p[n][1] end
      p[m] = { sum / #a.to[m], 1 }
      deepest = max(deepest, 1)
    end
  end
  places[k] = { p = p, columns = columns, rows = deepest + 1 }
  return places[k]
end
-- in x, y, w, h; `live`: with the levels, and a tap gives the operator tapped
local function picture(k, x, y, w, h, live, most)
  local a, all, tapped = algorithms[k], placed(k), nil
  local cw, ch = w / all.columns, h / all.rows
  local size = min(most or 200, cw * 0.72, ch * 0.62)
  local function centre(n) local p = all.p[n] return x + (p[1] + 0.5) * cw, y + h - (p[2] + 0.5) * ch end
  local thick = live and 4 or 2
  for n = 1, 6 do   -- the cables first
    local fx, fy = centre(n)
    local loud = live and meter.get("op" .. n) or 0
    local c = tint(hues[n], live and 0.35 + 0.65 * loud or 0.7)
    for _, m in ipairs(a.to[n]) do
      local tx, ty = centre(m)
      local mid = ty - size / 2 - (ch - size) * 0.45
      line(fx, fy + size / 2, fx, mid, c, thick, 8 * loud) line(fx, mid, tx, mid, c, thick, 8 * loud) line(tx, mid, tx, ty - size / 2, c, thick, 8 * loud)
    end
    if #a.to[n] == 0 then line(fx, fy + size / 2, fx, y + h - 1, c, thick, 8 * loud) end
  end
  line(x + cw * 0.2, y + h, x + w - cw * 0.2, y + h, tint(white, live and 0.7 or 0.4), thick)
  local fx, fy = centre(a.from)   -- the feedback, round its right side
  local tx, ty = centre(a.into)
  local fc, out, up = tint(red, live and 0.25 + 0.75 * at("feedback") / 7 or 0.8), max(fx, tx) + size * 0.72, ty - size * 0.68
  line(fx + size / 2, fy, out, fy, fc, thick) line(out, fy, out, up, fc, thick) line(out, up, tx, up, fc, thick) line(tx, up, tx, ty - size / 2, fc, thick)
  for n = 1, 6 do
    local ox1, oy1 = centre(n)
    ox1, oy1 = ox1 - size / 2, oy1 - size / 2
    local sounds = heard(a, n)
    if live then
      local loud, on, c = meter.get("op" .. n), pick("op" .. n .. ".on") == 1, hues[n]
      if tap(ox1 - 6, oy1 - 6, size + 12, size + 12) then tapped = n end
      local slip = loud > 0.5 and heat > 0.2 and floor((share(frame // 3 + n * 9) - 0.5) * 14 * heat) or 0
      if slip ~= 0 then rect(ox1 + slip, oy1 + 4, size, size - 8, { colour = tint(cyan, 0.5), thick = 2 }) rect(ox1 - slip, oy1 + 8, size, size - 16, { colour = tint(pink, 0.5), thick = 2 }) end
      rect(ox1, oy1, size, size, { colour = night, fill = true })
      for i = 0, 7 do   -- as full as it is loud
        if (i + 0.3) / 8 < loud then rect(ox1 + 4, oy1 + size - 4 - (i + 1) * (size - 8) / 8, size - 8, (size - 8) / 8 - 2, { colour = tint(c, 0.28 + 0.05 * i), fill = true }) end
      end
      rect(ox1, oy1, size, size, { colour = tint(c, on and 1 or 0.3), thick = sounds and 5 or 2, glow = 4 + 14 * loud })
      write(tostring(n), ox1, oy1 + size * 0.40, size, size / 18, on and white or tint(white, 0.3), 0, 6 * loud)
      write(on and param.text("op" .. n .. ".coarse") or "OFF", ox1 + 4, oy1 + size * 0.80, size - 8, 2, tint(white, 0.85), 0)
    else
      rect(ox1, oy1, size, size, { colour = tint(hues[n], sounds and 0.85 or 0.25), fill = true })
      rect(ox1, oy1, size, size, { colour = hues[n], thick = 1.5 })
      write(tostring(n), ox1, oy1 + size / 2, size, 2, sounds and night or white, 0)
    end
  end
  return tapped
end
local function pickAlgorithm()
  rect(BX, BY, BW, BH, { colour = "#070716", fill = true })
  rect(BX, BY, BW, BH, { colour = red, thick = 2 })
  local cw, ch = BW / 8, BH / 4
  for k = 1, 32 do
    local x, y, lit = BX + (k - 1) % 8 * cw, BY + (k - 1) // 8 * ch, number() == k
    if picking == "shown" and tap(x, y, cw, ch) then
      param.set("algorithm", k - 1) touched, picking, shake = "algorithm", false, 1
      return
    end
    rect(x + 4, y + 4, cw - 8, ch - 8, { colour = tint(lit and red or cyan, lit and 0.28 or 0.05), fill = true, glow = lit and 8 or 0 })
    rect(x + 4, y + 4, cw - 8, ch - 8, { colour = tint(lit and red or cyan, lit and 1 or 0.3), thick = lit and 3 or 1.5 })
    write(tostring(k), x + 10, y + 18, 40, 3, lit and white or cyan, -1)
    picture(k, x + 38, y + 16, cw - 62, ch - 28, false, 24)
  end
  picking = "shown"
end
local function algorithmBar(x, y, w, h)
  local v = number() - 1
  if button("<", x, y, 54, h, red) then param.set("algorithm", (v + 31) % 32) touched = "algorithm" end
  if button(">", x + w - 54, y, 54, h, red) then param.set("algorithm", (v + 1) % 32) touched = "algorithm" end
  if tap(x + 58, y, w - 116, h) then picking = "opening" end
  box(x + 58, y, w - 116, h, red, changed("algorithm"))
  write("ALGORITHM " .. v + 1, x + 66, y + h / 2, w - 132, 3, white, 0, 5)
end

-- ---- envelopes of four rates and four levels, pulled by their corners

local near1 = 34   -- no two corners nearer than this: a finger has to find them
local function steps(p, x, w, foot, tall, middle)
  local each, gap, points, corners = (w - 40) * 0.88 / 4, (w - 40) * 0.12, {}, {}
  local px1 = x + 20
  local function up(n) return foot - tall * at(p .. "l" .. n) / 99 end
  points[1], points[2] = px1, up(4)
  for n = 1, 4 do
    if n == 4 then px1 = px1 + gap points[#points + 1], points[#points + 2] = px1, up(3) end
    px1 = px1 + near1 + (each - near1) * (1 - at(p .. "r" .. n) / 99)
    points[#points + 1], points[#points + 2] = px1, up(n)
    corners[n] = { px1, up(n) }
  end
  return points, corners, each, gap
end
local function pull(p, x, y, w, h, c, o)
  local foot, tall = y + h - 34, h - 60
  screen(x, y, w, h, c)
  if o.middle then line(x, foot - tall * 50 / 99, x + w, foot - tall * 50 / 99, tint(c, 0.5), 1.5) end
  for _, g in ipairs(o.ghosts or {}) do path((steps(g[1], x, w, foot, tall)), tint(g[2], 0.28), 1.5) end
  local points, corners, each, gap = steps(p, x, w, foot, tall)
  local hold = corners[3][1] + gap
  for k = 0, 9 do rect(hold - 1, y + 8 + k * tall / 10, 2, tall / 20, { colour = tint(white, 0.35), fill = true }) end
  write("KEY OFF", hold - 44, y + 12, 88, 2, tint(white, 0.5), 0)
  local base = o.middle and foot - tall * 50 / 99 or foot
  path(points, c, 3, 7, base, tint(c, 0.16))
  if o.step and o.step < 4 and o.level > 0.02 then   -- where the last key's is now
    local i = o.step == 3 and 4 or floor(o.step) + 1
    local from = i == 4 and { hold, 0 } or i == 1 and { x + 20, 0 } or corners[i - 1]
    rect(from[1], foot + 3, max(4, corners[i][1] - from[1]), 5, { colour = white, fill = true, glow = 8 })
    for k = 0, 23 do if (k + frame // 2) % 3 > 0 then rect(x + 4 + k * (w - 8) / 24, foot - tall * o.level, (w - 8) / 24 - 3, 2, { colour = tint(white, 0.5), fill = true }) end end
  end
  if tap(x, y, w, h) then
    local near, best = nil, 1e9
    for n = 1, 4 do
      local d = abs((px - ox) / s - corners[n][1]) + 0.5 * abs((py - oy) / s - corners[n][2])
      if d < best then near, best = n, d end
    end
    local id = "pull:" .. p .. near
    touched = p .. "l" .. near
    if last.id == id and frame - last.at < 25 then letGo(p .. "r" .. near) letGo(p .. "l" .. near) last.at = -100
    else
      grab = { id = id, x = px, y = py, moved = false, rate = at(p .. "r" .. near), level = at(p .. "l" .. near) }
      last.id, last.at = id, frame
    end
  end
  for n = 1, 4 do
    local rate, level, mine = p .. "r" .. n, p .. "l" .. n, held("pull:" .. p .. n)
    if mine then
      local dx, dy = dragged()
      if dx then
        place(rate, (grab.rate - dx / (each - near1) * 99) / 99) place(level, (grab.level - dy / tall * 99) / 99)
        touched = abs(dy) >= abs(dx) and level or rate
      end
    end
    local hx, hy, own = corners[n][1], corners[n][2], changed(rate) or changed(level)
    rect(hx - 13, hy - 13, 26, 26, { colour = tint(own and c or "#dcd6ff", mine and 1 or 0.9), fill = true, glow = (mine or own) and 12 or 4 })
    rect(hx - 13, hy - 13, 26, 26, { colour = night, thick = 2 })
    write(tostring(n), hx - 13, hy, 26, 2.5, night, 0)
    write("RATE " .. at(rate) .. "  LEVEL " .. param.text(level), x + 10 + (n - 1) * (w - 20) / 4, y + h - 12, (w - 20) / 4 - 6, 2, mine and white or tint(c, 0.9), 0)
  end
end

-- ---- how an operator's level goes with the keys

local bend1 = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 14, 16, 19, 23, 27, 33, 39, 47, 56, 66, 80, 94, 110, 126, 142, 158, 174, 190, 206, 222, 238, 250 }
local function scaled(key, p)   -- as the engine has it
  local by = key - at(p .. "break") - 17
  local side = by >= 0 and "right" or "left"
  local g, depth, curve = (abs(by) + 1) // 3, at(p .. side), at(p .. side .. ".curve")
  local v = (curve == 0 or curve == 3) and g * depth * 329 / 4096 or bend1[min(g, 32) + 1] * depth * 329 / 32768
  return curve < 2 and -v or v
end
local function scaling(p, x, y, w, h, c)
  screen(x, y, w, h, c)
  local mid, tall = y + (h - 30) / 2, (h - 30) / 2 - 16
  local function atKey(k) return x + 20 + (w - 40) * (k - 12) / 108 end
  local function up(v) return mid - max(-1, min(1, v / 60)) * tall end
  line(x, mid, x + w, mid, tint(c, 0.4), 1)
  for k = 12, 120, 12 do write("C" .. k // 12 - 1, atKey(k) - 20, y + h - 40, 40, 2, tint(white, 0.35), 0) end
  local points = {}
  for k = 12, 120, 2 do points[#points + 1], points[#points + 2] = atKey(k), up(scaled(k, p)) end
  path(points, c, 3, 7, mid, tint(c, 0.16))
  local n = floor(meter.get("note") * 128 + 0.5) - 1
  if n >= 12 and n <= 120 then rect(atKey(n) - 2, up(scaled(n, p)) - 8, 5, 16, { colour = white, fill = true, glow = 8 }) end
  local brk, id = p .. "break", "scale:" .. p
  local bx = atKey(max(12, min(120, at(brk) + 17)))
  if tap(x, y, w, h) then
    local k = (px - ox) / s
    local which = abs(k - bx) < 45 and "break" or k < bx and "left" or "right"
    local v = p .. which
    touched = v
    if last.id == id .. which and frame - last.at < 25 then letGo(v) if which ~= "break" then letGo(v .. ".curve") end last.at = -100
    else
      grab = { id = id .. which, x = px, y = py, moved = false, value = at(v), up = which ~= "break" and at(v .. ".curve") >= 2 and 1 or -1 }
      last.id, last.at = id .. which, frame
    end
  end
  if held(id .. "break") then local dx = dragged() if dx then place(brk, (grab.value + dx / (w - 40) * 108) / 99) end end
  for _, side in ipairs({ "left", "right" }) do
    local v = p .. side
    local curve = v .. ".curve"
    if held(id .. side) then   -- through the middle, and it goes the other way
      local _, dy = dragged()
      if dy then
        local to = floor(max(-99, min(99, grab.value * grab.up - dy / tall * 99)) + 0.5)
        local straight = at(curve) == 0 or at(curve) == 3
        local want = to >= 0 and (straight and 3 or 2) or (straight and 0 or 1)
        param.set(v, abs(to))
        if to ~= 0 and at(curve) ~= want then param.set(curve, want) end
        touched = v
      end
    end
    local hx = side == "left" and x + 24 or x + w - 24
    local hy = up(scaled(side == "left" and 14 or 118, p))
    rect(hx - 13, hy - 13, 26, 26, { colour = changed(v) and c or "#dcd6ff", fill = true, glow = 8 })
    write(side == "left" and "L" or "R", hx - 13, hy, 26, 2.5, night, 0)
    local bw, by = 190, y + h - 28
    local tx = side == "left" and x + 4 or x + w - bw - 4
    if tap(tx, by, bw, 26) then local k = at(curve) param.set(curve, ({ [0] = 1, 0, 3, 2 })[k] or 0) touched, grab = curve, nil end
    rect(tx, by, bw, 24, { colour = tint(c, 0.3), fill = true })
    write(at(v) .. "  " .. param.text(curve), tx + 4, by + 12, bw - 8, 2, white, 0)
  end
  rect(bx - 2, y + 20, 4, h - 66, { colour = tint(white, 0.5), fill = true })
  rect(bx - 24, y + 6, 48, 26, { colour = changed(brk) and c or "#dcd6ff", fill = true, glow = 6 })
  write(param.text(brk), bx - 24, y + 19, 48, 2.5, night, 0)
end

-- ---- the pages

local pages = {}

local sweep
local function scope(x, y, w, h)
  screen(x, y, w, h, cyan)
  sweep = trace.get(1, sweep)
  local t = sweep
  if not t or #t < 8 or meter.get("out") < 1e-4 then line(x + 4, y + h / 2, x + w - 4, y + h / 2, tint(cyan, 0.7), 2, 5) return end
  local top = 0.05
  for i = 1, #t do top = max(top, abs(t[i])) end
  local points = {}
  for i = 1, #t do points[#points + 1], points[#points + 2] = x + 4 + (w - 8) * (i - 1) / (#t - 1), y + h / 2 - t[i] / top * h * 0.42 end
  if heat > 0.25 then
    local by = 5 * heat
    local torn = {}
    for i = 1, #points, 2 do torn[i], torn[i + 1] = points[i] + by, points[i + 1] end
    path(torn, tint(pink, 0.6), 2)
  end
  path(points, cyan, 3, 8)
end

function pages.play()
  group("THE OPERATORS: TAP ONE TO OPEN IT", BX, BY, 560, BH, red)
  local tapped = picture(number(), BX + 16, BY + 44, 510, BH - 112, true, 92)
  if tapped then op, open = tapped, "operators" end
  algorithmBar(BX + 8, BY + BH - 60, 544, 52)
  local x, a = BX + 568, algorithm()
  group("HOW LOUD EACH IS", x, BY, 430, BH, violet)
  for n = 1, 6 do
    local fx = x + 8 + (n - 1) * 69
    fader("op" .. n .. ".level", fx, BY + 28, 66, BH - 88, hues[n], "OP " .. n)
    local on = pick("op" .. n .. ".on") == 1
    if tap(fx, BY + BH - 56, 66, 50) then on = not on param.set("op" .. n .. ".on", on and 1 or 0) touched = "op" .. n .. ".on" end
    rect(fx + 2, BY + BH - 56, 62, 48, { colour = tint(hues[n], on and 0.3 or 0.05), fill = true, glow = on and 5 or 0 })
    rect(fx + 2, BY + BH - 56, 62, 48, { colour = tint(hues[n], on and 1 or 0.4), thick = 2 })
    write(on and (heard(a, n) and "HEARD" or "BENDS") or "OFF", fx + 4, BY + BH - 32, 58, 2, on and white or tint(white, 0.5), 0)
  end
  x = x + 438
  local w = BX + BW - x
  scope(x, BY, w, 92)
  group("OVER EVERY VOICE", x, BY + 100, w, 176, pink)
  local cw = (w - 12) / 5
  for i, d in ipairs({ { "bright", pink }, { "attack", green }, { "decay", green }, { "release", green }, { "feedback", red } }) do
    dial(d[1], x + 6 + (i - 1) * cw, BY + 128, cw, 146, d[2])
  end
  for i, d in ipairs({ { "cutoff", cyan }, { "reso", cyan }, { "width", violet }, { "detune", yellow }, { "glide", orange } }) do
    dial(d[1], x + 6 + (i - 1) * cw, BY + 284, cw, 142, d[2])
  end
  choice("mode", x, BY + BH - 60, 200, 60, orange, { "POLY", "MONO" })
  choice("unison", x + 214, BY + BH - 60, w - 214, 60, yellow, { "OFF", "2", "3", "4" })
end

local copied
function pages.operators()
  local a, tw = algorithm(), 228
  for n = 1, 6 do
    local x, c, lit, on, loud = BX + (n - 1) * tw, hues[n], n == op, pick("op" .. n .. ".on") == 1, meter.get("op" .. n)
    if tap(x, BY, tw - 70, 66) then op = n
    elseif tap(x + tw - 70, BY, 64, 66) then on = not on param.set("op" .. n .. ".on", on and 1 or 0) touched = "op" .. n .. ".on" end
    box(x, BY, tw - 6, 66, c, lit)
    rect(x + 4, BY + 57, (tw - 14) * loud, 6, { colour = c, fill = true, glow = 8 * loud })
    write(tostring(n), x + 8, BY + 30, 40, 6, lit and white or c, 0, lit and 8 or 0)
    write(heard(a, n) and "HEARD" or "BENDS " .. table.concat(a.to[n], " "), x + 52, BY + 20, tw - 128, 2, tint(c, 1), -1)
    write(param.text("op" .. n .. ".coarse"), x + 52, BY + 42, tw - 128, 2.5, white, -1)
    rect(x + tw - 66, BY + 6, 54, 44, { colour = tint(c, on and 0.75 or 0.08), fill = true })
    write(on and "ON" or "OFF", x + tw - 66, BY + 28, 54, 2.5, on and night or tint(white, 0.6), 0)
  end
  if button("COPY", BX + 6 * tw, BY, 114, 66, white) then
    copied = { from = op }
    for _, id in ipairs(param.list()) do local f = id:match("^op" .. op .. "%.(.+)$") if f and f ~= "on" then copied[f] = at(id) end end
  end
  if button("PASTE", BX + 6 * tw + 120, BY, 116, 66, copied and white or dim) and copied then
    for f, v in pairs(copied) do if f ~= "from" then param.set("op" .. op .. "." .. f, v) end end
    shake = 0.6
  end
  local p, c, y = "op" .. op .. ".", hues[op], BY + 74
  local ghosts = {}
  for n = 1, 6 do if n ~= op then ghosts[#ghosts + 1] = { "op" .. n .. ".", hues[n] } end end
  pull(p, BX, y, 900, 246, c, { ghosts = ghosts, step = floor(meter.get("step" .. op) * 4 + 0.5), level = meter.get("op" .. op) })
  scaling(p, BX + 908, y, BW - 908, 246, c)
  write("ENVELOPE", BX + 690, y + 14, 200, 2.5, c, 1, 5)
  write("LEVEL OVER THE KEYS", BX + BW - 270, y + 14, 260, 2, c, 1, 5)
  y = y + 254
  local h = BY + BH - y
  group("ITS TUNING", BX, y, 700, h, c)
  choice(p .. "fixed", BX + 10, y + 34, 170, 76, c, { "X KEY", "HERTZ" }, 0, "FOLLOWS")
  write(at(p .. "fixed") == 1 and "THE SAME ON EVERY KEY" or "TIMES THE KEY'S OWN", BX + 10, y + 130, 170, 2, tint(white, 0.6), 0)
  for i, f in ipairs({ "coarse", "fine", "detune" }) do dial(p .. f, BX + 188 + (i - 1) * 168, y + 30, 164, h - 36, c) end
  group("HOW LOUD, AND WHAT MOVES THAT", BX + 708, y, BW - 708, h, c)
  for i, f in ipairs({ "level", "vel", "am", "rate.key" }) do dial(p .. f, BX + 716 + (i - 1) * 168, y + 30, 164, h - 36, c) end
  if tap(BX + 1396, y + 32, 200, h - 40) then open = "play" end
  picture(number(), BX + 1400, y + 34, 176, h - 46, false, 26)
end

local waves = { "TRI", "SAW -", "SAW +", "SQR", "SINE", "RND" }
local function waveAt(k, p, cycle)   -- the engine's six
  if k == 0 then return p < 0.5 and 4 * p - 1 or 3 - 4 * p elseif k == 1 then return 1 - 2 * p elseif k == 2 then return 2 * p - 1
  elseif k == 3 then return p < 0.5 and 1 or -1 elseif k == 4 then return sin(2 * math.pi * p) end
  return 2 * share(cycle + 11) - 1
end
function pages.lfo()
  local w = 790
  group("LFO", BX, BY, w, BH, yellow)
  screen(BX + 10, BY + 32, w - 20, 96, yellow)
  local points, k, speed, wait = {}, at("lfo.wave"), 1.5 + at("lfo.speed") / 99 * 14, at("lfo.delay") / 99 * 0.6
  for i = 0, 200 do
    local t = i / 200
    local size = wait <= 0 and 1 or max(0, min(1, (t - wait * 0.6) / (wait * 0.4 + 0.001)))
    points[#points + 1], points[#points + 2] = BX + 14 + (w - 28) * t, BY + 80 - 38 * size * waveAt(k, t * speed % 1, floor(t * speed))
  end
  path(points, yellow, 3, 8)
  choice("lfo.wave", BX + 10, BY + 134, 540, 62, yellow, waves)
  choice("lfo.sync", BX + 566, BY + 134, w - 576, 62, orange, onOff, 0, "STARTS WITH THE KEY")
  local cw = (w - 20) / 5
  for i, d in ipairs({ { "lfo.speed", yellow }, { "lfo.delay", yellow }, { "lfo.pitch", cyan }, { "pitch.sens", cyan }, { "lfo.amp", pink } }) do
    dial(d[1], BX + 10 + (i - 1) * cw, BY + 206, cw, 160, d[2], ({ "SPEED", "COMES IN", "TO PITCH", "PITCH SENS", "TO LEVEL" })[i])
  end
  write("TO LEVEL REACHES", BX + 14, BY + 390, 300, 2, tint(pink, 1), -1)
  for n = 1, 6 do choice("op" .. n .. ".am", BX + 10 + (n - 1) * (w - 20) / 6, BY + 402, (w - 20) / 6 - 8, 74, hues[n], { "0", "1", "2", "3" }, 0, "OP " .. n) end
  local x, rw = BX + w + 8, BW - w - 8
  group("PITCH ENVELOPE", x, BY, rw, 330, cyan)
  pull("peg.", x + 10, BY + 32, rw - 20, 288, cyan, { middle = true })
  group("THE VOICE", x, BY + 338, rw, BH - 338, green)
  dial("transpose", x + 10, BY + 366, 160, BH - 372, green)
  dial("feedback", x + 176, BY + 366, 160, BH - 372, red)
  choice("key.sync", x + 356, BY + 378, 200, 74, green, onOff, 0, "WAVES START WITH KEY")
  if button("FLAT PITCH", x + 576, BY + 394, rw - 590, 58, cyan) then for n = 1, 4 do param.set("peg.l" .. n, 50) end touched = "peg.l1" end
end

function pages.setup()
  group("HOW AN OPERATOR IS WORKED OUT", BX, BY, 640, 150, red)
  choice("engine", BX + 10, BY + 32, 620, 72, red, infoOf("engine").options)
  write(({ [0] = "MODERN: 24 BITS, CLEAN", "MARK I: THE DX7'S OWN LOGARITHMS, ITS GRAIN", "OPL: AS A SOUND CARD OF 1990" })[pick("engine")], BX + 12, BY + 128, 616, 2, tint(white, 0.8), -1)
  group("KEYS", BX, BY + 158, 640, BH - 158, orange)
  local ch = (BH - 158 - 40) / 2
  for i, d in ipairs({ "voices", "glide", "bend" }) do dial(d, BX + 10 + (i - 1) * 156, BY + 188, 152, ch - 4, orange) end
  dial("tune", BX + 478, BY + 188, 152, ch - 4, white)
  choice("mode", BX + 10, BY + 192 + ch, 180, 66, orange, { "POLY", "MONO" })
  choice("glide.steps", BX + 204, BY + 192 + ch, 230, 66, orange, { "SLIDE", "STEPS" })
  write("MIDI CHANNEL", BX + 450, BY + 199 + ch, 180, 2, orange, -1)
  strip("channel", BX + 450, BY + 208 + ch, 180, 50, orange)
  choice("unison", BX + 10, BY + 266 + ch, 424, 60, yellow, { "OFF", "2", "3", "4" })
  local x, w = BX + 648, BW - 648
  group("WHAT THE HANDS MOVE", x, BY, w, BH, violet)
  local rh = (BH - 36) / 4
  for i, r in ipairs({ { "wheel", "MOD WHEEL", yellow }, { "touch", "AFTERTOUCH", pink }, { "breath", "BREATH", cyan }, { "foot", "FOOT", green } }) do
    local y, c = BY + 32 + (i - 1) * rh, r[3]
    write(r[2], x + 16, y + rh / 2, 170, 3, c, -1, 5)
    bar("by." .. r[1], x + 200, y + 16, 330, rh - 34, c, "HOW FAR")
    for k, t in ipairs({ { "pitch", "VIBRATO" }, { "level", "TREMOLO" }, { "env", "SWELL" } }) do
      local id, bx = r[1] .. ".to." .. t[1], x + 550 + (k - 1) * 134
      local on = pick(id) == 1
      if tap(bx, y + 14, 128, rh - 28) then on = not on param.set(id, on and 1 or 0) touched = id end
      box(bx, y + 14, 128, rh - 28, c, on)
      write(t[2], bx + 4, y + rh / 2, 120, 2.5, on and white or tint(white, 0.6), 0)
    end
  end
end

-- ---- the voices

local aside = { program = true, bank = true, channel = true, note = true, velocity = true, hit = true, ["wheel.pitch"] = true, ["wheel.mod"] = true, tune = true }
local sound
local function sounds()   -- the values a sound is made of
  if not sound then
    sound = {}
    for _, id in ipairs(param.list()) do if not aside[id] and not id:find("^name") and not id:find("^card") then sound[#sound + 1] = id end end
  end
  return sound
end
local called, own, ownVersion, naming, erase, said, saidAt = nil, {}, -1, nil, -1000, "", -1000
local function say(text) said, saidAt = text, frame end
local function back()   -- the voice's own values again
  for _, id in ipairs(sounds()) do
    local info = infoOf(id)
    if (info.follows or id:find("%.on$")) and param.get(id) ~= info.default then param.set(id, info.default) end
  end
end
local function choose(n)
  back()
  param.set("program", n)
  called, shake, touched = nil, 1, nil
end
local function recall(m)
  for _, id in ipairs(sounds()) do
    local v = m.values[id] or infoOf(id).default
    if param.get(id) ~= v then param.set(id, v) end
  end
  if m.values.program then param.set("program", m.values.program) end
  called, shake, touched = m.name, 1, nil
end
local function keep(name)
  local values = { program = param.get("program") }
  for _, id in ipairs(sounds()) do if abs(param.get(id) - infoOf(id).default) > 1e-4 then values[id] = param.get(id) end end
  if mine.save(name, values) then called = name say("KEPT") else say("IT COULD NOT BE SAVED") end
end
local function refresh()
  if mine.version() == ownVersion then return end
  ownVersion, own = mine.version(), mine.list()
end
local function cell1(text, x, y, w, h, c, lit, size)
  rect(x, y, w, h, { colour = tint(c, lit and 0.4 or 0.05), fill = true, glow = lit and 8 or 0 })
  rect(x, y, w, h, { colour = tint(c, text == "" and 0.15 or lit and 1 or 0.45), thick = lit and 2.5 or 1.5 })
  write(text, x + 6, y + h / 2, w - 12, size, lit and white or tint(white, 0.85), 0, lit and 5 or 0)
  return text ~= "" and tap(x, y, w, h)
end
function pages.voices()
  if naming then
    local taken = {}
    for _, m in ipairs(own) do taken[m.name] = true end
    local done = typing(naming, BX, BY, BW, BH, green, taken)
    if done == "save" then keep(naming.text) end
    if done then naming = nil end
    return
  end
  local lw = 470
  for i, t in ipairs({ { "built", "BUILT IN", pink }, { "cards", "CARTRIDGES", cyan }, { "mine", "MINE " .. #own, green } }) do
    local x, lit = BX + (i - 1) * (lw + 6) / 3, shelf == t[1]
    if tap(x, BY, lw / 3 - 4, 56) then shelf, leaf = t[1], 0 end
    box(x, BY, lw / 3 - 4, 56, t[3], lit)
    write(t[2], x + 4, BY + 29, lw / 3 - 12, 2.5, lit and white or t[3], 0, lit and 5 or 0)
  end
  local bank, now = pick("bank"), pick("program")
  local rx, vw, vh = BX + lw + 14, (BW - lw - 14) / 4, BH / 8
  if shelf == "mine" then
    if button("KEEP THIS SOUND", BX, BY + 66, lw, 80, green) then naming = { text = called or param.text("program") } end
    local last1 = max(0, (#own - 1) // 32)
    leaf = min(leaf, last1)
    if button("<", BX, BY + 156, 110, 64, leaf > 0 and white or dim) then leaf = max(0, leaf - 1) end
    if button(">", BX + lw - 110, BY + 156, 110, 64, leaf < last1 and white or dim) then leaf = min(last1, leaf + 1) end
    write((leaf + 1) .. " / " .. last1 + 1, BX + 114, BY + 188, lw - 228, 4, white, 0)
    local mineNow = false
    for i = 1, 32 do
      local m, x, y = own[leaf * 32 + i], rx + (i - 1) // 8 * vw, BY + (i - 1) % 8 * vh
      if m and m.name == called then mineNow = true end
      if cell1(m and m.name or "", x, y, vw - 6, vh - 6, green, m and m.name == called, 2.5) then recall(m) end
    end
    if mineNow then
      local sure = frame - erase < 150
      if button(sure and "SURE?" or "ERASE " .. called, BX, BY + BH - 70, lw, 64, red) then
        if sure then mine.remove(called) called, erase = nil, -1000 say("ERASED") else erase = frame end
      end
    end
    write("A SOUND KEPT IS THE VOICE IT BEGAN WITH AND ALL THAT WAS TURNED.", BX, BY + 246, lw, 2, tint(white, 0.6), 0)
    return
  end
  local cw, c, any = lw / 4, shelf == "built" and pink or cyan, false
  if shelf == "built" then
    for i = 0, 32 do
      if cell1(i == 0 and "DEXED" or tostring(i), BX + i % 4 * cw, BY + 64 + i // 4 * 47, cw - 6, 42, c, bank == i, 3) then param.set("bank", i) end
    end
  else
    cw = lw / 3
    for i = 0, 47 do
      local name = param.text("card" .. i)
      if name ~= "" then any = true end
      if i // 24 == leaf and cell1(name, BX + i % 3 * cw, BY + 64 + i % 24 // 3 * 47, cw - 6, 42, c, bank == 33 + i, 2) then param.set("bank", 33 + i) end
    end
    if param.text("card24") ~= "" and button(leaf == 0 and "MORE >" or "< BACK", BX, BY + BH - 46, lw - 6, 44, cyan) then leaf = 1 - leaf end
    if not any then write("PUT .SYX FILES IN THE BRAIN'S", BX, BY + 200, lw - 6, 2.5, white, 0) write("TWONK/CARTRIDGES FOLDER: THEY COME HERE BY THEMSELVES", BX, BY + 226, lw - 6, 2, tint(white, 0.7), 0) end
  end
  if shelf == "built" and button("SURPRISE ME", BX + cw, BY + 64 + 8 * 47, lw - cw - 6, 42, yellow) then
    local n = floor(share(frame + now * 0.37) * 1056) % 1056
    choose(n) param.set("bank", n // 32)
    return
  end
  for i = 0, 31 do
    local name = param.text("name" .. i)
    if cell1(name, rx + i // 8 * vw, BY + i % 8 * vh, vw - 6, vh - 6, hues[i // 8 + 1], now == bank * 32 + i and not called, 3) then choose(bank * 32 + i) end
  end
end

-- the two wheels: PITCH springs back, MOD stays
local function wheel(id, x, y, w, h, c, spring)
  if tap(x, y, w, h) then grab = { id = id, x = px, y = py, value = param.get(id), moved = false } end
  if held(id) then
    param.set(id, max(spring and -1 or 0, min(1, grab.value - (py - grab.y) / s / (h * (spring and 0.4 or 0.8)))))
  elseif spring and param.get(id) ~= 0 then param.set(id, 0) end
  local v = param.get(id)
  rect(x, y, w, h, { colour = "#05050f", fill = true })
  for i = 0, 8 do   -- its ribs, turning with it
    local to = (i / 9 - v * 0.5) % 1
    rect(x + 5, y + 4 + to * (h - 12), w - 10, 4, { colour = tint(c, 0.15 + 0.5 * (1 - abs(2 * to - 1))), fill = true })
  end
  local to = spring and 0.5 - v * 0.42 or 0.92 - v * 0.84
  rect(x + 3, y + to * h - 5, w - 6, 10, { colour = white, fill = true, glow = 6 })
  rect(x, y, w, h, { colour = tint(c, 0.8), thick = 2 })
end

local tabs = { { "play", "PLAY", red }, { "operators", "OPERATOR", violet }, { "lfo", "LFO", yellow }, { "voices", "VOICES", green }, { "setup", "SETUP", cyan } }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  local under = core.under()   -- the page's own keys are under the panel: not here too
  begin(w, h, W, under and 604 or H)
  refresh()
  heat = max(min(1, meter.get("heat")), heat * 0.9)
  shake = shake * 0.88
  sky(w, h, 0.6 * heat, { cyan, violet, pink, green })
  title("DEXED", 22, 34, 230, 8, heat + shake)
  write("SIX OPERATORS, NO MENUS", 22, 76, 230, 2, tint(cyan, 0.9), -1)

  -- the voice
  local p, turned = pick("program"), 0
  for _, id in ipairs(sounds()) do if changed(id) or id:find("%.on$") and param.get(id) < 0.5 then turned = turned + 1 end end
  if button("<", 262, 10, 60, 80, red) then choose((p + (p < 1056 and 1055 or -1)) % (p < 1056 and 1056 or 2592)) param.set("bank", pick("program") // 32) end
  if button(">", 716, 10, 60, 80, red) then choose(p < 1056 and (p + 1) % 1056 or min(2591, p + 1)) param.set("bank", pick("program") // 32) end
  if tap(328, 10, 382, 80) then picking, open = false, "voices" param.set("bank", p // 32) end
  rect(328, 10, 382, 80, { colour = "#14040a", fill = true })
  rect(328, 10, 382, 80, { colour = tint(red, 0.8), thick = 2 })
  local name, tear = called or param.text("program"), shake > 0.05 and floor(shake * 18 * (share(frame % 13) - 0.4)) or 0
  write(name, 340 - 3 - tear, 40, 358, 5, tint(cyan, 0.5), -1) write(name, 340 + 3 + tear, 42, 358, 5, tint(pink, 0.6), -1) write(name, 340, 40, 358, 5, red, -1, 10)
  local below = frame - saidAt < 150 and said or (called and "MINE" or p < 1056 and (p < 32 and "DEXED " or "SYNPREZ " .. p // 32 .. ", ") .. p % 32 + 1 or "CARTRIDGE, " .. p % 32 + 1) .. (turned > 0 and ". " .. turned .. " TURNED" or "")
  write(below, 340, 74, 358, 2, tint(turned > 0 and yellow or white, 0.9), -1)
  if turned > 0 and button("AS IT WAS", 782, 52, 150, 38, yellow) then back() shake = 0.5 end
  if button("KEEP", 782, 10, 150, 38, green) then picking, open, shelf, naming = false, "voices", "mine", { text = called or param.text("program") } end
  for i, t in ipairs(tabs) do
    local x, on = 944 + (i - 1) * 136, open == t[1]
    if tap(x, 10, 130, 50) and open ~= t[1] then picking, naming = false, nil end
    if tap(x, 10, 130, 50) then open = t[1] end
    box(x, 10, 130, 50, t[3], on)
    write(t[2], x + 4, 36, 122, 2.5, on and white or t[3], 0, on and 5 or 0)
  end
  ladder("out", "OUT", 944, 70, 674, pink)

  if picking then pickAlgorithm() else pages[open]() end

  -- the wheels and the keys
  local y = 604
  if not under then
    wheel("wheel.pitch", BX, y, 52, 128, cyan, true)
    wheel("wheel.mod", BX + 60, y, 52, 128, yellow, false)
    keyboard(BX + 124, y, 1130, 128)
    readout(BX + 1268, y, 336, 128, red, "TOUCH SOMETHING")
  end
  if shake > 0.1 then   -- another voice: the picture slips
    for i = 1, floor(shake * 9) do
      rect(W * share(frame + i * 7), H * share(frame * 3 + i), 260 * share(i + frame * 5), 3 + 9 * share(i), { colour = tint(({ cyan, pink, white })[i % 3 + 1], 0.35 * shake), fill = true })
    end
  end
  scanlines(w, h)
end
