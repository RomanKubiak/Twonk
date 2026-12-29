-- LEX 224's panel, drawn whole with the neon kit and the rack's (src/CELLS/runtime): the remote that stood on the
-- console - a red display over six faders, pages of them behind numbered keys - with both units' programs as
-- keys over it. What each fader is depends on the program (pages.lua). A fader nobody has moved is as the program
-- has it, and dim; two quick taps give it back. See scripture/brain/cells/lex224.md.

local hues = { red, orange, yellow, pink, violet, cyan }
local page, shownFor = 1, -1
local ink, ember = "#ff3048", "#3a0710"
local trail, trailAt = {}, 0        -- the outputs' last levels, for the picture
for i = 1, 120 do trail[i] = { 0, 0, 0, 0 } end

local function ofProgram(n)
  local list = pages[n + 1]
  if shownFor ~= n then
    if shownFor >= 0 then page = min(page, #list) end
    shownFor = n
    for _, p in ipairs(list) do for _, f in ipairs(p) do if f and f[3] then ranges[f[1]] = { 0, f[3], 1 } end end end
  end
  return list
end
-- another program: with its own faders and outputs, not the last one's
local function choose(n)
  for _, id in ipairs(param.list()) do if infoOf(id).follows and changed(id) then letGo(id) end end
  param.set("program", n % #pages)
  touched = nil
end
local function edits()
  local n = 0
  for _, id in ipairs(param.list()) do if changed(id) then n = n + 1 end end
  return n
end

-- one of the remote's faders: its cell of the red display over a long slot with a cap
local function slider(f, x, y, w, h, c)
  local show = 78
  local mid, top, tall = x + w / 2, y + show + 22, h - show - 44
  if not f then
    rect(x + 4, y, w - 8, show, { colour = "#0d0305", fill = true })
    write("--", x, y + 52, w, 3, tint(ink, 0.25), 0)
    rect(mid - 4, top, 8, tall, { colour = "#000000", fill = true, round = 4 })
    rect(mid - 34, top + tall - 12, 68, 24, { colour = "#2a2733", fill = true, round = 3 })
    return
  end
  local id = f[1]
  seize(id, x, y, w, h)
  local mine = held(id)
  if mine then local dx, dy = dragged() if dy then place(id, grab.value - dy / tall) end end
  local own, t = changed(id) or not infoOf(id).follows, shareOf(id)
  rect(x + 4, y, w - 8, show, { colour = "#1a0408", fill = true })
  if mine then rect(x + 4, y, w - 8, show, { colour = tint(ink, 0.14), fill = true }) end
  write(f[2], x + 8, y + 20, w - 16, 2, tint(ink, own and 1 or 0.65), 0)
  write(param.text(id), x + 8, y + 53, w - 16, 4, tint(own and "#ff8f7a" or ink, 1), 0)
  rect(mid - 5, top, 10, tall, { colour = "#000000", fill = true, round = 4 })
  for i = 0, 10 do
    local ty, long = top + tall * i / 10, i % 5 == 0 and 26 or 14
    rect(mid - 18 - long, ty - 1, long, 2, { colour = tint(white, i % 5 == 0 and 0.45 or 0.22), fill = true })
    rect(mid + 18, ty - 1, long, 2, { colour = tint(white, i % 5 == 0 and 0.45 or 0.22), fill = true })
  end
  local cy = top + tall * (1 - t)
  if t > 0.001 then rect(mid - 3, cy, 6, top + tall - cy, { colour = tint(c, own and 0.95 or 0.5), fill = true, glow = own and 7 or 0 }) end
  rect(mid - 38, cy - 15, 76, 30, { colour = "#000000", fill = true, round = 4 })
  rect(mid - 36, cy - 13, 72, 26, { colour = mine and "#5a5268" or "#36313f", fill = true, round = 3 })
  rect(mid - 36, cy - 2, 72, 4, { colour = tint(c, own and 1 or 0.6), fill = true, glow = own and 8 or 0 })
end

-- the four outputs as they came, newest at the right, A nearest
local function outputs(x, y, w, h)
  frameOf(x, y, w, h, cyan)
  trailAt = trailAt % #trail + 1
  local now = trail[trailAt]
  for k, id in ipairs({ "a", "b", "c", "d" }) do now[k] = max(0, min(1, 1 + log(max(meter.get(id), 1e-4), 10) / 3)) end
  local n, lane = #trail, (h - 12) / 4
  local cw = (w - 34) / n
  for k = 1, 4 do
    local base, c = y + 6 + k * lane, ({ pink, violet, cyan, green })[k]
    write(({ "A", "B", "C", "D" })[k], x + 6, base - lane / 2, 14, 2, tint(c, 1), 0)
    local from, was = 0, nil
    for i = 1, n + 1 do       -- alike neighbours as one
      local q = i <= n and trail[(trailAt + i - 1) % n + 1][k] or nil
      local step = q and floor(q * 8 + 0.5)
      if step ~= was then
        if was and was > 0 then
          local tall = was / 8 * (lane - 4)
          rect(x + 26 + from * cw, base - tall, (i - 1 - from) * cw - 1, tall, { colour = tint(c, 0.25 + 0.7 * was / 8), fill = true, glow = was > 6 and 4 or 0 })
        end
        from, was = i - 1, step
      end
    end
  end
end

local function programKeys(x, y, w, h)
  local n, each, tall = at("program"), w / 8, h / 4
  local row, col = 0, 0
  for i = 0, #pages - 1 do
    if i == 6 then row, col = 1, 0 end
    local kx, ky, xl = x + col * each, y + row * tall, i > 5
    local lit, c = i == n, xl and cyan or hot
    if tap(kx, ky, each, tall) then choose(i) lit = true end
    rect(kx + 3, ky + 3, each - 6, tall - 6, { colour = lit and tint(c, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 9 or 0 })
    rect(kx + 3, ky + 3, each - 6, tall - 6, { colour = lit and white or tint(c, 0.4), thick = 1.5, round = 3 * s })
    write(names224[i + 1], kx + 6, ky + tall / 2, each - 12, 2, lit and coal or white, 0)
    col = col + 1
    if col == 8 then row, col = row + 1, 0 end
  end
  write("< 224 V4.4", x + 6 * each + 10, y + tall / 2, 2 * each - 20, 3, hot, -1)
  write("< 224XL V8.21", x + 6 * each + 10, y + 3.5 * tall, 2 * each - 20, 3, cyan, -1)
end

function onRack(w, h)
  local n = at("program")
  local list = ofProgram(n)
  front(w, h, ink, "foot", function()
    camo(224, 0, 126, 400, 100, hot, 1, 0.40)
    logo("LEX224", 24, 38, 330, 78, "split", ink, cyan)
    tag("DIGITAL REVERBERATOR", 26, 130, 330, 15, white)
    pill(n < 6 and "224 V4.4" or "224XL V8.21", 26, 176, 170)
    lcd(396, 54, 430, 84, "rose", { string.format("%02d %s", n + 1, names224[n + 1]), touched and touchedLine("") or edits() > 0 and edits() .. " MOVED" or "AS THE PROGRAM" }, 3.4)
    for i, t in ipairs({ "<", ">" }) do
      if button(t, 394 + (i - 1) * 90, 164, 82, 60, hot) then choose(n + (i == 1 and -1 or 1)) end
    end
    segments(string.format("%2d", n + 1), 866, 58, 76, red)
    flip("spill", 610, 176, 96, 44, orange, "SPILLOVER")
    flip("motion", 726, 176, 96, 44, green, "MODULATION")
    local first = {}
    for _, p in ipairs(list) do for _, f in ipairs(p) do if f and #first < 4 and (n > 5 or #first < 2 or f[1] == "treble" or f[1] == "predelay") then first[#first + 1] = f end end end
    for i, f in ipairs(first) do kn(f[1], 1046 + (i - 1) * 102, 130, 34, hues[i], f[2]) end
    kn("space", 1462, 130, 34, cyan)
    kn("mix", 1566, 130, 37, white)
  end)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  local n = at("program")
  local list = ofProgram(n)
  begin(w, h, RW, FH)
  plate(FH, ink, "none")
  camo(224, 0, 0, 560, 122, hot, 1, 0.40)
  camo(227, RW - 670, FH - 28, 620, 28, hot, -1, 0.40)
  logo("LEX224", 26, 20, 400, 62, "split", ink, cyan)
  tag("DIGITAL REVERBERATOR AND ITS REMOTE", 30, 95, 500, 14, white)
  local own = edits()
  lcd(600, 24, 620, 74, "rose", { string.format("%02d %s", n + 1, names224[n + 1]), touchedLine(own > 0 and own .. " MOVED" or "MOVE A FADER") }, 4)
  if own > 0 and button("RESET", 1250, 28, 130, 64, yellow) then choose(n) end
  write("TWONK", 1410, 60, 160, 4, hot, 0, 6)
  levels(16, 84)
  programKeys(24, 122, RW - 48, 168)

  -- the remote: its pages' keys, its display, its faders
  local lx, ly, lw, lh = 24, 302, 1080, 436
  rect(lx, ly, lw, lh, { colour = "#121016", fill = true, round = 8 * s })
  rect(lx, ly, lw, lh, { colour = "#4a4652", thick = 2, round = 8 * s })
  page = min(page, #list)
  for i = 1, 7 do
    local kx, lit = lx + 16 + (i - 1) * 74, i == page
    if list[i] and tap(kx, ly + 10, 68, 44) then page = i lit = true end
    rect(kx, ly + 10, 66, 42, { colour = lit and ink or list[i] and ember or "#17141c", fill = true, round = 3 * s, glow = lit and 9 or 0 })
    write(tostring(i), kx, ly + 31, 66, 4, lit and coal or tint(ink, list[i] and 1 or 0.15), 0)
  end
  write("PAGE", lx + 16 + 7 * 74 + 6, ly + 31, 80, 2, grey, -1)
  local words = {}
  for _, f in ipairs(list[page]) do if f then words[#words + 1] = f[2]:gsub("[ :].*", "") end end
  local seen, line1 = {}, ""
  for _, t in ipairs(words) do if not seen[t] then seen[t] = true line1 = line1 .. (line1 == "" and "" or " ") .. t end end
  write(line1, lx + 640, ly + 31, lw - 656, 2, tint(ink, 0.8), 1)
  rect(lx + 12, ly + 62, lw - 24, 86, { colour = "#000000", fill = true, round = 3 })
  for i = 1, 6 do slider(list[page][i], lx + 16 + (i - 1) * (lw - 32) / 6, ly + 66, (lw - 32) / 6, lh - 72, hues[i]) end

  -- beside it: the outputs, the unit's own, the insert's
  local rx, rw = 1132, RW - 1132 - 30
  outputs(rx, 308, rw, 116)
  local each = rw / 5
  for i, k in ipairs({ { "input", orange }, { "space", cyan }, { "dirt", red }, { "mix", white }, { "level", green } }) do
    kn(k[1], rx + (i - 0.5) * each, 496, 33, k[2])
  end
  local bw = rw / 4
  flip("motion", rx, 596, bw - 10, 40, green, "MODULATION")
  flip("optimize", rx + bw, 596, bw - 10, 40, green, "DECAY OPT")
  flip("filters", rx + 2 * bw, 596, bw - 10, 40, cyan, "FILTERS", { "FIXED", "FOLLOW" })
  if n == 8 then flip("dark", rx + 3 * bw, 596, bw - 10, 40, red, "DARK HALL", { "STABLE", "RUNAWAY" })
  else flip("spill", rx + 3 * bw, 596, bw - 10, 40, orange, "SPILLOVER") end
  keys("out.l", rx, 672, 42, 44, pink, { "A", "B", "C", "D" }, "LEFT FROM")
  keys("out.r", rx + 190, 672, 42, 44, cyan, { "A", "B", "C", "D" }, "RIGHT FROM")
  bar("spill.time", rx + 380, 654, rw - 380, 64, orange, "SPILL")
end
