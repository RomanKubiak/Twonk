-- CHORUZ's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. The middle is a patch bay:
-- the two trackers' jacks at the left, the four knobs' at the right, and the cables that hang between them. A cable is
-- pulled from one to the other, or a tap on a knob's jack goes through NONE, DYN and PITCH.

local heard, delays = {}, {}
local COLUMNS = 160
local dynC, pitchC = hot, cyan
local cableC = { [1] = dynC, [2] = pitchC }
local TO = { "mix", "rate", "depth", "feedback" }

-- one row of a trace as a line, lo at the foot; what is under lo is a gap
local function trail(t, r, x, y, w, h, lo, hi, c, thick, shade)
  if not t or #t < 3 * COLUMNS then return end
  local points = {}
  local function flush() if #points >= 4 then path(points, c, thick, 5, shade and y + h - 3, shade) end points = {} end
  for k = 1, COLUMNS, w < 300 and 2 or 1 do
    local v = t[r * COLUMNS + k]
    if v < lo - 0.01 then flush()
    else
      points[#points + 1] = x + 3 + (w - 6) * (k - 1) / (COLUMNS - 1)
      points[#points + 1] = y + h - 4 - (h - 8) * min(1, (v - lo) / (hi - lo))
    end
  end
  flush()
end

-- the voices' delays going by: longer is higher
local WINDOW = { [0] = { 5, 27 }, { 8, 32 }, { 0.1, 8 } }
local function motion(x, y, w, h)
  frameOf(x, y, w, h, green)
  local t, win = trace.get(2, delays), WINDOW[at("algorithm")]
  for v, c in ipairs({ violet, yellow, green }) do trail(t, 3 - v, x, y, w, h, win[1], win[2], c, 3) end
end
-- what DYN hears: the loudness, the threshold across it, the CV it makes of it
local function loudness(x, y, w, h)
  frameOf(x, y, w, h, dynC)
  local t = trace.get(1, heard)
  trail(t, 0, x, y, w, h, 0, 1, tint(white, 0.75), 2, tint(white, 0.10))
  trail(t, 1, x, y, w, h, 0, 1, dynC, 3, tint(dynC, 0.20))
  local ty = y + h - 4 - (h - 8) * param.at("threshold")
  line(x, ty, x + w, ty, yellow, 2)
end
local NOTES = { [0] = "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local function nameOfNote(n) n = floor(n + 0.5) return NOTES[n % 12] .. (n // 12 - 1) end
-- what PITCH hears: its CV, nothing in the middle; the note, or how bright it is
local function tune(x, y, w, h)
  frameOf(x, y, w, h, pitchC)
  line(x, y + h / 2, x + w, y + h / 2, tint(white, 0.25), 1)
  trail(trace.get(1, heard), 2, x, y, w, h, -1, 1, pitchC, 3)
  local n = meter.get("note")
  write(at("pitchmode") == 1 and floor(meter.get("highs") * 100 + 0.5) .. "%" or n > 0 and nameOfNote(n) or "--", x + 10, y + 20, w - 20, 3, white, 1, 4)
end

local function jack(x, y, r, c, on)
  draw.circle(ox + x * s, oy + y * s, r * s, { colour = on and c or "#77747f", fill = true })
  draw.circle(ox + x * s, oy + y * s, r * 0.72 * s, { colour = "#16141b", fill = true })
  draw.circle(ox + x * s, oy + y * s, r * 0.42 * s, { colour = on and white or "#000000", fill = true })
end
-- a cable hangs: a parabola between its two ends; what runs in it makes it glow
local function cable(x1, y1, x2, y2, c, cv)
  local points, sag = {}, 16 + abs(x2 - x1) * 0.10
  for i = 0, 14 do
    local t = i / 14
    points[#points + 1] = x1 + (x2 - x1) * t
    points[#points + 1] = y1 + (y2 - y1) * t + sag * 4 * t * (1 - t)
  end
  path(points, "#000000", 11)
  path(points, c, 5, 2 + 12 * abs(cv))
end
local pulled, lastX, lastY = nil, 0, 0   -- the tracker a cable is being pulled from
local function bay(x, y, w, h, small)
  frameOf(x, y, w, h, violet)
  local t = trace.get(1, heard)
  local cv = { t and #t >= 3 * COLUMNS and t[2 * COLUMNS] or 0, t and #t >= 3 * COLUMNS and t[3 * COLUMNS] or 0 }
  local r = small and 13 or 17
  local fromX, toX, each = x + (small and 34 or 60), small and x + w - 92 or x + w * 0.44, h / 4
  local fromY = { y + h * 0.27, y + h * 0.73 }
  local reach = small and 24 or 34
  for i = 1, 2 do if tap(x, fromY[i] - reach, fromX - x + reach, 2 * reach) then pulled, grab = i, { id = "cable", x = px, y = py, value = 0, moved = false } end end
  local pulling = pulled and held("cable")
  local ex, ey = (px - ox) / s, (py - oy) / s
  local dropped = pulled and not pulling
  if pulling then lastX, lastY = ex, ey end
  local shownAt = {}
  for i, id in ipairs(TO) do
    local jy = y + each * (i - 0.5)
    local to = "to_" .. id
    local inside = lastX >= toX - reach and lastX < toX + reach * 2.4 and lastY >= jy - each / 2 and lastY < jy + each / 2
    if dropped and inside then param.set(to, pulled) touched = to
    elseif tap(toX - reach, jy - each / 2, reach * (small and 4.6 or 3.4), each) then param.set(to, (at(to) + 1) % 3) touched = to end
    shownAt[i] = at(to)
    write(small and id == "feedback" and "FBACK" or string.upper(id), toX + r + 8, jy, small and 66 or 120, 2, cableC[shownAt[i]] or grey, -1)
  end
  if dropped then pulled = nil end
  for i, v in ipairs({ "DYN", "PITCH" }) do
    if not small then write(v, x + 8, fromY[i] - 32, 110, 2.5, cableC[i], -1) end
    jack(fromX, fromY[i], r + 3, cableC[i], true)
  end
  for i in ipairs(TO) do jack(toX, y + each * (i - 0.5), r, cableC[shownAt[i]], shownAt[i] > 0) end
  for i in ipairs(TO) do
    local k = shownAt[i]
    if k > 0 then cable(fromX, fromY[k], toX, y + each * (i - 0.5), cableC[k], cv[k]) end
  end
  if pulling then cable(fromX, fromY[pulled], ex, ey, cableC[pulled], 1) end
  if not small then   -- how far each cable moves its knob: a bar from the middle
    for i, id in ipairs(TO) do
      local by, bx, bw, jy = "by_" .. id, toX + 150, x + w - toX - 166, y + each * (i - 0.5)
      seize(by, bx, jy - each / 2, bw, each)
      if held(by) then local dx = dragged() if dx then place(by, grab.value + dx / bw) end end
      local c, half = cableC[shownAt[i]] or grey, bw / 2
      local v = param.at(by)
      rect(bx, jy - 2, bw, 22, { colour = tint(c, 0.12), fill = true })
      rect(v < 0 and bx + half * (1 + v) or bx + half, jy - 2, max(2, abs(v) * half), 22, { colour = tint(c, 0.9), fill = true })
      rect(bx + half - 1, jy - 6, 2, 30, { colour = white, fill = true })
      write(param.text(by), bx, jy - 13, bw, 2, shownAt[i] > 0 and white or grey, 0)
    end
  end
end

function onRack(w, h)
  front(w, h, cyan, "pins", function()
    camo(132, 0, 0, 420, 250, "#2459c4", 1, 0.44)
    logo("CHORUZ", 24, 40, 300, 84, "ghost", cyan, hot)
    tag("IT MOVES AS YOU PLAY", 26, 136, 260, 15, white)
    keys("algorithm", 26, 180, 92, 40, cyan, { "CHOR", "ENS", "FLAN" }, "")
    motion(356, 44, 250, 172)
    bay(636, 44, 250, 172, true)
    kn("rate", 960, 130, 44, green)
    row({ "depth", "feedback", "threshold" }, 1084, 128, 104, 34, { green, green, dynC })
    row({ "aim", "width" }, 1396, 128, 96, 32, { pitchC, green })
    kn("mix", 1588, 128, 32, white)
  end)
end

local loudest = 0   -- the loudest of the last seconds, for SET LEVEL
local view = { name = "CHORUZ", line = "IT MOVES AS YOU PLAY", seed = 132, style = "ghost", c = cyan, c2 = hot, cam = "#2459c4", lcd = "ice",
  chain = function() return param.text("algorithm") .. "  " .. param.text("rate") end,
  picture = function(x, y, w, h)
    loudest = max(meter.get("peak"), loudest * 0.995)
    local a, b, foot = w * 0.20, w * 0.36, 40
    loudness(x, y, a, h - foot)
    if button("SET LEVEL", x, y + h - foot + 10, a, foot - 12, dynC) and loudest > 1e-3 then   -- the loudest just heard is the top
      param.set("sense", max(-40, min(0, 20 * log(loudest, 10)))) touched = "sense"
    end
    local x2 = x + a + 22
    bay(x2, y, b, h)
    local x3 = x2 + b + 22
    tune(x3, y, a, h - foot)
    if button(at("pitchmode") == 1 and "SET BRIGHT" or "SET NOTE", x3, y + h - foot + 10, a, foot - 12, pitchC) then
      if at("pitchmode") == 1 then param.set("bright", meter.get("highs")) touched = "bright"
      elseif meter.get("note") > 0 then param.set("centre", max(28, min(88, floor(meter.get("note") + 0.5)))) touched = "centre" end
    end
    local x4 = x3 + a + 22
    motion(x4, y, x + w - x4, h)
    local hz = meter.get("hertz")
    write(hz > 0 and string.format(hz < 10 and "%.2f HZ" or "%.0f HZ", hz) or param.get("rate") < 0.004 and at("sync") == 0 and "STILL" or "", x4 + 8, y + 18, 200, 2, white, -1)
  end,
  groups = function()
    local tone, extern = at("pitchmode") == 1, at("cvmode") == 1
    return {
      { { "MOTION", green, { { "algorithm", keys = { "CHOR", "ENS", "FLAN" }, u = 2.4 }, { "shape", keys = true, u = 2.2 }, { "rate" }, { "sync", keys = true, u = 1.5 }, { "depth" }, { "feedback" }, { "width" } } },
        { "CABLES", violet, { { "cvmode", keys = true, u = 1.9, name = "MODE" }, { "extrate", idle = not extern } } },
        { "OUT", white, { { "blend", keys = true, u = 2 }, { "mix" }, { "output" } } } },
      { { "DYN", dynC, { { "threshold" }, { "sense" }, { "release" }, { "dynmode", keys = true, u = 2 }, { "sidechain", keys = { "INT", "EXT" }, u = 1.4 } } },
        { "PITCH", pitchC, { { "pitchmode", keys = true, u = 2.3 }, { "aim" }, { "centre", idle = tone }, { "ramp" }, { "bright", idle = not tone } } },
        { "BENT", orange, { { "wander" }, { "rot" }, { "starve" }, { "hum" }, { "short" } } } } }
  end }
function onDraw(w, h) full(w, h, view) end
