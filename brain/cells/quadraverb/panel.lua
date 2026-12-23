-- QUADRAVERB's panel, drawn whole with the neon kit (cells/runtime/neon.lua): the unit's one-unit front
-- opened up. The unit has one display and pages of values behind its keys; here its keys are the blocks of the
-- signal's way, and each opens all of its values at once, with a picture of what they do.
--
-- A value nobody has touched is as the loaded program has it, and dim; turned, it is lit; two quick taps
-- (or a tap on a lit choice) give it back to the program. See scripture/brain/cells/quadraverb.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 14, 236, 1612, 370      -- the open block's room
local open, listing, tapNow, heat = "reverb", false, 1, 0

local QUAD, LEZLIE, GRAPHIC, FIVE, THREE, RING, RESO, SAMPLING = 0, 1, 2, 3, 4, 5, 6, 7
local configs = { "EQ PCH DLY REV", "LEZLIE DLY REV", "GRAPHIC EQ DLY", "5BAND PCH DLY", "3BAND EQ REV", "RING DLY REV", "RESO DLY REV", "SAMPLING" }
local hues = { eq = yellow, pitch = violet, delay = cyan, reverb = pink, mix = green, mod = orange, play = red }
-- the blocks a configuration has, in the signal's order: page and name
local ways = {
  [QUAD] = { { "eq", "EQ" }, { "pitch", "PITCH" }, { "delay", "DELAY" }, { "reverb", "REVERB" } },
  [LEZLIE] = { { "pitch", "LEZLIE" }, { "delay", "DELAY" }, { "reverb", "REVERB" } },
  [GRAPHIC] = { { "eq", "GRAPHIC EQ" }, { "delay", "DELAY" } },
  [FIVE] = { { "eq", "5 BAND EQ" }, { "pitch", "PITCH" }, { "delay", "DELAY" } },
  [THREE] = { { "eq", "3 BAND EQ" }, { "pitch", "CHORUS" }, { "reverb", "REVERB" } },
  [RING] = { { "pitch", "RING MOD" }, { "delay", "DELAY" }, { "reverb", "REVERB" } },
  [RESO] = { { "pitch", "RESONATOR" }, { "delay", "DELAY" }, { "reverb", "REVERB" } },
  [SAMPLING] = { { "pitch", "SAMPLER" } },
}
local function at(id) return floor(param.at(id) + 0.5) end
local config = QUAD

for _, id in ipairs({ "eq.low.freq", "eq.lomid.freq" }) do ranges[id] = { 20, id == "eq.low.freq" and 999 or 500, "log" } end
ranges["eq.mid.freq"] = { 200, 9999, "log" }
ranges["eq.himid.freq"] = { 2000, 18000, "log" }
ranges["eq.high.freq"] = { 2000, 18000, "log" }
ranges["ring.shift"] = { 1, 300, 1.6 }
for _, id in ipairs({ "eq.lomid.width", "eq.mid.width", "eq.himid.width" }) do ranges[id] = { 20, 255, 1 } end
for i = 1, 8 do ranges["tap" .. i .. ".time"] = { 1, 1500, 1.8 } end
-- the memory a configuration leaves the delay
local function reach()
  local one = at("dly.type") == 0
  if config == GRAPHIC or config == FIVE then return one and 1500 or 750 end
  if config == RESO then return one and 720 or 320 end
  return one and 800 or 400
end

-- ---- pictures

local function screen(x, y, w, h, c)
  rect(x, y, w, h, { colour = "#05050f", fill = true })
  for i = 1, 7 do line(x + w * i / 8, y, x + w * i / 8, y + h, tint(c, 0.10), 1) end
  for i = 1, 3 do line(x, y + h * i / 4, x + w, y + h * i / 4, tint(c, 0.10), 1) end
  rect(x, y, w, h, { colour = tint(c, 0.55), thick = 2 })
end

