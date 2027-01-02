-- OPENFILTER's panel, on the rack kit (src/CELLS/runtime/rack.lua): one large curve, the filters' own, with the sound
-- behind it. A tap on it makes a band there, a drag moves one, a second finger while it is held makes it wider or
-- narrower, two quick taps on it take it away. Under it the sixteen bands, and three pages for the one in hand.

local N = 16
local SHAPES = { "BELL", "LO SHELF", "HI SHELF", "LO CUT", "HI CUT", "NOTCH", "BANDPASS", "TILT", "F. TILT", "ALLPASS" }
local COLOURS = { hot, cyan, yellow, green, orange, violet, "#7fd4ff", red }
local BELL, LOWSHELF, HIGHSHELF, LOWCUT, HIGHCUT, TILT, FLATTILT = 0, 1, 2, 3, 4, 7, 8
local page = "BAND"
local range = 12                       -- dB from the middle to the edge
local hold = nil                       -- the band dragged: { b, x, y, freq, gain, q, apart }
local tapped = { b = 0, at = -100 }

local function colourOf(b) return COLOURS[(b - 1) % #COLOURS + 1] end
local function id(b, what) return "b" .. b .. "." .. what end
local function mine() return max(1, min(N, at("band"))) end
local function hasGain(shape) return shape <= HIGHSHELF or shape == TILT or shape == FLATTILT end
local function canMove(shape) return shape <= HIGHSHELF or shape == TILT end
local function take(b) if at("band") ~= b then param.set("band", b) end end
local function gainOf(b) return hasGain(at(id(b, "shape"))) and param.at(id(b, "gain")) * param.at("scale") / 100 or 0 end
local OWN = { "freq", "gain", "q", "shape", "slope", "place", "dynamic", "range", "threshold", "ratio", "knee", "attack", "release", "auto", "trigger", "key", "mode" }
local function free(b)                 -- given back as it was before it was used
  for _, what in ipairs(OWN) do letGo(id(b, what)) end
  param.set(id(b, "on"), 0)
  if at("listen") == b then param.set("listen", 0) end
end
local function firstFree() for b = 1, N do if at(id(b, "on")) == 0 then return b end end end
local Q0707 = log(0.70710678 / 0.1) / log(400)
-- a new one: at the ends a cut, beside them a shelf, else a bell
local function make(b, t, gain)
  local shape = t < 0.05 and LOWCUT or t < 0.14 and LOWSHELF or t > 0.95 and HIGHCUT or t > 0.86 and HIGHSHELF or BELL
  for _, what in ipairs(OWN) do letGo(id(b, what)) end
  param.set(id(b, "shape"), shape)
  param.set(id(b, "freq"), max(0, min(1, t)))
  if hasGain(shape) then param.set(id(b, "gain"), max(-30, min(30, gain))) else param.set(id(b, "q"), Q0707) end
  param.set(id(b, "on"), 1)
  take(b)
end

-- the curves: their points as lines, made again only when there is a new one
local rows, lines = { {}, {}, {}, {}, {}, {} }, {}
local function lineOf(trace_, from, count, x, y, w, h, step, key)
  local kept = lines[key]
  local stamp = table.concat({ meter.get("curve"), x, y, w, h, s, range }, ":")
  if kept and kept.stamp == stamp then return kept.points end
  local t = trace.get(trace_, rows[trace_])
  if not t or #t < from + count then return kept and kept.points end
  local p, zero, k = {}, y + h / 2, h / 2 / range
  for i = 1, count, step do
    local v = t[from + i]
    for j = 1, step - 1 do local o = t[from + i + j]; if o and abs(o) > abs(v) then v = o end end
    p[#p + 1] = ox + (x + w * (i - 1) / (count - 1)) * s
    p[#p + 1] = oy + max(y + 2, min(y + h - 2, zero - v * k)) * s
  end
  lines[key] = { stamp = stamp, points = p }
  return p
end
local function trail(points, c, thick, glow, shade, base, dx, dy)
  if points then draw.path(points, { colour = c, thick = max(1, thick * s), glow = (glow or 0) * s, shade = shade, base = shade and oy + base * s or nil, x = (dx or 0) * s, y = (dy or 0) * s }) end
end
local spectrum, heights = {}, { {}, {} }
local function sound(x, y, w, h, step)   -- before in grey, after in violet
  local t = trace.get(5, spectrum)
  if not t or #t < 512 then return end
  for k = 1, 2 do
    local p, any = heights[k], false
    local n = 0
    for i = 1, 256, step do
      local v = t[(k - 1) * 256 + i]
      any = any or v > -89
      p[n + 1], p[n + 2] = x + w * (i - 1) / 255, y + h - 1 - max(0, min(1, (v + 90) / 90)) * (h - 4)
      n = n + 2
    end
    for i = n + 1, #p do p[i] = nil end
    if any then path(p, tint(k == 1 and white or violet, k == 1 and 0.28 or 0.75), k == 1 and 1 or 2, 0, y + h - 1, tint(k == 1 and white or violet, k == 1 and 0.05 or 0.16)) end
  end
end

local function grid(x, y, w, h, large)
  frameOf(x, y, w, h, violet)
  draw.keep("grid" .. x .. ":" .. range, function()
    for _, f in ipairs({ 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) do
      local gx, main = x + w * log(f / 20, 10) / 3, f == 100 or f == 1000 or f == 10000
      line(gx, y + 2, gx, y + h - 2, tint(violet, main and 0.45 or 0.20), 1)
      if main or large then write(f >= 1000 and f // 1000 .. "K" or tostring(f), gx + 5, y + h - 11, 70, 2, tint(grey, 0.9), -1) end
    end
    local dB = range == 30 and 10 or range / 2
    for k = -2, 2 do
      local gy = y + h / 2 - k * dB / range * h / 2
      line(x + 2, gy, x + w - 2, gy, tint(white, k == 0 and 0.38 or 0.11), 1)
      if k ~= 0 and large then write(string.format("%+d", floor(k * dB)), x + w - 52, gy + (k == 2 and 11 or -9), 46, 2, tint(grey, 0.9), 1) end
    end
  end)
end

-- the curve at x..x+w, and all that is done with it; `large`: in the full view
local function curve(x, y, w, h, large)
  local zero, k = y + h / 2, h / 2 / range
  local function nodeAt(b) return x + w * param.at(id(b, "freq")), max(y + 8, min(y + h - 8, zero - gainOf(b) * k)) end
  -- what the finger does
  local busy = hold and held("curve")   -- a band is held: another finger here is for its width
  if not busy and tap(x, y, w, h) and not (large and over(x + 8, y + 8, 96, 34)) then
    local fx, fy = (px - ox) / s, (py - oy) / s
    local near, least = nil, large and 38 or 30
    for b = 1, N do
      if at(id(b, "on")) > 0 then
        local nx, ny = nodeAt(b)
        local d = sqrt((nx - fx) ^ 2 + (ny - fy) ^ 2) - (b == mine() and 6 or 0)
        if d < least then near, least = b, d end
      end
    end
    if near and tapped.b == near and frame - tapped.at < 22 then
      free(near)
      hold, tapped.at = nil, -100
    else
      if not near then
        near = firstFree()
        if near then make(near, (fx - x) / w, (zero - fy) / k) end
      end
      if near then
        take(near)
        tapped.b, tapped.at = near, frame
        hold = { b = near, x = px, y = py, freq = param.at(id(near, "freq")), gain = param.at(id(near, "gain")), q = param.at(id(near, "q")), large = large }
        grab = { id = "curve", x = px, y = py, value = 0, moved = false }
        touched = id(near, "freq")
      end
    end
  end
  if hold and not held("curve") then hold = nil; for b = 1, N do if at(id(b, "on")) > 0 and abs(gainOf(b)) > range then range = 30 end end end
  if hold and hold.large == large then
    local b, dx, dy = hold.b, (px - hold.x) / s, (py - hold.y) / s
    local other
    for i, t in ipairs(hands.touches) do   -- one on the curve that holds nothing else
      if i ~= hands.at and not hands.grabs[t[1]] and t[2] >= ox + x * s and t[2] < ox + (x + w) * s and t[3] >= oy + y * s and t[3] < oy + (y + h) * s then other = other or t end
    end
    if other then                      -- a second finger: the further off, the wider
      local apart = max(20, sqrt((other[2] - px) ^ 2 + (other[3] - py) ^ 2) / s)
      if not hold.apart then hold.apart, hold.q = apart, param.at(id(b, "q")) end
      place(id(b, "q"), hold.q - log(apart / hold.apart) / log(400) * 1.6)
      hold.moved, touched = true, id(b, "q")
    elseif hold.moved or abs(dx) + abs(dy) > 5 then
      if hold.apart then hold.apart, hold.x, hold.y, hold.freq, hold.gain, dx, dy = nil, px, py, param.at(id(b, "freq")), param.at(id(b, "gain")), 0, 0 end
      hold.moved, tapped.at = true, -100
      place(id(b, "freq"), hold.freq + dx / w)
      if hasGain(at(id(b, "shape"))) then
        local scale = param.at("scale") / 100
        param.set(id(b, "gain"), max(-30, min(30, hold.gain - dy / k / (abs(scale) < 0.1 and 1 or scale))))
      else place(id(b, "q"), hold.q - dy / h) end
    end
  end

  grid(x, y, w, h, large)
  sound(x + 2, y, w - 4, h, large and 1 or 3)
  local b, step = mine(), large and 1 or 4
  local c = colourOf(b)
  local used = at(id(b, "on")) > 0
  local moving = at(id(b, "dynamic")) > 0 and canMove(at(id(b, "shape")))
  if used then
    local own = lineOf(6, 0, 256, x, y, w, h, large and 1 or 2, "own" .. w)
    if moving then trail(lineOf(6, 256, 256, x, y, w, h, large and 1 or 2, "end" .. w), tint(c, 0.7), 1.5, 0, tint(c, 0.10), zero) end
    trail(own, tint(c, 0.55), 1.5, 0, tint(c, 0.16), zero)
  end
  -- the whole: torn a little to both sides by how loud it is
  local tear = 3 + 4 * level("out") + (share(frame // 4 + 7) > 0.96 and 8 or 0)
  local split, thick = floor(meter.get("split") + 0.5), large and 4 or 3
  local pairs_ = split == 0 and { { 1, white } } or split == 1 and { { 1, orange }, { 2, cyan } } or split == 2 and { { 3, yellow }, { 4, green } } or { { 1, orange }, { 2, cyan }, { 3, yellow }, { 4, green } }
  for _, q in ipairs(pairs_) do
    local p = lineOf(q[1], 0, 512, x, y, w, h, step, q[1] .. ":" .. w)
    if split == 0 then
      trail(p, tint(cyan, 0.65), thick * 0.7, 0, nil, nil, -tear, 0)
      trail(p, tint(hot, 0.75), thick * 0.7, 0, nil, nil, tear, 1)
    end
    trail(p, q[2], thick, 9)
  end
  if split > 0 and large then
    local names = { "LEFT", "RIGHT", "MID", "SIDE" }
    for i, q in ipairs(pairs_) do write(names[q[1]], x + 120 + i * 78, y + 24, 74, 2, q[2], -1) end
  end
  -- the bands, square, with their numbers; what moves shows how far
  for n = 1, N do
    local state = at(id(n, "on"))
    if state > 0 then
      local nx, ny = nodeAt(n)
      local nc, r = state == 2 and grey or colourOf(n), (large and 15 or 12) + (n == b and 3 or 0)
      local dyn = state == 1 and meter.get("dynamic" .. n) or 0
      if abs(dyn) > 0.05 then
        local to = max(y + 4, min(y + h - 4, ny - dyn * k))
        rect(nx - 3, min(ny, to), 6, abs(to - ny), { colour = nc, fill = true, glow = 8 })
        rect(nx - 13, to - 2, 26, 4, { colour = white, fill = true })
      end
      rect(nx - r, ny - r, 2 * r, 2 * r, { colour = n == b and nc or coal, fill = true, glow = n == b and 12 or 0 })
      rect(nx - r, ny - r, 2 * r, 2 * r, { colour = n == b and white or nc, thick = 2 })
      write(tostring(n), nx - r, ny, 2 * r, large and 2.5 or 2, n == b and coal or nc, 0)
    end
  end
  if large then                        -- how far up and down it shows
    rect(x + 8, y + 8, 96, 34, { colour = tint(coal, 0.85), fill = true })
    rect(x + 8, y + 8, 96, 34, { colour = tint(violet, 0.9), thick = 1.5 })
    write(range .. " DB", x + 10, y + 26, 92, 2.5, white, 0)
    if tap(x + 8, y + 8, 96, 34) then range = range == 6 and 12 or range == 12 and 30 or 6 end
  end
  local any = false
  for n = 1, N do any = any or at(id(n, "on")) > 0 end
  if not any then write("TAP HERE FOR A BAND", x, y + h * 0.30, w, large and 5 or 3, tint(hot, 0.65 + 0.35 * sin(frame / 14)), 0, 6) end
end

-- a shape's picture, in the box x, y, w, h
local PICTURES = {
  { 0, .5, .3, .5, .4, .4, .5, .05, .6, .4, .7, .5, 1, .5 }, { 0, .1, .35, .1, .6, .7, 1, .7 }, { 0, .7, .4, .7, .65, .1, 1, .1 },
  { 0, 1, .3, .2, .4, .15, 1, .15 }, { 0, .15, .6, .15, .7, .2, 1, 1 }, { 0, .15, .4, .15, .47, .3, .5, 1, .53, .3, .6, .15, 1, .15 },
  { 0, 1, .4, .3, .5, .05, .6, .3, 1, 1 }, { 0, .85, .35, .85, .65, .15, 1, .15 }, { 0, .95, 1, .05 }, { 0, .5, .2, .5, .35, .1, .65, .9, .8, .5, 1, .5 } }
local function picture(shape, x, y, w, h, c, thick)
  local p, t = PICTURES[shape + 1], {}
  for i = 1, #p, 2 do t[i], t[i + 1] = x + p[i] * w, y + p[i + 1] * h end
  path(t, c, thick or 2)
end
local function key(text, x, y, w, h, c, lit)
  rect(x + 2, y + 2, w - 4, h - 4, { colour = lit and tint(c, 0.92) or "#1d1a24", fill = true, round = 3 * s, glow = lit and 7 or 0 })
  rect(x + 2, y + 2, w - 4, h - 4, { colour = lit and white or "#55505f", thick = 1.5, round = 3 * s })
  if text ~= "" then write(text, x + 4, y + h / 2, w - 8, 2, lit and coal or white, 0) end
  return tap(x, y, w, h)
end

-- the pitches that stick out: hardly any does by the 16 dB that the threshold starts with
local function spectral(b) if at(id(b, "dynamic")) == 2 and param.at(id(b, "threshold")) == infoOf(id(b, "threshold")).default then param.set(id(b, "threshold"), -67.5) end end

-- the sixteen: a tap takes one in hand; a free one in hand is put on the curve with ADD
local function chips(x, y, w, h)
  local each, b = w / N, mine()
  for n = 1, N do
    local cx, state = x + (n - 1) * each, at(id(n, "on"))
    local c, lit = state == 1 and colourOf(n) or grey, n == b
    if tap(cx, y, each, h) then take(n) touched = id(n, "freq") end
    rect(cx + 2, y, each - 4, h, { colour = lit and tint(c, 0.85) or tint(c, state > 0 and 0.16 or 0.04), fill = true, glow = lit and 8 or 0 })
    rect(cx + 2, y, each - 4, h, { colour = lit and white or tint(c, state > 0 and 0.8 or 0.3), thick = 1.5 })
    write(tostring(n), cx + 8, y + h / 2, 32, 2.5, lit and coal or tint(c, state > 0 and 1 or 0.6), -1)
    if state > 0 then picture(at(id(n, "shape")), cx + 46, y + 8, each - 60, h - 16, lit and coal or c) end
  end
end

local function onOff(b, x, y, w)       -- ON, LISTEN, and away with it
  local state = at(id(b, "on"))
  local c = colourOf(b)
  if state == 0 then
    if key("ADD", x, y, w, 100, c, true) then make(b, infoOf(id(b, "freq")).default, 0) end
    write("BAND " .. b, x, y + 126, w, 2, grey, 0) write("IS FREE", x, y + 144, w, 2, grey, 0)
    return
  end
  if key(state == 1 and "ON" or "OFF", x, y, w, 48, c, state == 1) then param.set(id(b, "on"), state == 1 and 2 or 1) end
  local heard = at("listen") == b
  if key("LISTEN", x, y + 54, w, 48, yellow, heard) then param.set("listen", heard and 0 or b) end
  if key("REMOVE", x, y + 108, w, 48, red, false) then free(b) end
end
local function shapes(b, x, y, w, h)
  local v, each, tall = at(id(b, "shape")), w / 5, h / 2
  for i = 0, 9 do
    local kx, ky, lit = x + i % 5 * each, y + i // 5 * tall, v == i
    if key("", kx, ky, each, tall, colourOf(b), lit) then
      local cut = i == LOWCUT or i == HIGHCUT       -- a cut without a hump of its own, a bell as it comes
      if cut and abs(param.at(id(b, "q")) - infoOf(id(b, "q")).default) < 0.001 then param.set(id(b, "q"), Q0707)
      elseif not cut and abs(param.at(id(b, "q")) - Q0707) < 0.001 then letGo(id(b, "q")) end
      param.set(id(b, "shape"), i) touched = id(b, "shape")
    end
    picture(i, kx + 16, ky + 10, each - 32, tall - 42, lit and coal or colourOf(b), 2.5)
    write(SHAPES[i + 1], kx + 4, ky + tall - 16, each - 8, 2, lit and coal or white, 0)
  end
end
local WALLS = { "6", "12", "18", "24", "30", "36", "48", "72", "96", "WALL" }

local pages = {
  BAND = function(b, x, y)
    local c, shape = colourOf(b), at(id(b, "shape"))
    shapes(b, x, y, 560, 156)
    row({ id(b, "freq"), id(b, "gain"), id(b, "q") }, x + 660, y + 76, 146, 46, { c, hasGain(shape) and c or grey, shape == FLATTILT and grey or c }, { "FREQ", "GAIN", "Q" })
    keys(id(b, "slope"), x + 1016, y + 16, 60, 40, shape == FLATTILT and grey or c, WALLS, "SLOPE, DB PER OCTAVE", 5)
    keys(id(b, "place"), x + 1016, y + 118, 80, 40, c, { "STEREO", "LEFT", "RIGHT", "MID", "SIDE" }, "")
  end,
  DYNAMICS = function(b, x, y)
    local c, on = colourOf(b), at(id(b, "dynamic"))
    local idle = on == 0 or not canMove(at(id(b, "shape")))
    local was = at(id(b, "dynamic"))
    keys(id(b, "dynamic"), x, y + 16, 126, 48, c, nil, "THE BAND STANDS, MOVES, OR EACH PITCH IN IT")
    if at(id(b, "dynamic")) ~= was then spectral(b) end
    keys(id(b, "trigger"), x, y + 100, 92, 48, idle and grey or c, nil, "ACTS WHEN IT IS")
    keys(id(b, "auto"), x + 196, y + 100, 92, 48, idle and grey or c, nil, "THRESHOLD")
    for i, what in ipairs({ "range", "threshold", "ratio", "knee", "attack", "release" }) do
      kn(id(b, what), x + 474 + (i - 1) * 124, y + 76, 40, c, what:upper(), idle)
    end
    keys(id(b, "key"), x + 1172, y + 16, 118, 48, idle and grey or c, { "OWN", "SIDECHAIN" }, "LISTENS TO")
    keys(id(b, "mode"), x + 1172, y + 100, 118, 48, on == 2 and c or grey, nil, "SPECTRAL GOES BY")
  end,
  UNIT = function(_, x, y)
    keys("quality", x, y + 16, 134, 48, cyan, nil, "QUALITY")
    keys("length", x, y + 100, 90, 48, at("quality") == 2 and cyan or grey, { "LOW", "MED", "HIGH", "V.HIGH", "MAX" }, "LINEAR: HOW FINE")
    keys("lookahead", x + 480, y + 16, 80, 48, cyan, nil, "LOOKAHEAD")
    keys("level", x + 480, y + 100, 106, 48, green, nil, "AUTO LEVEL")
    row({ "scale", "output", "balance" }, x + 920, y + 76, 146, 44, { yellow, white, white })
    flip("invert", x + 1300, y + 16, 86, 48, red, "INVERT")
    flip("delta", x + 1300, y + 100, 86, 48, yellow, "DELTA")
  end }

local function running()               -- how it runs, and what that costs
  local d = meter.get("delay")
  return ({ "ZERO DELAY", "NATURAL", "LINEAR" })[at("quality") + 1], string.format(d < 10 and "%.1f MS" or "%.0f MS", d), string.format("%.0f %%", meter.get("load"))
end
local function summary(b)
  local heard = at("listen")
  if heard > 0 then return "LISTENING TO BAND " .. heard .. " ALONE" end
  if at(id(b, "on")) == 0 then return "BAND " .. b .. " FREE" end
  local shape = at(id(b, "shape"))
  return b .. " " .. SHAPES[shape + 1] .. " " .. param.text(id(b, "freq")) .. (hasGain(shape) and " " .. param.text(id(b, "gain")) or "")
end

function onRack(w, h)
  front(w, h, hot, "pins", function()
    camo(331, 0, 0, 380, 250, "#7a1c58", 1, 0.46)
    logo("OPENFILTER", 24, 44, 292, 62, "ghost", hot, cyan)
    tag("DYNAMIC EQUALIZER", 26, 122, 240, 14, white)
    local how, delay, load = running()
    lcd(30, 152, 280, 66, "void", { how, delay .. "  " .. load }, 3)
    curve(344, 34, 830, 192, false)
    local b = mine()
    local c, shape = colourOf(b), at(id(b, "shape"))
    picks("band", 1200, 48, 128, 40, c, "BAND")
    local state = at(id(b, "on"))
    if key(state == 0 and "ADD" or state == 1 and "ON" or "OFF", 1198, 100, 132, 44, c, state == 1) then
      if state == 0 then make(b, infoOf(id(b, "freq")).default, 0) else param.set(id(b, "on"), state == 1 and 2 or 1) end
    end
    local moves = at(id(b, "dynamic"))
    if key(({ "STILL", "DYNAMIC", "SPECTRAL" })[moves + 1], 1198, 152, 132, 44, c, moves > 0) then param.set(id(b, "dynamic"), (moves + 1) % 3) spectral(b) end
    row({ id(b, "freq"), id(b, "gain"), id(b, "q") }, 1384, 120, 92, 33, { c, hasGain(shape) and c or grey, c }, { "FREQ", "GAIN", "Q" })
  end)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, RW, FH)
  plate(FH, hot, "none")
  camo(331, 0, 0, 560, 104, "#7a1c58", 1, 0.40)
  camo(334, RW - 670, FH - 20, 620, 20, "#7a1c58", -1, 0.40)
  logo("OPENFILTER", 26, 16, 440, 56, "ghost", hot, cyan)
  tag("SIXTEEN BANDS THAT CAN MOVE", 30, 82, 420, 13, white)
  local b = mine()
  local how, delay, load = running()
  lcd(560, 20, 560, 70, "void", { summary(b), touchedLine("TAP THE CURVE") }, 3)
  lcd(1150, 20, 330, 70, meter.get("load") > 60 and "rose" or "void", { how, delay .. "  LOAD " .. load }, 3)
  levels(14, 74)
  curve(24, 114, RW - 48, 384, true)
  chips(24, 510, RW - 48, 38)
  for i, name in ipairs({ "BAND", "DYNAMICS", "UNIT" }) do
    if key(name, 24, 574 + (i - 1) * 54, 124, 50, hot, page == name) then page = name end
  end
  pages[page](b, 172, 578)
  if page ~= "UNIT" then onOff(b, RW - 144, 574, 120) end
end
