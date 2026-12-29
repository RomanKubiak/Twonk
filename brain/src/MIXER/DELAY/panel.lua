-- DELAY's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view. The picture is the line
-- itself, now at the left and the past to the right, with the taps standing where they read it.

local TAPS = { hot, cyan, yellow, green }
-- the LFO's shapes, once round
local WAVES = { function(t) return sin(6.283 * t) end, function(t) return 1 - 4 * abs((t + 0.25) % 1 - 0.5) end, function(t) return 2 * t - 1 end,
  function(t) return 1 - 2 * t end, function(t) return t < 0.5 and 1 or -1 end, function(t) return sin(9 * t) * cos(5 * t + 1) end,
  function(t) return share(floor(t * 4) + 3) * 2 - 1 end, function(t) return 0.7 * sin(6.283 * t) + 0.3 * sin(20 * t) end }
local places, past = {}, {}

local function on(t) return at("t" .. t .. "_on") == 1 end

local function timeline(x, y, w, h)
  local big = w > 800
  frameOf(x, y, w, h, cyan)
  local where, held = trace.get(1, places), trace.get(2, past)
  local span = where and where[1] or 0
  local foot, tall = y + h - (big and 26 or 20), h - (big and 34 or 28)
  -- what the line holds, a column at a time, fading as it ages
  local each = big and 2 or 4
  local n = held and #held // each or 0
  local cold = at("freeze") == 1
  for i = 0, n - 1 do
    local peak = 0
    for k = 1, each do peak = max(peak, held[i * each + k]) end
    local high = floor(min(1, sqrt(peak)) * (big and 14 or 9) + 0.5) / (big and 14 or 9)
    if high > 0 then rect(x + 4 + i * (w - 8) / n, foot - high * tall, (w - 8) / n - 2, high * tall, { colour = tint(cold and white or blue, 0.75 - 0.4 * i / n), fill = true }) end
  end
  line(x, foot, x + w, foot, tint(white, 0.5), 1.5)
  -- the taps: as high as they are loud, a flag to the side they are on; along the foot what goes round again
  for t = 1, 4 do
    if on(t) then
      local c, id = TAPS[t], "t" .. t .. "_"
      local far = span > 0 and where[t + 1] / span or 0.1 + 0.8 * shareOf(id .. "time")
      local tx = x + 6 + (w - 12) * min(1, far)
      local top = foot - tall * (0.25 + 0.6 * param.get(id .. "level"))
      local loud = level("tap" .. t)
      line(tx, foot, tx, top, tint(c, 0.6 + 0.4 * loud), big and 4 or 3, 3 + 9 * loud)
      local size, pan = big and 24 or 18, param.get(id .. "pan")
      rect(tx - size / 2, top - size / 2, size, size, { colour = c, fill = true, glow = 5 + 8 * loud })
      write(tostring(t), tx - size / 2, top, size, 2, coal, 0)
      if abs(pan) > 0.02 then rect(pan > 0 and tx + size / 2 or tx - size / 2 + pan * size, top - 3, abs(pan) * size, 6, { colour = white, fill = true }) end
      local round = param.get(id .. "feed") * min(1, param.get("feedback"))
      if round > 0.01 then
        local yy = foot + 2 + t * (big and 4.5 or 3.4)
        line(x + 6, yy, tx, yy, tint(c, 0.2 + 0.8 * round), 2)
        rect(x + 6 + (tx - x - 6) * (1 - frame % 60 / 60), yy - 2.5, 7, 5, { colour = c, fill = true })
      end
    end
  end
  local shown = span >= 1 and string.format("%.1f S", span) or string.format("%d MS", floor(span * 1000 + 0.5))
  if span > 0 then write(shown, x + w - 130, y + 13, 122, 2, grey, 1) end
  if cold then write("FROZEN", x + 10, y + 16, 200, big and 4 or 3, white, -1, 8) end
end