-- the reverb: the sound, the predelay, the tail (or the reverse, or the gate that cuts it)
local function tail(x, y, w, h)
  screen(x, y, w, h, pink)
  local kind = at("rev.type")
  local pre, decay, low, high = at("rev.predelay") / 140, at("rev.decay") / 99, at("rev.low") / 60, at("rev.high") / 60
  local foot, n = y + h - 26, 64
  local from, long = 0.03 + pre * 0.14, 0.10 + decay * 0.80
  local gated = kind ~= 4 and at("rev.gate") == 1
  local hold, gone = at("rev.hold") / 99 * 0.6, 0.02 + at("rev.release") / 99 * 0.3
  rect(x + 6, y + 18, 8, h - 44, { colour = white, fill = true })
  for i = 0, n - 1 do
    local t = (i + 0.5) / n
    if t > from then
      local d = (t - from) / long
      local e = kind == 4 and (d < 1 and d ^ 1.6 or 0) or math.exp(-3.2 * d)
      if gated and t - from > hold then e = max(e * at("rev.gated") / 99, e * max(0, 1 - (t - from - hold) / gone)) end
      e = e * (0.72 + 0.28 * share(i + 3 * floor(at("rev.diffusion"))))
      local tall = e * (h - 50)
      if tall > 2 then
        local px1, cw = x + 18 + t * (w - 30), (w - 30) / n - 2
        rect(px1, foot - tall, cw, tall, { colour = tint(pink, 0.35 + 0.5 * e), fill = true })
        rect(px1, foot - tall * 0.5 * (0.3 + 0.7 * low ^ (1 + 2 * d)), cw, tall * 0.5 * (0.3 + 0.7 * low ^ (1 + 2 * d)), { colour = tint(violet, 0.7), fill = true })
        if high ^ (1 + 4 * d) > 0.35 then rect(px1, foot - tall, cw, 4, { colour = tint(cyan, 0.9), fill = true }) end
      end
    end
  end
  write(param.text("rev.type"), x + 10, y + h - 13, w * 0.5, 2, tint(white, 0.8), -1)
  write(kind == 4 and "BACKWARDS" or gated and "GATED" or "DECAY " .. param.text("rev.decay"), x + w * 0.5, y + h - 13, w * 0.5 - 10, 2, tint(pink, 1), 1)
end

-- the delay: each echo where and as loud as it comes, left above and right below
local function echoes(x, y, w, h, longest)
  screen(x, y, w, h, cyan)
  local mid, kind = y + h / 2, at("dly.type")
  line(x, mid, x + w, mid, tint(cyan, 0.5), 1.5)
  local all = 2400
  local function echo(t, size, up, c, lit)
    if t > all or size < 0.02 then return end
    local px1, tall = x + 8 + t / all * (w - 16), size * (h / 2 - 12)
    rect(px1, up and mid - tall or mid, 7, tall, { colour = tint(c, 0.25 + 0.75 * size), fill = true, glow = lit and 8 or size > 0.5 and 5 or 0 })
  end
  echo(0, 1, true, white) echo(0, 1, false, white)
  if kind == 3 then
    local when, loop = 0, 0
    for i = 1, 8 do loop = loop + at("tap" .. i .. ".time") end
    for i = 1, 8 do
      local id = "tap" .. i
      when = when + at(id .. ".time")
      local size, side = at(id .. ".volume") / 99, at(id .. ".pan") / 198
      local c = i == tapNow and white or cyan
      echo(when, size * min(1, 2 - 2 * side), true, c, i == tapNow) echo(when, size * min(1, 2 * side), false, c, i == tapNow)
    end
    write("LOOP " .. loop .. " MS", x + w - 230, y + 12, 220, 2, tint(cyan, 1), 1)
  else
    local tl, fl = at("dly.time"), at("dly.feedback") / 99
    local tr, fr = tl, fl
    if kind == 1 then tr, fr = at("dly.time.r"), at("dly.feedback.r") / 99 end
    for k = 1, 24 do
      if kind == 2 then echo(k * tl, 0.9 * fl ^ (k - 1), k % 2 == 1, k % 2 == 1 and cyan or pink)
      else echo(k * tl, 0.9 * fl ^ (k - 1), true, cyan) echo(k * tr, 0.9 * fr ^ (k - 1), false, pink) end
    end
  end
  write("L", x + w - 24, y + h * 0.25, 18, 2, tint(cyan, 0.8), 1)
  write("R", x + w - 24, y + h * 0.75, 18, 2, tint(pink, 0.8), 1)
end

