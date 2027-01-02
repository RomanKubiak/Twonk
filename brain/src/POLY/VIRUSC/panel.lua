-- The Virus C's panel, drawn whole with the neon kit (src/CELLS/runtime/neon.lua). The unit had a knob for what is
-- turned most and a display of two lines for the rest; here its sections are the pages, with everything of each in
-- sight: the oscillators' waves and both filters drawn, the envelopes dragged by their corners, the matrix with its
-- lists open to pick from, the arpeggiator's sixty-four patterns side by side.
--
-- A value nobody has touched is as the loaded program has it, and dim; turned, it is lit; two quick taps (or a tap on
-- a lit choice) give it back to the program. See scripture/brain/cells/virusc.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 14, 150, 1612, 458      -- the open page's room
local open = "osc"
local listing, bank, kind, heat = false, nil, nil, 0
local picking = nil                            -- the value whose list is open: { id, names, first, colour }
local function changedText(id) return changed(id) and white or tint(white, 0.75) end
local function reverb() local m = at("dly.mode") return m >= 2 and m <= 4 end

local function heading(text, x, y, w, c)
  rect(x, y, w, 20, { colour = tint(c, 0.5), fill = true })
  write(text, x + 8, y + 10, w - 16, 2, white, -1)
end
local function row(list, x, y, w, h, c)   -- dials beside each other, sharing the room: ids, or { id, name }
  local each = min(w / #list, 150)
  for i, d in ipairs(list) do
    local two = type(d) == "table"
    dial(two and d[1] or d, x + (i - 1) * each, y, each, h, c, two and d[2] or nil)
  end
end
-- a value out of a long list: a tap opens it over the page
local function chooser(id, x, y, w, h, c, names, name, first)
  if name then write(name, x + 2, y + 7, w - 4, 2, tint(c, 0.95), -1) y, h = y + 16, h - 16 end
  if tap(x, y, w, h) then picking = { id = id, names = names, first = first or 0, colour = c } touched = id end
  local own = changed(id)
  rect(x, y, w, h, { colour = tint("#0c0a22", 0.85), fill = true })
  if own then rect(x, y, w, h, { colour = tint(c, 0.25), fill = true, glow = 6 }) end
  rect(x, y, w, h, { colour = tint(c, own and 1 or 0.45), thick = 1.5 })
  write(param.text(id), x + 8, y + h / 2, w - 34, 2.5, changedText(id), -1)
  write("+", x + w - 26, y + h / 2, 20, 2.5, c, 0)
end
local function pickList()
  local p = picking
  local n, across = #p.names, #p.names > 60 and 7 or #p.names > 24 and 5 or 3
  local down1 = math.ceil(n / across)
  local cw, ch = (BW - 24) / across, min(48, (BH - 56) / down1)
  heading(infoOf(p.id).group .. ": " .. infoOf(p.id).label, BX + 12, BY + 10, BW - 154, p.colour)
  if button("X", BX + BW - 132, BY + 6, 120, 34, p.colour) then picking = nil return end
  local v, own = at(p.id), changed(p.id)
  for i, text in ipairs(p.names) do
    local x, y, lit = BX + 12 + (i - 1) // down1 * cw, BY + 46 + (i - 1) % down1 * ch, i - 1 + p.first == v
    if tap(x, y, cw - 6, ch) then
      if lit and own then letGo(p.id) else param.set(p.id, i - 1 + p.first) end
      picking = nil
      return
    end
    if lit then rect(x, y + 1, cw - 8, ch - 3, { colour = tint(p.colour, own and 0.95 or 0.6), fill = true, glow = 6 })
    elseif ch > 30 then rect(x, y + 1, cw - 8, ch - 3, { colour = tint(p.colour, 0.35), thick = 1 }) end
    write(text, x + 8, y + ch / 2, cw - 24, ch > 30 and 2.5 or 2, lit and night or white, -1)
  end
end
local onOff = { "OFF", "ON" }

-- ---- what is drawn

local function waveAt(n, p)   -- its first two are known; what the others look like is not told, so each has some shape of its own
  if n == 0 then return sin(2 * math.pi * p) elseif n == 1 then return p < 0.5 and 4 * p - 1 or 3 - 4 * p end
  local v, all = 0, 0
  for k = 1, 7 do local a = share(n * 7 + k) / k v = v + a * sin(2 * math.pi * k * p) all = all + a end
  return v / max(all, 0.01) * 1.3
end
local function lfoAt(shape, p)
  if shape == 0 then return sin(2 * math.pi * p) elseif shape == 1 then return p < 0.5 and 4 * p - 1 or 3 - 4 * p
  elseif shape == 2 then return 1 - 2 * p elseif shape == 3 then return p < 0.5 and 1 or -1 end
  return waveAt(shape - 3, p)
end
local function shapeAt(shape, wave, width, p)
  local saw = 2 * p - 1
  if shape <= 64 then return (waveAt(wave, p) * (64 - shape) + saw * shape) / 64 end
  local pulse = p < 0.5 + 0.5 * width / 127 and 1 or -1
  return (saw * (127 - shape) + pulse * (shape - 64)) / 63
end
local function scope(x, y, w, h, c, f, id)
  screen(x, y, w, h, c)
  local points = {}
  for i = 0, 120 do points[#points + 1], points[#points + 2] = x + 4 + (w - 8) * i / 120, y + h / 2 - max(-1, min(1, f(i / 60 % 1))) * h * 0.4 end
  path(points, c, 3, 6)
  if id then   -- dragged sideways: the shape
    seize(id, x, y, w, h)
    if held(id) then local dx = dragged() if dx then place(id, grab.value + dx / w) end end
  end
end

local function magnitude(mode, share1, reso, at1)   -- of one filter, in dB, at1 of its ten octaves
  local f = 2 ^ ((at1 - share1) * 10)
  local q = 0.7 + reso / 127 * 9
  local d = sqrt((1 - f * f) ^ 2 + (f / q) ^ 2) + 1e-6
  local v
  if mode == 0 then v = 1 / d elseif mode == 1 then v = f * f / d elseif mode == 2 then v = f / q / d * (1 + reso / 60) elseif mode == 3 then v = abs(1 - f * f) / d
  else v = (1 + f * f) ^ (-0.5 * (mode - 3)) * (1 + reso / 127 * 2.5 * 2 ^ (-(log(f, 2) * 2.2) ^ 2)) end
  return 20 * log(v + 1e-5, 10)
end
local function cutoffs()
  local one, two = at("f1.cutoff"), at("f2.cutoff")
  if at("f2.link") == 1 then two = max(0, min(127, one + two - 64)) end
  return 0.05 + 0.9 * one / 127, 0.05 + 0.9 * two / 127
end
local function response(x, y, w, h)
  screen(x, y, w, h, red)
  local s1, s2 = cutoffs()
  local both, together = {}, at("filter.routing") >= 2
  for f = 1, 2 do
    local points = {}
    local m, sh, r = at("f" .. f .. ".mode"), f == 1 and s1 or s2, at("f" .. f .. ".reso")
    for i = 0, 80 do
      local db = magnitude(m, sh, r, i / 80)
      points[#points + 1], points[#points + 2] = x + w * i / 80, max(y + 4, min(y + h - 4, y + h * 0.35 - db / 60 * h))
      local g = 10 ^ (db / 20)
      both[i] = f == 1 and g or together and (both[i] + g) / 2 or both[i] * g
    end
    path(points, tint(f == 1 and orange or cyan, 0.6), 2)
  end
  local points = {}
  for i = 0, 80 do points[#points + 1], points[#points + 2] = x + w * i / 80, max(y + 4, min(y + h - 4, y + h * 0.35 - 20 * log(both[i] + 1e-5, 10) / 60 * h)) end
  path(points, white, 3, 6, y + h, tint(red, 0.2))
  -- two handles, each its filter's cutoff sideways and its resonance up
  for f, sh in ipairs({ s1, s2 }) do
    local c, cut, res = f == 1 and orange or cyan, "f" .. f .. ".cutoff", "f" .. f .. ".reso"
    local hx, hy, id = x + w * sh, y + h * (0.85 - 0.7 * at(res) / 127), "point:" .. f
    if tap(hx - 26, hy - 26, 52, 52) and not grab then
      touched = cut
      if last.id == id and frame - last.at < 25 then letGo(cut) letGo(res) last.at = -100
      else grab = { id = id, x = px, y = py, moved = false, cut = shareOf(cut), res = shareOf(res) } last.id, last.at = id, frame end
    end
    local mine = held(id)
    if mine then
      local dx, dy = dragged()
      if dx then place(cut, grab.cut + dx / (w * 0.9)) place(res, grab.res - dy / (h * 0.7)) touched = abs(dx) >= abs(dy) and cut or res end
    end
    rect(hx - 11, hy - 11, 22, 22, { colour = tint(mine and white or c, 0.95), fill = true, glow = mine and 12 or 6 })
    write(tostring(f), hx - 11, hy, 22, 2.5, night, 0)
  end
end

-- ---- the pages

local pages = {}

function pages.osc()
  local y = BY + 10
  heading("OSC 1", 26, y, 396, pink)
  scope(26, y + 26, 396, 110, pink, function(p) return shapeAt(at("osc1.shape"), at("osc1.wave"), at("osc1.pulse"), p) end, "osc1.shape")
  row({ "osc1.shape", "osc1.wave", { "osc1.pulse", "PULSE" } }, 26, y + 146, 396, 142, pink)
  row({ { "osc1.semi", "SEMI" }, "osc1.key", { "osc1.shape.vel", "SHAPE VEL" } }, 26, y + 296, 396, 142, violet)
  heading("OSC 2", 436, y, 786, cyan)
  scope(436, y + 26, 396, 110, cyan, function(p) return shapeAt(at("osc2.shape"), at("osc2.wave"), at("osc2.pulse"), p) end, "osc2.shape")
  choices({ { "osc2.sync", onOff, cyan, 0, "SYNC TO OSC 1" } }, 850, y + 26, 220, 52)
  chooser("fm.mode", 850, y + 84, 372, 52, cyan, lists.fm, "FM FROM")
  row({ "osc2.shape", "osc2.wave", { "osc2.pulse", "PULSE" }, { "osc2.semi", "SEMI" }, "osc2.detune", "osc2.key" }, 436, y + 146, 786, 142, cyan)
  row({ "osc2.fm", { "osc2.fm.env", "FM ENV" }, { "osc2.env", "PITCH ENV" }, { "osc2.shape.vel", "SHAPE VEL" }, { "pulse.vel", "PULSE VEL" }, { "fm.vel", "FM VEL" } }, 436, y + 296, 786, 142, violet)
  heading("OSC 3, SUB", 1236, y, 378, orange)
  local m = at("osc3.mode")
  scope(1236, y + 26, 378, 62, orange, function(p)
    if m == 0 then return 0 elseif m == 1 then return shapeAt(at("osc2.shape"), at("osc2.wave"), at("osc2.pulse"), p) elseif m == 2 then return 2 * p - 1 elseif m == 3 then return p < 0.5 and 1 or -1 end
    return waveAt(m - 4, p)
  end)
  strip("osc3.mode", 1236, y + 94, 378, 42, orange)
  row({ "osc3.volume", { "osc3.semi", "SEMI" }, "osc3.detune" }, 1236, y + 146, 378, 142, orange)
  row({ { "mix.sub", "SUB" }, { "phase", "PHASE" }, { "mix.ring", "RING MOD" } }, 1236, y + 296, 378, 142, violet)
end

function pages.mixer()
  local y, list = BY + 10, { { "mix.balance", "OSC 1 / 2", pink, true }, { "mix.sub", "SUB", orange }, { "osc3.volume", "OSC 3", orange }, { "mix.ring", "RING", violet }, { "mix.noise", "NOISE", cyan }, { "mix.colour", "COLOUR", cyan, true }, { "mix.osc", "DRIVE", red, true } }
  heading("MIXER", 26, y, 776, pink)
  for i, f in ipairs(list) do fader(f[1], 26 + (i - 1) * 111, y + 28, 108, 408, f[3], f[2], f[4]) end
  heading("UNISON", 820, y, 794, yellow)
  strip("uni.voices", 820, y + 30, 300, 56, yellow)
  write("VOICES A KEY", 820, y + 100, 300, 2, tint(yellow, 0.95), 0)
  row({ "uni.detune", "uni.spread", { "uni.phase", "LFO PHASE" } }, 1150, y + 26, 450, 124, yellow)
  heading("KEYS AND LEVEL", 820, y + 158, 794, green)
  row({ { "volume", "VOLUME" }, "pan", { "transpose", "TRANSPOSE" }, { "porta", "GLIDE" }, "punch", { "amp.vel", "LEVEL VEL" }, { "pan.vel", "PAN VEL" } }, 820, y + 184, 794, 128, green)
  choices({ { "bend.scale", { "LINEAR", "EXPONENT" }, blue, 0, "BEND SCALE" } }, 820, y + 330, 230, 54)
  choices({ { "smooth", { "OFF", "ON", "AUTO", "NOTE" }, blue, 0, "SMOOTHING OF TURNED VALUES" } }, 820, y + 390, 330, 54)
  row({ "bend.up", "bend.down" }, 1170, y + 318, 300, 124, blue)
end

local short1, short2 = { "LP", "HP", "BP", "BS", "A 1", "A 2", "A 3", "A 4" }, { "LP", "HP", "BP", "BS" }
function pages.filter()
  local y = BY + 10
  response(26, y, 900, 180)
  choices({ { "filter.routing", { "SER 4", "SER 6", "PAR 4", "SPLIT" }, red, 0, "ROUTING" } }, 944, y, 440, 56)
  chooser("filter.sat", 944, y + 62, 440, 56, red, lists.sat, "SATURATION BETWEEN THEM")
  write("KEYS COUNT FROM", 944, y + 131, 200, 2, tint(violet, 0.95), -1)
  strip("filter.base", 1150, y + 124, 234, 52, violet)
  dial("filter.balance", 1410, y, 190, 180, red)
  for f, c in ipairs({ orange, cyan }) do
    local p, x = "f" .. f .. ".", 26 + (f - 1) * 800
    heading("FILTER " .. f, x, y + 192, 786, c)
    choices({ { p .. "mode", f == 1 and short1 or short2, c, 0, "KIND" }, { p .. "polarity", { "-", "+" }, violet, 0, "ENVELOPE" } }, x, y + 218, f == 1 and 786 or 520, 56)
    if f == 2 then choices({ { "f2.link", { "ITS OWN", "FROM CUTOFF 1" }, c, 0, "CUTOFF 2" } }, x + 540, y + 218, 246, 56) end
    row({ p .. "cutoff", { p .. "reso", "RESO" }, p .. "env", p .. "key", { p .. "env.vel", "ENV VEL" }, { p .. "reso.vel", "RESO VEL" } }, x, y + 284, 786, 156, c)
  end
end

local function steps(e) return { { time = e .. ".a", full = true }, { time = e .. ".d", level = e .. ".s" }, { time = e .. ".r" } } end
local filterSteps, ampSteps = steps("fe"), steps("ae")
function pages.envelopes()
  local y = BY + 10
  for i, e in ipairs({ { "FILTER ENVELOPE", "fe", filterSteps, orange, ampSteps, green }, { "AMP ENVELOPE", "ae", ampSteps, green, filterSteps, orange } }) do
    local x, p = 26 + (i - 1) * 800, e[2]
    heading(e[1], x, y, 786, e[4])
    envelope(e[3], 2, x, y + 26, 786, 260, e[4], { slope = p .. ".t", ghosts = { { e[5], e[6], (i == 1 and "ae" or "fe") .. ".t" } } })
    row({ p .. ".a", p .. ".d", p .. ".s", { p .. ".t", "SLOPE" }, p .. ".r" }, x + 18, y + 296, 750, 144, e[4])
  end
end

function pages.lfo()
  local y = BY + 8
  for n, c in ipairs({ yellow, cyan, pink }) do
    local l, x, w = "lfo" .. n .. ".", 26 + (n - 1) * 532, 520
    heading("LFO " .. n, x, y, w, c)
    screen(x, y + 24, w, 78, c)
    local points, shape, rate, contour = {}, at(l .. "shape"), at(l .. "rate") / 127, n < 3 and (at(l .. "contour") - 64) / 64 or 0
    for i = 0, 160 do
      local p = (i / 160) * (1 + rate * 7) % 1
      local v
      if shape == 4 or shape == 5 then
        local k = floor((i / 160) * (1 + rate * 7) * 4)
        local a, b = share(k + 3), share(k + 4)
        v = 2 * (shape == 4 and a or a + (b - a) * ((i / 160) * (1 + rate * 7) * 4 % 1)) - 1
      else
        local mid = 0.5 + 0.45 * contour   -- the contour leans it
        v = lfoAt(shape, p < mid and p / mid * 0.5 or 0.5 + (p - mid) / (1 - mid) * 0.5)
      end
      points[#points + 1], points[#points + 2] = x + 4 + (w - 8) * i / 160, y + 63 - v * 31
    end
    path(points, c, 3, 6)
    strip(l .. "shape", x, y + 108, 254, 42, c)
    chooser(l .. "clock", x + 266, y + 108, 254, 42, c, lists.clock)
    if n < 3 then
      choices({ { l .. "once", { "TURNS", "ONCE" }, c, 0, "RUNS" }, { l .. "mode", { "EACH", "ONE" }, c, 0, "A VOICE" } }, x, y + 156, 254, 48)
      chooser(l .. "to", x + 266, y + 156, 254, 48, violet, lists.targets, "ALSO MOVES")
      row({ l .. "rate", l .. "contour", { l .. "key", "KEY" }, { l .. "trigger", "PHASE" }, { l .. "to.amount", "ALSO" } }, x, y + 210, w, 114, c)
    end
  end
  row({ { "lfo1.osc1", "OSC 1" }, { "lfo1.osc2", "OSC 2" }, { "lfo1.pulse", "PULSE" }, { "lfo1.reso", "RESO" }, { "lfo1.gain", "GAIN" } }, 26, y + 330, 520, 114, violet)
  row({ { "lfo2.cut1", "CUT 1" }, { "lfo2.cut2", "CUT 2" }, { "lfo2.osc", "SHAPE" }, "lfo2.fm", "lfo2.pan" }, 558, y + 330, 520, 114, violet)
  choices({ { "lfo3.mode", { "EACH", "ONE" }, pink, 0, "A VOICE" } }, 1090, y + 156, 150, 48)
  choices({ { "lfo3.to", { "O 1", "O 1+2", "O 2", "P 1", "P 1+2", "P 2" }, violet, 0, "MOVES (OSC PITCH, PULSE WIDTH)" } }, 1256, y + 156, 354, 48)
  row({ "lfo3.rate", "lfo3.amount", "lfo3.fade", { "lfo3.key", "KEY" } }, 1090, y + 220, 520, 150, pink)
end

local slots = { 1, 2, 3, 1, 1, 1 }   -- how many targets each of the matrix's six has
function pages.matrix()
  local hues, y, lh = { pink, cyan, orange, green, violet, yellow }, BY + 8, 49
  for m = 1, 6 do
    local n, c, p = slots[m], hues[m], "m" .. m .. "."
    local on = at(p .. "from") > 0
    rect(26, y, 1588, n * lh - 5, { colour = tint(c, on and 0.14 or 0.04), fill = true })
    write(tostring(m), 30, y + n * lh / 2 - 2, 44, 5, on and c or tint(c, 0.4), 0, on and 5 or 0)
    chooser(p .. "from", 80, y + (n - 1) * lh / 2 + 3, 330, 38, c, lists.sources)
    for t = 1, n do
      local ty = y + (t - 1) * lh
      local live = on and at(p .. "to" .. t) > 0
      line(412, y + n * lh / 2 - 2, 446, ty + 22, tint(c, live and 1 or 0.3), 2, live and 5 or 0)
      chooser(p .. "to" .. t, 450, ty + 3, 400, 38, c, lists.targets)
      -- how much, from the middle
      local id, x, w = p .. "by" .. t, 870, 736
      seize(id, x, ty, w, lh - 4)
      if held(id) then local dx = dragged() if dx then place(id, grab.value + dx / w) end end
      local v = shareOf(id)
      for i = 0, 31 do
        local a = (i + 0.5) / 32
        local lit = a >= min(0.5, v) and a <= max(0.5, v)
        rect(x + i * 19, ty + 8, 16, 26, { colour = tint(c, lit and (changed(id) and 0.95 or 0.6) or 0.12), fill = true })
      end
      rect(x + v * 606 - 2, ty + 4, 5, 34, { colour = white, fill = true })
      write(param.text(id), x + 620, ty + 21, 110, 3, changedText(id), 1)
    end
    y = y + n * lh
  end
end

function pages.effects()
  local y = BY + 10
  local r, on = reverb(), at("dly.mode") > 0
  ranges["dly.depth"], ranges["dly.damping"] = r and { 0, 3 } or nil, not r and { 0, 5 } or nil
  heading(r and "REVERB" or "DELAY", 26, y, 890, on and green or dim)
  chooser("dly.mode", 26, y + 24, 430, 48, green, lists.delay, "MODE")
  chooser("dly.clock", 470, y + 24, 250, 48, green, lists.clock, "CLOCK")
  if r then row({ "dly.send", { "dly.time", "PREDELAY" }, "dly.feedback", { "dly.rate", "DECAY" }, { "dly.depth", "ROOM" }, { "dly.damping", "DAMPING" }, "dly.colour" }, 26, y + 78, 890, 138, green)
  else row({ "dly.send", "dly.time", "dly.feedback", { "dly.rate", "RATE" }, { "dly.depth", "DEPTH" }, { "dly.damping", "LFO" }, "dly.colour" }, 26, y + 78, 890, 138, green) end
  heading("CHORUS", 934, y, 680, at("cho.mix") > 0 and cyan or dim)
  write("ITS LFO", 934, y + 48, 90, 2, tint(cyan, 0.95), -1)
  strip("cho.shape", 1030, y + 28, 260, 42, cyan)
  row({ "cho.mix", "cho.rate", "cho.depth", "cho.delay", "cho.feedback" }, 934, y + 78, 680, 138, cyan)
  y = y + 226
  heading("PHASER", 26, y, 552, at("pha.mix") > 0 and violet or dim)
  choices({ { "pha.mode", { "1", "2", "3", "4", "5", "6" }, violet, 0, "STAGES" } }, 26, y + 24, 330, 50)
  row({ "pha.mix", "pha.rate", "pha.depth", { "pha.freq", "FREQ" }, { "pha.feedback", "FEEDBK" }, "pha.spread" }, 26, y + 80, 552, 132, violet)
  heading("DISTORTION", 594, y, 186, at("dist.curve") > 0 and red or dim)
  chooser("dist.curve", 594, y + 24, 186, 50, red, lists.dist, "CURVE")
  row({ "dist.amount" }, 612, y + 80, 150, 132, red)
  heading("ANALOG BOOST", 796, y, 200, at("bass") > 0 and orange or dim)
  write("THE BASS", 796, y + 50, 200, 2, tint(orange, 0.9), 0)
  row({ { "bass", "AMOUNT" }, "bass.tune" }, 796, y + 80, 200, 132, orange)
  heading("EQUALIZER", 1012, y, 602, yellow)
  local gains = {}
  for i = 0, 60 do   -- roughly: where each band is, and which way
    local f, db = i / 60, 0
    db = db + (at("eq.low") - 64) / 4 / (1 + 2 ^ ((f - 0.08 - at("eq.low.freq") / 127 * 0.25) * 30))
    db = db + (at("eq.high") - 64) / 4 / (1 + 2 ^ ((0.72 + at("eq.high.freq") / 127 * 0.22 - f) * 30))
    db = db + (at("eq.mid") - 64) / 4 * 2 ^ (-((f - 0.1 - at("eq.mid.freq") / 127 * 0.85) * (5 + at("eq.mid.q") / 5)) ^ 2)
    gains[#gains + 1], gains[#gains + 2] = 1012 + 602 * f, y + 50 - db * 1.3
  end
  screen(1012, y + 24, 602, 52, yellow)
  path(gains, yellow, 3, 5)
  row({ { "eq.low.freq", "LOW AT" }, { "eq.low", "LOW" }, { "eq.mid.freq", "MID AT" }, { "eq.mid", "MID" }, { "eq.mid.q", "MID Q" }, { "eq.high.freq", "HI AT" }, { "eq.high", "HIGH" } }, 1012, y + 80, 602, 132, yellow)
end

function pages.arp()
  local y = BY + 10
  heading("ARPEGGIATOR", 26, y, 1588, at("arp.mode") > 0 and yellow or dim)
  choices({ { "arp.mode", { "OFF", "UP", "DOWN", "UP DOWN", "PLAYED", "RANDOM", "CHORD" }, yellow, 0, "MODE" } }, 26, y + 28, 840, 66)
  choices({ { "arp.range", { "1", "2", "3", "4" }, orange, 0, "OCTAVES" }, { "arp.hold", onOff, red, 0, "HOLD" } }, 890, y + 28, 724, 66)
  write("PATTERN", 28, y + 113, 300, 2, tint(cyan, 0.95), -1)
  local v, own = at("arp.pattern"), changed("arp.pattern")
  for i = 0, 63 do
    local x, by, lit = 26 + i % 16 * 74, y + 128 + i // 16 * 56, i == v
    if tap(x, by, 70, 52) then touched = "arp.pattern" if lit and own then letGo("arp.pattern") else param.set("arp.pattern", i) end end
    rect(x, by, 70, 52, { colour = lit and tint(cyan, own and 0.95 or 0.6) or tint("#0c0a22", 0.85), fill = true, glow = lit and 6 or 0 })
    rect(x, by, 70, 52, { colour = tint(cyan, 0.45), thick = 1.5 })
    write(tostring(i + 1), x, by + 26, 70, 3, lit and night or white, 0)
  end
  row({ { "arp.length", "LENGTH" }, "arp.swing" }, 1236, y + 118, 378, 230, yellow)
  chooser("arp.clock", 26, y + 366, 300, 70, yellow, lists.arpClock, "A STEP IS")
  choices({ { "sync", { "ITS OWN", "TWONK'S" }, green, 0, "CLOCK OF ARP, LFOS, DELAY" } }, 360, y + 366, 520, 70)
  if at("sync") == 0 then bar("tempo", 1010, y + 372, 604, 62, green)
  else write("IT FOLLOWS TWONK'S TEMPO, THE PROGRAMS' OWN IS NOT USED", 900, y + 408, 714, 2, tint(dim, 1), -1) end
end

function pages.play()
  row({ "bend", { "wheel", "MOD WHEEL" }, "touch", "velocity" }, 26, BY + 8, 600, 160, red)
  local function named(text, id, x, w, c, list) write(text, x, BY + 26, w, 2, tint(c, 1), -1) strip(id, x, BY + 40, w, 48, c, list) end
  named("MIDI CHANNEL", "channel", 660, 280, blue)
  named("LOWEST KEY BY NOTE", "note", 970, 280, orange)
  local v = pick("keys")
  write("KEYS AT ONCE", 1280, BY + 26, 330, 2, tint(green, 1), -1)
  if tap(1280, BY + 40, 16 * 20.8, 48) then grab = { id = "many", x = px, y = py, value = 0, moved = false } end
  local many = held("many")
  for i = 1, 16 do
    local x = 1280 + (i - 1) * 20.8
    if many and over(x, BY + 40, 20.8, 48) then param.set("keys", i) touched = "keys" v = i end
    rect(x, BY + 40, 17, 48, { colour = tint(i <= 6 and green or i <= 10 and yellow or red, i <= v and 0.9 or 0.15), fill = true })
  end
  write("NOTES SENT TO POLY IN THE MIDI HUB PLAY IT, AND SO DO THE KEYS BELOW.", 660, BY + 118, 950, 2, tint(dim, 1), -1)
  write(string.format("%d KEYS AT ONCE, THEN THE OLDEST GOES. WHEN THE LOAD IS TOO MUCH, FEWER.", v), 660, BY + 142, 950, 2, tint(dim, 1), -1)
  keyboard(26, BY + 184, BW - 24, BH - 196)
end

-- ---- the program and its list

local function choose(p)   -- another program: every value its own again
  for _, i in ipairs(param.list()) do if infoOf(i).follows and param.get(i) >= 0 then param.set(i, infoOf(i).default) end end
  param.set("program", p % 768)
end
local function placeName(p) return string.char(67 + p // 128) .. p % 128 end   -- C0, as the unit's display has it
local function programs()
  rect(BX, 98, BW, 512, { colour = "#070716", fill = true })
  rect(BX, 98, BW, 512, { colour = red, thick = 2 })
  local shown, is = listing == "shown", pick("program")
  if not bank and not kind then bank = is // 128 end
  for i = 0, 5 do
    if shown and tap(BX + 8 + i * 70, 104, 66, 76) then bank, kind = i, nil end
    box(BX + 8 + i * 70, 104, 66, 76, pink, bank == i)
    write(string.char(67 + i), BX + 8 + i * 70, 142, 66, 6, white, 0)
  end
  local n = 0
  for k, name in ipairs(categories) do
    if kindCounts[k] > 0 then
      local x, y = BX + 440 + n % 9 * 130, 104 + n // 9 * 39
      if shown and tap(x, y, 126, 36) then kind, bank = k, nil end
      box(x, y, 126, 36, orange, kind == k)
      write(name, x + 4, y + 18, 118, 2, white, 0)
      n = n + 1
    end
  end
  local cw, ch, at1 = (BW - 16) / 8, 422 / 16, 0
  for p = bank and bank * 128 or 0, bank and bank * 128 + 127 or 767 do
    local own = programNames[p + 1]
    if (bank or own[2] == kind or own[3] == kind) and at1 < 128 then
      local x, y, lit = BX + 8 + at1 // 16 * cw, 186 + at1 % 16 * ch, p == is
      if shown and tap(x, y, cw, ch) then choose(p) listing = false return end
      if lit then rect(x, y + 1, cw - 8, ch - 3, { colour = tint(red, 0.85), fill = true, glow = 6 }) end
      write(placeName(p), x + 4, y + ch / 2, 50, 2, lit and night or tint(pink, 0.9), -1)
      write(own[1], x + 58, y + ch / 2, cw - 70, 2, lit and night or white, -1)
      at1 = at1 + 1
    end
  end
  listing = "shown"
end

-- ---- the whole

local tabs = { "osc", "mixer", "filter", "envelopes", "lfo", "matrix", "effects", "arp", "play" }
local tabHues = { pink, orange, red, green, yellow, violet, cyan, yellow, blue }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  heat = max(min(1, meter.get("out") * 1.5), heat * 0.9)
  sky(w, h, heat, { red, violet, orange, pink })
  title("VIRUS C", 18, 34, 240, 6, heat)
  write("ACCESS'S OWN SYSTEM INSIDE", 18, 72, 240, 2, tint(dim, 1), -1)

  -- the program
  local p, loading, own = pick("program"), meter.get("busy") > 0.5, 0
  for _, i in ipairs(param.list()) do if changed(i) then own = own + 1 end end
  if button("<", 266, 10, 56, 76, red) then choose(p + 767) end
  if button(">", 846, 10, 56, 76, red) then choose(p + 1) end
  box(328, 10, 512, 76, red, listing and true or false)
  write(placeName(p), 340, 48, 110, 5, pink, -1, 6)
  write(param.text("program"), 456, 40, 374, 4.5, loading and tint(white, 0.5) or white, -1, 5)
  local kinds = programNames[p + 1]
  write(own > 0 and own .. " CHANGED, TAP TO PICK A PROGRAM" or (categories[kinds[2]] or "NO KIND") .. (kinds[3] > 0 and ", " .. categories[kinds[3]] or "") .. ". TAP TO PICK", 456, 72, 374, 2, tint(own > 0 and yellow or dim, 1), -1)
  if own > 0 and button("RESET", 910, 10, 150, 36, yellow) then choose(p) end
  choices({ { "keymode", { "POLY", "MONO 1", "MONO 2", "MONO 3", "MONO 4", "HOLD" }, green, 0, "KEYS" } }, 1080, 14, 546, 70)
  if tap(328, 10, 512, 76) then listing = not listing bank, kind, picking = nil, nil, nil end

  if listing then programs()
  else
    local each = BW / 9
    for i, t in ipairs(tabs) do
      local x, c = BX + (i - 1) * each, tabHues[i]
      if tap(x, 98, each - 6, 42) then open = t end
      if tap(x, 98, each - 6, 42) then picking = nil end
      box(x, 98, each - 6, 42, c, open == t)
      write(t, x + 4, 120, each - 14, 2.5, open == t and white or tint(c, 1), 0, open == t and 5 or 0)
      if t == open then box(BX, BY, BW, BH, c, false) end
    end
    if picking then pickList() else pages[open]() end
  end

  -- the foot: the level, the value in hand, how loud, how many keys, how hard it works
  local y = 618
  box(BX, y, 520, 114, violet, false)
  bar("level", BX + 14, y + 10, 492, 94, green)
  readout(BX + 534, y, 620, 114, red, "TURN SOMETHING")
  box(BX + 1168, y, 444, 114, green, false)
  ladder("out", "OUT", BX + 1180, y + 14, 420, pink)
  local keys, most, load = floor(meter.get("keys") + 0.5), pick("keys"), meter.get("load")
  write("KEYS", BX + 1180, y + 56, 60, 2, tint(yellow, 0.95), -1)
  for i = 1, 16 do rect(BX + 1234 + (i - 1) * 22.9, y + 46, 19, 20, { colour = tint(yellow, i <= keys and 1 or i <= most and 0.3 or 0.08), fill = true }) end
  write("LOAD", BX + 1180, y + 92, 60, 2, tint(orange, 0.95), -1)
  for i = 1, 24 do rect(BX + 1234 + (i - 1) * 15.2, y + 82, 12, 20, { colour = tint(i > 21 and red or i > 16 and yellow or green, i / 24 <= load + 0.02 and 0.95 or 0.13), fill = true }) end
  scanlines(w, h)
end