function onRack(w, h)
  front(w, h, cyan, "pins", function()
    camo(41, 0, 0, 420, 250, blue, 1, 0.44)
    logo("DELAY", 24, 30, 300, 88, "ghost", hot, cyan)
    tag("FOUR TAPS / 40 SECONDS", 26, 126, 260, 14, white)
    keys("sync", 26, 176, 74, 40, cyan, nil, "")
    flip("freeze", 186, 176, 136, 40, white, "", { "FREEZE", "FROZEN" })
    timeline(350, 40, 330, 180)
    for t = 1, 4 do
      local x = 742 + (t - 1) * 88
      kn("t" .. t .. "_time", x, 104, 30, TAPS[t], "TAP " .. t, not on(t))
      flip("t" .. t .. "_on", x - 34, 180, 68, 36, TAPS[t], "")
    end
    row({ "time", "feedback", "cross" }, 1102, 124, 88, 31, hot)
    row({ "rate", "depth" }, 1368, 124, 98, 31, cyan)
    row({ "mix" }, 1568, 124, 88, 34, white)
  end)
end

local function tapPanel(t, x, y, w, h)
  local id, c = "t" .. t .. "_", TAPS[t]
  local idle, open = not on(t), at("t" .. t .. "_type") ~= 0
  rect(x, y, w, h, { colour = tint(c, idle and 0.04 or 0.09), fill = true })
  rect(x, y, w, h, { colour = tint(c, idle and 0.35 or 0.9), thick = 2 })
  flip(id .. "on", x + 10, y + 10, 92, 38, c, "", { "TAP " .. t, "TAP " .. t })
  keys(id .. "type", x + 112, y + 10, (w - 122) / 5, 38, c, { "OFF", "LOW", "BAND", "HIGH", "NTCH" }, "")
  local step = w / 4
  row({ id .. "time", id .. "level", id .. "pan", id .. "feed" }, x + step / 2, y + 118, step, 30, c)
  kn(id .. "cutoff", x + step / 2, y + 236, 30, c, nil, not open)
  kn(id .. "reso", x + step * 1.5, y + 236, 30, c, nil, not open)
  kn(id .. "mod", x + step * 2.5, y + 236, 30, c, nil, param.get("depth") == 0)
  local loud = level("tap" .. t)
  for i = 0, 11 do
    rect(x + step * 3 + 16, y + 196 + (11 - i) * 7.5, step - 34, 5, { colour = tint(i > 9 and red or c, i < floor(loud * 12 + 0.5) and 1 or 0.14), fill = true })
  end
end

function onDraw(w, h)
  begin(w, h, RW, FH)
  plate(FH, cyan, "none")
  camo(41, 0, 0, 560, 126, blue, 1, 0.40)
  logo("DELAY", 26, 22, 400, 62, "ghost", hot, cyan)
  tag("FOUR TAPS / 40 SECONDS / IN TIME", 30, 98, 500, 14, white)
  lcd(600, 26, 620, 74, "ice", { "DELAY  " .. param.text("time") .. "  " .. param.text("feedback"), touchedLine("TURN A KNOB") }, 4)
  write("TWONK", 1400, 62, 160, 4, hot, 0, 6)
  levels(18, 86)
  timeline(24, 132, RW - 48, 136)

  local y, step, r = 372, 77, 28
  local function group(name, x, wide, c) bracket(name, x, 280, wide, c) end
  group("TIME", 20, 256, cyan)
  keys("sync", 24, 326, 52, 42, cyan, nil, "")
  keys("change", 24, 374, 52, 42, cyan, nil, "")
  row({ "time", "glide" }, 172, y, step, r, cyan)
  group("LOOP", 290, 550, hot)
  row({ "send", "feedback", "cross", "low", "high", "drive" }, 332, y, step, r, hot)
  flip("freeze", 762, 348, 78, 46, white, "", { "FREEZE", "FROZEN" })
  group("LFO", 854, 452, yellow)
  keys("lfosync", 856, 326, 44, 42, yellow, nil, "")
  local wave = WAVES[at("shape") + 1]
  for i = 0, 11 do rect(950 + i * 3.5, 345 - 15 * wave(i / 11), 3.5, 4, { colour = yellow, fill = true }) end
  picks("shape", 856, 374, 136, 42, yellow, "")
  row({ "rate", "depth", "phase", "lfofilter" }, 1036, y, step, r, yellow)
  group("FILTERS", 1320, 146, green)
  row({ "cutoff", "reso" }, 1356, y, step, r, green)
  group("OUT", 1480, 234, white)
  row({ "spread", "duck", "mix" }, 1520, y, step, r, white)

  local each = (RW - 48 - 36) / 4
  for t = 1, 4 do tapPanel(t, 24 + (t - 1) * (each + 12), 440, each, 306) end
end