-- the equaliser's curve, each band a handle: across its frequency, up and down its gain
local bands3 = { { "eq.low", red }, { "eq.mid", yellow }, { "eq.high", cyan } }
local bands5 = { { "eq.low", red }, { "eq.lomid", orange }, { "eq.mid", yellow }, { "eq.himid", green }, { "eq.high", cyan } }
local function curve(x, y, w, h, bands)
  screen(x, y, w, h, yellow)
  local function across(hz) return x + log(hz / 20) / log(1000) * w end
  local function up(db) return y + h / 2 - db / 16 * (h / 2 - 8) end
  local points = {}
  for i = 0, 96 do
    local hz, db = 20 * 1000 ^ (i / 96), 0
    for k, b in ipairs(bands) do
      local f, g = max(20, at(b[1] .. ".freq")), at(b[1] .. ".gain") * 0.05 - 14
      if k == 1 then db = db + g / (1 + (hz / f) ^ 2)
      elseif k == #bands then db = db + g / (1 + (f / hz) ^ 2)
      else
        local wide = max(0.2, at(b[1] .. ".width") / 100)
        local d = log(hz / f) / log(2) / (wide * 0.5)
        db = db + g / (1 + d * d)
      end
    end
    points[#points + 1], points[#points + 2] = x + w * i / 96, max(y + 3, min(y + h - 3, up(db)))
  end
  path(points, yellow, 3, 6, y + h / 2, tint(yellow, 0.16))
  local near, best = nil, 70
  for k, b in ipairs(bands) do
    local hx, hy = across(max(20, at(b[1] .. ".freq"))), up(at(b[1] .. ".gain") * 0.05 - 14)
    local d = sqrt(((px - ox) / s - hx) ^ 2 + ((py - oy) / s - hy) ^ 2)
    if d < best then near, best = b, d end
    local mine = held(b[1] .. ".gain")
    rect(hx - 11, hy - 11, 22, 22, { colour = tint(b[2], mine and 1 or 0.75), fill = true, glow = mine and 12 or 5 })
    write(tostring(k), hx - 11, hy, 24, 2.5, night, 0)
    if mine then
      local dx, dy = dragged()
      if dx then
        place(b[1] .. ".gain", grab.value - dy / (h - 16) * 16 / 14)
        local hz = 20 * 1000 ^ ((grab.at + dx - x) / w)
        local low, high = rangeOf(b[1] .. ".freq")
        param.set(b[1] .. ".freq", floor(max(low, min(high, hz)) + 0.5))
      end
    end
  end
  if near and tap(x, y, w, h) then
    local id = near[1] .. ".gain"
    touched = id
    if last.id == id and frame - last.at < 25 then letGo(id) letGo(near[1] .. ".freq") last.at = -100
    else grab = { id = id, x = px, y = py, value = shareOf(id), at = across(max(20, at(near[1] .. ".freq"))), moved = false } last.id, last.at = id, frame end
  end
end

local function wave(x, y, w, h, square, speed, depth, c, second)
  screen(x, y, w, h, c)
  local turns, tall = 1 + speed * 6, (0.12 + 0.88 * depth) * (h / 2 - 16)
  for side = 0, second and 1 or 0 do
    local points = {}
    for i = 0, 120 do
      local p = (i / 120 * turns + frame * (0.001 + speed * 0.012) + side * 0.5) % 1
      local v = square and (p < 0.5 and 1 or -1) or (p < 0.5 and 4 * p - 1 or 3 - 4 * p)
      points[#points + 1], points[#points + 2] = x + 6 + (w - 12) * i / 120, y + h / 2 - v * tall
    end
    path(points, side == 0 and c or cyan, 3, 6)
  end
end

-- ---- the blocks' pages

local pages = {}

function pages.reverb()
  local c = pink
  local first = (config == QUAD or config == THREE) and 0 or 1
  local unit = config == LEZLIE and "LEZLIE" or config == RING and "RING" or config == RESO and "RESO" or "PITCH"
  local list = { { "rev.type", { "PLATE", "ROOM", "CHAMBER", "HALL", "REVERSE" }, c } }
  if config == QUAD then list[2] = { "rev.in1", { "PRE EQ", "POST EQ", "PITCH OUT", "DELAY IN" }, violet, 0, "INPUT 1" }
  elseif config == THREE then list[2] = { "rev.in1", { "PRE EQ", "POST EQ" }, violet, 0, "INPUT" }
  else list[2] = { "rev.in1", { "PRE " .. unit, unit .. " OUT", "DELAY IN" }, violet, first, "INPUT 1" } end
  if config ~= THREE then list[3] = { "rev.in2", { unit .. " OUT", "DELAY OUT" }, violet, 0, "INPUT 2" } end
  local kind = at("rev.type")
  if kind ~= 4 then list[#list + 1] = { "rev.gate", { "OFF", "ON" }, orange } end
  choices(list, BX + 12, BY + 10, BW - 24, 56)
  tail(BX + 12, BY + 80, 500, BH - 92)
  local ids = { "rev.decay", "rev.predelay", "rev.premix" }
  if config ~= THREE then ids[#ids + 1] = "rev.inmix" end
  ids[#ids + 1] = "rev.diffusion"
  if kind ~= 3 then ids[#ids + 1] = "rev.density" end
  ids[#ids + 1], ids[#ids + 2] = "rev.low", "rev.high"
  if kind ~= 4 then ids[#ids + 1], ids[#ids + 2], ids[#ids + 3] = "rev.hold", "rev.release", "rev.gated" end
  dials(ids, BX + 526, BY + 80, BW - 538, BH - 92, function(id)
    return (id == "rev.hold" or id == "rev.release" or id == "rev.gated") and orange or (id == "rev.low" or id == "rev.high") and violet or id == "rev.inmix" and violet or pink
  end)
end

function pages.delay()
  local c, kind = cyan, at("dly.type")
  local names = { "MONO", "STEREO", "PING PONG" }
  if config == FIVE then names[4] = "MULTI TAP" end
  local list = { { "dly.type", names, c } }
  if config == QUAD or config == FIVE or config == GRAPHIC then list[2] = { "dly.in", { "PRE EQ", "POST EQ" }, violet, 0, "INPUT" } end
  choices(list, BX + 12, BY + 10, BW - 24, 56)
  local ids, note = {}, nil
  if kind == 3 and config == FIVE then
    -- the eight taps: one picked, its four values beside those of them all
    write("TAP", BX + 1010, BY + 17, 200, 2, white, -1)
    for i = 1, 8 do
      local x = BX + 1010 + (i - 1) * 74
      if tap(x, BY + 26, 70, 40) then tapNow = i end
      box(x, BY + 26, 70, 40, i == tapNow and white or cyan, i == tapNow)
      write(tostring(i), x, BY + 46, 70, 3, white, 0)
    end
    for _, what in ipairs({ "time", "volume", "pan", "feedback" }) do ids[#ids + 1] = "tap" .. tapNow .. "." .. what end
    ids[5], ids[6] = "dly.master", "dly.inmix"
  else
    local most = reach()
    ranges["dly.time"] = { 1, most, 1.5 } ranges["dly.time.r"] = { 1, most, 1.5 }
    ids = { "dly.time", "dly.feedback" }
    if kind == 1 then ids[3], ids[4] = "dly.time.r", "dly.feedback.r" end
    if config ~= GRAPHIC then ids[#ids + 1] = "dly.inmix" end
    note = "UP TO " .. most .. " MS IN THIS CONFIGURATION"
  end
  echoes(BX + 12, BY + 80, 860, BH - 92)
  if note then write(note, BX + 60, BY + 94, 600, 2, tint(dim, 1), -1) end
  dials(ids, BX + 888, BY + 80, BW - 900, BH - 92, function(id) return id == "dly.inmix" and violet or id:find("%.r$") and pink or cyan end)
end

function pages.eq()
  if config == GRAPHIC then
    local names = { "16", "32", "62", "126", "250", "500", "1k", "2k", "4k", "8k", "16k" }
    local each = (BW - 24) / 11
    for i, n in ipairs(names) do fader("geq." .. n, BX + 12 + (i - 1) * each, BY + 10, each, BH - 20, i < 4 and red or i < 7 and yellow or i < 10 and green or cyan, nil, true) end
    return
  end
  local five = config == FIVE
  local bands = five and bands5 or bands3
  local wide = five and 640 or 900
  curve(BX + 12, BY + 12, wide, BH - 24, bands)
  -- a column a band: frequency, gain, and between the shelves the width
  local x, each = BX + 24 + wide, (BW - 36 - wide) / #bands
  for k, b in ipairs(bands) do
    local shelf = k == 1 or k == #bands
    local cx, tall = x + (k - 1) * each, (BH - 24 - 16) / 3
    dial(b[1] .. ".gain", cx, BY + 12, each, tall, b[2])
    dial(b[1] .. ".freq", cx, BY + 20 + tall, each, tall, b[2])
    if not shelf then dial(b[1] .. ".width", cx, BY + 28 + 2 * tall, each, tall, b[2]) end
  end
end

local function rotor(x, y, r, turn, c, name)
  for i = 0, 23 do
    local a = i / 24 * 2 * math.pi
    rect(x + sin(a) * r - 4, y - cos(a) * r * 0.45 - 4, 8, 8, { colour = tint(c, 0.35), fill = true })
  end
  for i = 0, 1 do
    local a = turn + i * math.pi
    for k = 1, 5 do rect(x + sin(a) * r * k / 5 - 6, y - cos(a) * r * 0.45 * k / 5 - 6, 12, 12, { colour = tint(i == 0 and white or c, 0.4 + 0.12 * k), fill = true, glow = k == 5 and 8 or 0 }) end
  end
  write(name, x - r, y + r * 0.45 + 22, 2 * r, 2, tint(c, 1), 0)
end
local spin, turnA, turnB = 0, 0, 0

function pages.pitch()
  local c = violet
  if config == LEZLIE then
    choices({ { "lez.motor", { "OFF", "ON" }, green }, { "lez.speed", { "SLOW", "FAST" }, orange } }, BX + 12, BY + 10, 700, 56)
    screen(BX + 12, BY + 80, 860, BH - 92, c)
    spin = spin + ((at("lez.motor") == 1 and (at("lez.speed") == 1 and 0.42 or 0.06) or 0) - spin) * 0.03
    turnA, turnB = turnA + spin, turnB - spin * 0.86
    rotor(BX + 240, BY + 200, 150, turnA, cyan, "HIGH ROTOR") rotor(BX + 640, BY + 200, 150, turnB, violet, "LOW ROTOR")
    dials({ "lez.stereo", "lez.high" }, BX + 900, BY + 80, 500, BH - 92, c)
  elseif config == RING then
    screen(BX + 12, BY + 12, 860, BH - 24, c)
    local mid, by = BX + 12 + 430, at("ring.shift")
    local function tone(x, size, colour, name)
      rect(x - 5, BY + BH - 60 - size * 250, 10, size * 250, { colour = tint(colour, 0.9), fill = true, glow = 8 })
      write(name, x - 90, BY + BH - 36, 180, 2, tint(colour, 1), 0)
    end
    local o = at("ring.out") / 198
    tone(mid, 0.35, dim, "IN")
    tone(mid - 40 - by * 1.1, 0.15 + 0.85 * min(1, 2 - 2 * o), pink, "DOWN") tone(mid + 40 + by * 1.1, 0.15 + 0.85 * min(1, 2 * o), cyan, "UP")
    dials({ "ring.shift", "ring.out", "ring.fx" }, BX + 890, BY + 40, BW - 902, BH - 90, c)
  elseif config == RESO then
    choices({ { "res.gate", { "CONTINUOUS", "MIDI GATED" }, c } }, BX + 12, BY + 10, 700, 56)
    screen(BX + 12, BY + 80, 560, BH - 92, c)
    local loud = min(1, meter.get("out") * 3)
    for i = 1, 5 do
      local v, points = at("res." .. i), {}
      local y, n = BY + 80 + (BH - 92) * i / 6, 2 + v * 0.2
      for k = 0, 60 do
        local t = k / 60
        points[#points + 1], points[#points + 2] = BX + 20 + 544 * t, y + sin(t * n * math.pi) * sin(frame * (0.3 + v * 0.01)) * (3 + 20 * loud) * (0.3 + at("res.decay") / 140)
      end
      path(points, i % 2 == 0 and cyan or violet, 3, 6)
    end
    dials({ "res.decay", "res.1", "res.2", "res.3", "res.4", "res.5" }, BX + 590, BY + 110, BW - 602, BH - 150, function(id) return id == "res.decay" and pink or c end)
  elseif config == SAMPLING then
    choices({ { "smp.mode", { "LOOPING", "ONE SHOT", "AUDIO TRIG" }, cyan }, { "smp.audio", { "OFF", "ON" }, orange, 0, "RECORD WAITS FOR SOUND" }, { "smp.midi", { "OFF", "GATED", "ONE SHOT" }, violet, 0, "PLAYED BY MIDI" } }, BX + 12, BY + 10, BW - 24, 56)
    screen(BX + 12, BY + 80, 760, 170, cyan)
    local state, from, long = floor(meter.get("sampler") + 0.5), at("smp.start") / 155, at("smp.length") / 155
    for i = 0, 61 do   -- the memory, 1.55 seconds of it, and what is played of it
      local t = (i + 0.5) / 62
      local inside = t >= from and t <= from + long
      local tall = (0.15 + 0.85 * share(i + 9)) * 70 * (state == 0 and 0.15 or 1)
      rect(BX + 18 + 748 * i / 62, BY + 165 - tall, 8, 2 * tall, { colour = tint(state == 2 and red or inside and cyan or dim, inside and 0.9 or 0.3), fill = true })
    end
    write(({ [0] = "READY", "WAITING FOR SOUND", "RECORDING", "PLAYING", "STOPPED" })[state] or "", BX + 12, BY + 266, 760, 3, state == 2 and red or state == 1 and orange or white, 0, 4)
    pad("smp.record", BX + 12, BY + 288, 372, 72, red, "RECORD")
    pad("smp.play", BX + 400, BY + 288, 372, 72, green, "PLAY / STOP")
    dials({ "smp.start", "smp.length", "smp.low", "smp.base", "smp.high" }, BX + 790, BY + 110, BW - 802, BH - 150, function(id) return (id == "smp.start" or id == "smp.length") and cyan or violet end)
  else
    local chorus = config == THREE
    local kind = chorus and at("pch.chorus") or at("pch.mode")
    local list, ids = {}, {}
    if chorus then
      list[1] = { "pch.chorus", { "OFF", "ON" }, c }
      if kind > 0 then list[2] = { "pch.wave", { "TRIANGLE", "SQUARE" }, cyan } ids = { "pch.speed", "pch.depth" } end
    else
      list = { { "pch.mode", { "MONO CHORUS", "ST CHORUS", "MONO FLANGE", "ST FLANGE", "DETUNE", "PHASER" }, c }, { "pch.in", { "PRE EQ", "POST EQ" }, yellow } }
      if kind <= 1 then list[3] = { "pch.wave", { "TRIANGLE", "SQUARE" }, cyan } end
      if kind == 2 or kind == 3 then list[3] = { "pch.trigger", { "OFF", "ON" }, orange } end
      ids = kind == 4 and { "pch.detune" } or kind == 5 and { "pch.speed", "pch.depth" } or { "pch.speed", "pch.depth", "pch.feedback" }
    end
    choices(list, BX + 12, BY + 10, BW - 24, 56)
    if kind == 4 and not chorus then
      screen(BX + 12, BY + 80, 860, BH - 92, c)
      local off = (at("pch.detune") - 99) / 99
      for side = 0, 1 do
        local points = {}
        for i = 0, 120 do points[#points + 1], points[#points + 2] = BX + 18 + 848 * i / 120, BY + 220 - sin(i / 120 * (14 + side * off * 4) + frame * 0.02) * 100 end
        path(points, side == 0 and dim or c, 3, 6)
      end
    else wave(BX + 12, BY + 80, 860, BH - 92, kind <= 1 and at("pch.wave") == 1, at("pch.speed") / 98, #ids == 0 and 0 or at("pch.depth") / 98, c, not chorus and (kind == 1 or kind == 3)) end
    dials(ids, BX + 890, BY + 100, BW - 902, BH - 130, c)
  end
end

function pages.mix()
  local list, direct = {}, config == RING or config == RESO or config == SAMPLING
  local panning = 0
  if config == QUAD or config == FIVE then
    panning = at("mix.source")
    choices({ { "mix.source", { "PRE EQ", "POST EQ", "PANNING", "TREMOLO" }, yellow, 0, "THE DIRECT SIGNAL COMES FROM" } }, BX + 12, BY + 10, 800, 56)
  elseif config == THREE then
    panning = at("mix.source")
    choices({ { "mix.source", { "PRE EQ", "POST EQ" }, yellow, 0, "THE DIRECT SIGNAL COMES FROM" } }, BX + 12, BY + 10, 800, 56)
  end
  local pitch = ({ [LEZLIE] = "LEZLIE", [RING] = "RING MOD", [RESO] = "RESONATOR", [SAMPLING] = "SAMPLE" })[config] or "PITCH"
  if direct then list[1] = { "mix.direct", "DIRECT", white }
  elseif config ~= LEZLIE then list[1] = { "mix.eq", config ~= GRAPHIC and panning == 0 and "DIRECT" or "EQ", yellow } end
  if config ~= GRAPHIC and config ~= THREE then list[#list + 1] = { "mix.pitch", pitch, violet } end
  if config ~= THREE and config ~= SAMPLING then list[#list + 1] = { "mix.delay", "DELAY", cyan } end
  if config ~= GRAPHIC and config ~= FIVE and config ~= SAMPLING then list[#list + 1] = { "mix.reverb", "REVERB", pink } end
  if config ~= SAMPLING then list[#list + 1] = { "mix.effects", "ALL EFFECTS", green } end
  for i, m in ipairs(list) do fader(m[1], BX + 30 + (i - 1) * 190, BY + 80, 170, BH - 90, m[3], m[2]) end
  if (config == QUAD or config == FIVE) and panning >= 2 then
    local word = panning == 2 and "PAN" or "TREM"
    dial("mix.depth", BX + 1060, BY + 110, 190, 200, orange, word .. " DEPTH") dial("mix.speed", BX + 1260, BY + 110, 190, 200, orange, word .. " SPEED")
  end
end

-- the numbers there are of the modulation's targets, sixteen to a block (Controls.hpp, targetName)
local function targets()
  local list = {}
  local function run(from, count) for i = 0, count - 1 do list[#list + 1] = from + i end end
  local pitch = config == QUAD or config == FIVE
  if config ~= GRAPHIC and config ~= FIVE then run(0, at("rev.type") == 3 and 7 or 8) end
  if config ~= THREE then run(16, config == FIVE and at("dly.type") == 3 and 9 or (at("dly.type") == 1 and 5 or 3) - (pitch and 0 or 1)) end
  local mode = at("pch.mode")
  run(32, pitch and (mode == 4 and 1 or mode == 5 and 2 or 3) or ({ [LEZLIE] = 3, [THREE] = 2, [RING] = 3, [RESO] = 1 })[config] or 0)
  run(48, ({ [QUAD] = 7, [THREE] = 7, [FIVE] = 13, [LEZLIE] = 1, [GRAPHIC] = 11 })[config] or 0)
  run(64, ({ [QUAD] = 5, [LEZLIE] = 4, [GRAPHIC] = 3, [FIVE] = 4, [THREE] = 3, [RING] = 5, [RESO] = 5 })[config] or 0)
  return list
end
-- a value picked along a strip: its text large, minus and plus at the ends
local function strip(id, x, y, w, h, c, list)
  local v, n = at(id), list and #list or infoOf(id).max + 1
  local index = v
  if list then index = 0 for i, t in ipairs(list) do if t >= v then index = i - 1 break end if i == #list then index = i - 1 end end end
  local function to(i) i = max(0, min(n - 1, floor(i + 0.5))) param.set(id, list and list[i + 1] or i) end
  if tap(x, y, 40, h) then touched = id to(index - 1)
  elseif tap(x + w - 40, y, 40, h) then touched = id to(index + 1)
  elseif seize(id, x + 40, y, w - 80, h) and grab then grab.value = index end
  if held(id) then local dx = dragged() if dx then to(grab.value + dx / (w - 80) * min(n, 60)) end end
  local own = changed(id)
  rect(x, y, w, h, { colour = tint("#0c0a22", 0.85), fill = true })
  rect(x + 40, y + h - 5, (w - 80) * index / max(1, n - 1), 5, { colour = tint(c, own and 1 or 0.5), fill = true })
  rect(x, y, w, h, { colour = tint(c, own and 1 or 0.45), thick = 1.5 })
  write("-", x, y + h / 2, 40, 3, c, 0) write("+", x + w - 40, y + h / 2, 40, 3, c, 0)
  write(param.text(id), x + 42, y + h / 2 - 1, w - 84, 2.5, own and white or tint(white, 0.75), 0)
end
function pages.mod()
  local list = targets()
  local tall = (BH - 40) / 8
  for i, name in ipairs({ "MIDI FROM", "TO", "HOW MUCH" }) do write(name, BX + 70 + (i - 1) * 516, BY + 15, 500, 2, tint(orange, 1), -1) end
  for i = 1, 8 do
    local y, id = BY + 28 + (i - 1) * tall, "mod" .. i
    write(tostring(i), BX + 16, y + tall / 2, 40, 3, tint(orange, at(id .. ".amount") ~= 99 and 1 or 0.4), 0)
    strip(id .. ".source", BX + 70, y, 500, tall - 6, red)
    strip(id .. ".target", BX + 586, y, 500, tall - 6, violet, list)
    strip(id .. ".amount", BX + 1102, y, 496, tall - 6, orange)
  end
end

function pages.play()
  write("SOME PROGRAMS LISTEN TO A KEYBOARD. THESE STAND IN FOR IT, AND TWONK CAN MODULATE THEM", BX + 20, BY + 24, BW - 40, 2, tint(dim, 1), -1)
  dials({ "bend", "wheel", "touch", "note", "velocity" }, BX + 20, BY + 60, 950, 230, function(id) return (id == "note" or id == "velocity") and orange or red end)
  pad("hit", BX + 1010, BY + 60, 580, 280, red, "PLAY THE NOTE")
end

-- ---- the program and its list

local function choose(p)
  -- another program: every value its own again
  for _, id in ipairs(param.list()) do if infoOf(id).follows and param.get(id) >= 0 then letGo(id) end end
  param.set("program", p % 90)
end
local function programs()
  rect(BX, 104, BW, 502, { colour = "#070716", fill = true })
  rect(BX, 104, BW, 502, { colour = cyan, thick = 2 })
  local now, cw, ch = floor(param.get("program") + 0.5), (BW - 16) / 6, 484 / 15
  for i = 0, 89 do
    local x, y = BX + 8 + (i // 15) * cw, 112 + (i % 15) * ch
    if pressed and listing == "shown" and over(x, y, cw, ch) then choose(i) listing = false return end
    if i == now then rect(x, y + 1, cw - 6, ch - 3, { colour = tint(cyan, 0.85), fill = true, glow = 6 }) end
    write(string.format("%02d", i), x + 6, y + ch / 2, 30, 2, i == now and night or tint(pink, 0.9), -1)
    write(programNames[i + 1], x + 40, y + ch / 2, cw - 52, 2, i == now and night or white, -1)
  end
  listing = "shown"
end

local function button(name, x, y, w, h, c) box(x, y, w, h, c, false) write(name, x, y + h / 2, w, 4, c, 0) return tap(x, y, w, h) end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  config = at("config")
  heat = max(min(1, meter.get("out") * 1.5), heat * 0.9)
  sky(w, h, heat, { pink, cyan, violet, blue })
  title("QUADRAVERB", 18, 34, 340, 5.5, heat)
  write("THE ALESIS FIRMWARE, UNSEEN", 18, 68, 340, 2, tint(dim, 1), -1)

  -- the program
  local p, loading = floor(param.get("program") + 0.5), meter.get("busy") > 0.5
  if button("<", 372, 10, 60, 76, cyan) then choose(p + 89) end
  if button(">", 984, 10, 60, 76, cyan) then choose(p + 1) end
  box(438, 10, 540, 76, cyan, listing and true or false)
  write(string.format("%02d", p), 452, 48, 80, 6, pink, -1, 6)
  write(param.text("program"), 544, 40, 424, 4.5, loading and tint(white, 0.5) or white, -1, 5)
  local own = 0
  for _, id in ipairs(param.list()) do if changed(id) then own = own + 1 end end
  write(loading and "LOADING" or own > 0 and own .. " CHANGED, TAP TO PICK A PROGRAM" or "TAP TO PICK A PROGRAM", 544, 72, 424, 2, tint(own > 0 and yellow or dim, 1), -1)
  if own > 0 then
    if button("RESET", 1052, 10, 120, 34, yellow) then choose(p) end
  end
  -- the signal's four lamps, and what is the insert's own
  for i, l in ipairs({ { "24", green }, { "14", green }, { "6", yellow }, { "CL", red } }) do
    local on = i < 4 and meter.get("leds") >= i or i == 4 and meter.get("clip") > 0.5
    local x = 1056 + (i - 1) * 29
    rect(x, 52, 22, 14, { colour = tint(l[2], on and 1 or 0.16), fill = true, glow = on and 9 or 0 })
    write(l[1], x - 4, 78, 30, 2, tint(dim, 1), 0)
  end
  switch("dry", "DIRECT", 1186, 10, 150, 76, yellow, "KILLED", "IN PROGRAM")
  switch("hiss", "HISS", 1346, 10, 110, 76, violet, "OFF", "ON")
  switch("power", "POWER", 1466, 10, 160, 76, red, "OFF", "ON")
  if tap(438, 10, 540, 76) then listing = not listing end

  if listing then programs()
  else
    -- the configurations, then the way through the blocks
    local each = BW / 8
    for i = 0, 7 do
      local x, lit = BX + i * each, config == i
      if tap(x, 98, each - 6, 46) then touched = "config" if lit and changed("config") then letGo("config") else param.set("config", i) end end
      box(x, 98, each - 6, 46, blue, lit)
      write(configs[i + 1], x + 6, 121, each - 18, 2, lit and white or tint(white, 0.65), 0)
    end
    local way = {}
    for _, b in ipairs(ways[config] or {}) do way[#way + 1] = b end
    way[#way + 1] = { "mix", "MIX" }
    if config ~= SAMPLING then way[#way + 1] = { "mod", "MIDI MOD" } end
    way[#way + 1] = { "play", "PLAY" }
    local found = false
    for _, b in ipairs(way) do found = found or b[1] == open end
    if not found then open = way[1][1] end
    local bw = (BW - 60) / #way
    write("IN", BX, 190, 40, 2.5, white, -1)
    for i, b in ipairs(way) do
      local x, c = BX + 46 + (i - 1) * bw, hues[b[1]]
      if b[1] ~= "mod" and b[1] ~= "play" then line(x - 6, 190, x + 14, 190, tint(white, 0.7), 3, heat * 8) end
      if tap(x + 14, 154, bw - 20, 70) then open = b[1] end
      local lit = open == b[1]
      box(x + 14, 158, bw - 20, 64, c, lit)
      write(b[2], x + 20, 190, bw - 32, 4, lit and white or c, 0, lit and 6 or 0)
    end
    box(BX, BY, BW, BH, hues[open], false)
    pages[open]()
  end

  -- the foot: the unit's two pots, the insert's own, the value in hand, the levels
  local y = 616
  box(BX, y, 1000, 116, violet, false)
  for i, b in ipairs({ { "input", cyan }, { "output", cyan }, { "mix", pink }, { "level", green } }) do bar(b[1], BX + 14 + (i - 1) * 246, y + 10, 224, 98, b[2]) end
  readout(BX + 1010, y, 330, 116, cyan, "TURN SOMETHING")
  box(BX + 1350, y, 262, 116, green, false)
  ladder("in", "IN", BX + 1362, y + 32, 240, cyan)
  ladder("out", "OUT", BX + 1362, y + 70, 240, pink)
  scanlines(w, h)
end
