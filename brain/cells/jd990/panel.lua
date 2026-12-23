-- JD-990's panel, drawn whole with the neon kit (cells/runtime/neon.lua). The JD-800 had a fader for everything
-- and the JD-990 a small display for all of it; here the four tones stand side by side, one of them is open, and
-- what it is made of is on pages: its three envelopes are drawn, and dragged by their corners, with the other
-- tones' behind them. The palette at the foot is the JD-800's: the value last touched, for all four tones.
--
-- A value nobody has touched is as the loaded program has it, and dim; turned, it is lit; two quick taps
-- (or a tap on a lit choice) give it back to the program. See scripture/brain/cells/jd990.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 14, 214, 1612, 394      -- the open page's room
local T, open, listing, bank, heat, link, shelf = "a", "envelopes", false, 0, 0, false, 0
local letters4 = { "a", "b", "c", "d" }
local hue = { a = pink, b = cyan, c = yellow, d = green }
local function id(x) return T .. "." .. x end
local function at(i) return max(0, floor(param.at(i) + 0.5)) end   -- no less while the cell has not told yet
local function sounds(t) return at("layer") >> (t:byte() - 97) & 1 == 1 end

-- LINK: what is set on one tone is set on all four
local set = param.set
param.set = function(i, v)
  set(i, v)
  local t, rest = i:match("^([abcd])%.(.+)$")
  if link and t then for _, o in ipairs(letters4) do if o ~= t then set(o .. "." .. rest, v) end end end
end

function nameOf(i)
  local info = infoOf(i)
  local kind = i:match("^[abcd]%.([pfa]e)%.")
  return info.group .. " " .. (kind == "pe" and "PITCH " or kind == "fe" and "FILTER " or kind == "ae" and "AMP " or "") .. info.label
end

-- ---- what the pages are made of

local shapes = {
  pitch = { "pe", 3, { { nil, "l0" }, { "t1", "l1" }, { "t2", "sus" }, { "t3", "l3" } } },
  filter = { "fe", 3, { { "t1", "l1" }, { "t2", "l2" }, { "t3", "sus" }, { "t4", "l4" } } },
  amp = { "ae", 3, { { "t1", "l1" }, { "t2", "l2" }, { "t3", "sus" }, { "t4", nil } } },
}
local stepsOf = {}
for name, e in pairs(shapes) do
  stepsOf[name] = {}
  for _, t in ipairs(letters4) do
    local steps = {}
    for i, p in ipairs(e[3]) do steps[i] = { time = p[1] and t .. "." .. e[1] .. "." .. p[1], level = p[2] and t .. "." .. e[1] .. "." .. p[2] } end
    stepsOf[name][t] = steps
  end
end
local function env(name, x, y, w, h, c, words)
  local ghosts = {}
  for _, t in ipairs(letters4) do if t ~= T and sounds(t) then ghosts[#ghosts + 1] = { stepsOf[name][t], hue[t] } end end
  envelope(stepsOf[name][T], shapes[name][2], x, y, w, h, c, { ghosts = ghosts, middle = name == "pitch", words = words })
end
local function heading(text, x, y, w, c)
  rect(x, y, w, 20, { colour = tint(c, 0.5), fill = true })
  write(text, x + 8, y + 10, w - 16, 2, white, -1)
end
local short = {   -- where the whole name is too long to be read over a dial
  ["flt.key"] = "BY KEY", ["lfo1.cutoff"] = "LFO1", ["lfo2.cutoff"] = "LFO2", ["lfo1.level"] = "LFO1", ["lfo2.level"] = "LFO2",
  ["patch.level"] = "LEVEL", ["patch.pan"] = "PAN", ["analog.feel"] = "ANALOG", ["porta.time"] = "GLIDE",
}
local onLfo = { rate = "RATE", delay = "DELAY", fade = "FADE", pitch = "PITCH", cutoff = "CUTOFF", level = "LEVEL" }
local function row(list, x, y, w, h, c, lfo)   -- dials beside each other, sharing the room
  local each = min(w / #list, 170)
  for i, d in ipairs(list) do
    dial(d, x + (i - 1) * each, y, each, h, c, lfo and onLfo[d:match("[^.]+$")] or short[(d:gsub("^[abcd]%.", ""))])
  end
end

local function onOff(i, name, c) return { i, { "OFF", "ON" }, c, 0, name } end

-- the filter's curve: across its cutoff, up its resonance
local function response(x, y, w, h, c)
  screen(x, y, w, h, c)
  local mode, cut, reso = at(id("flt.mode")), at(id("flt.cutoff")) / 100, at(id("flt.reso")) / 100
  local points = {}
  for i = 0, 80 do
    local f = 2 ^ ((i / 80 - (0.06 + 0.88 * cut)) * 9)
    local q = 1.2 - 1.08 * reso
    local under = sqrt((1 - f * f) ^ 2 + (q * f) ^ 2)
    local g = (mode == 2 and 1 or mode == 0 and f * f or q * f) / under
    local db = max(-40, min(18, 20 * log(max(g, 1e-6), 10))) * (mode == 1 and 0.8 or 1)
    points[#points + 1], points[#points + 2] = x + w * i / 80, y + h * 0.36 - db / 58 * h * 0.9
  end
  for i = 2, #points, 2 do points[i] = max(y + 4, min(y + h - 4, points[i])) end
  path(points, c, 3, 6, y + h, tint(c, 0.16))
  local ci, ri = id("flt.cutoff"), id("flt.reso")
  if tap(x, y, w, h) then
    touched = ci
    if last.id == "curve" and frame - last.at < 25 then letGo(ci) letGo(ri) last.at = -100
    else grab = { id = "curve", x = px, y = py, value = 0, moved = false, a = shareOf(ci), b = shareOf(ri) } last.id, last.at = "curve", frame end
  end
  local mine = held("curve")
  if mine then
    local dx, dy = dragged()
    if dx then place(ci, grab.a + dx / (w * 0.88)) place(ri, grab.b - dy / (h - 40)) touched = abs(dy) > abs(dx) and ri or ci end
  end
  local hx, hy = x + w * (0.06 + 0.88 * cut), y + h - 18 - (h - 40) * reso
  rect(hx - 10, hy - 10, 20, 20, { colour = tint(white, mine and 1 or 0.85), fill = true, glow = mine and 12 or 5 })
end

local function lfoWave(n, x, y, w, h, c)
  screen(x, y, w, h, c)
  local kind, rate, offset = at(id(n .. ".wave")), at(id(n .. ".rate")) / 100, at(id(n .. ".offset"))
  local fade, wait = at(id(n .. ".fade")) - 50, min(at(id(n .. ".delay")), 100) / 100
  local points, turns, base = {}, 1.5 + rate * 9, offset == 0 and -0.5 or offset == 2 and 0.5 or 0
  for i = 0, 150 do
    local t = i / 150
    local p = (t * turns) % 1
    local v
    if kind == 0 then v = p < 0.5 and 4 * p - 1 or 3 - 4 * p
    elseif kind == 1 then v = sin(2 * math.pi * p)
    elseif kind == 2 then v = 1 - 2 * p
    elseif kind == 3 then v = p < 0.5 and 1 or -1
    elseif kind == 4 then v = max(-1, min(1, 2.4 * (p < 0.5 and 4 * p - 1 or 3 - 4 * p)))
    elseif kind == 5 then v = 2 * share(floor(t * turns) + 3) - 1
    elseif kind == 6 then local k = floor(t * turns) v = 2 * (share(k + 3) * (1 - p) + share(k + 4) * p) - 1
    else v = 2 * share(floor(t * turns * 6) + 11) - 1 end
    local size = 1
    if fade ~= 0 then
      local at0 = (t - 0.35 * wait) / (0.05 + abs(fade) / 60)
      size = max(0, min(1, at0))
      if fade < 0 then size = 1 - size end
    elseif t < 0.35 * wait then size = 0 end
    points[#points + 1], points[#points + 2] = x + 6 + (w - 12) * t, y + h / 2 - (v * 0.62 + base * 0.6) * size * (h / 2 - 8)
  end
  path(points, c, 3, 6)
end

-- ---- a tone's pages

local pages = {}

function pages.wave()
  local c, have, now = hue[T], floor(meter.get("waves") + 0.5), at(id("wave"))
  -- the waves, sixty-five to a shelf
  if not grab and touched == id("wave") and pressed then shelf = min(2, now // 65) end
  for i = 0, 2 do
    local x = BX + 12 + i * 160
    if tap(x, BY + 8, 152, 34) then shelf = i end
    box(x, BY + 8, 152, 34, c, shelf == i)
    write(string.format("%d-%d", i * 65 + 1, i * 65 + 65), x, BY + 26, 152, 2.5, white, 0)
  end
  write(have == 0 and "NO WAVE ROMS: SEE THE README" or have < 195 and "THE DIM ONES ARE IN THE JD-990'S OWN ROMS" or "", BX + 506, BY + 26, 500, 2, tint(dim, 1), -1)
  local cw, ch = 1000 / 5, (BH - 56) / 13
  for k = 0, 64 do
    local n = shelf * 65 + k
    local x, y = BX + 12 + (k // 13) * cw, BY + 50 + (k % 13) * ch
    local lit, here = n == now, n < have
    if tap(x, y, cw - 4, ch) then
      touched = id("wave")
      if lit and changed(id("wave")) then letGo(id("wave")) else param.set(id("wave"), n) end
    end
    if lit then rect(x, y + 1, cw - 6, ch - 2, { colour = tint(c, 0.85), fill = true, glow = 6 }) end
    for _, t in ipairs(letters4) do   -- where the other tones are
      if t ~= T and sounds(t) and at(t .. ".wave") == n then rect(x + cw - 18, y + 7, 8, ch - 14, { colour = hue[t], fill = true }) end
    end
    write(string.format("%03d", n + 1), x + 5, y + ch / 2, 34, 2, lit and night or tint(c, here and 0.8 or 0.35), -1)
    write(waveNames[n + 1], x + 46, y + ch / 2, cw - 66, 2, lit and night or tint(white, here and 1 or 0.35), -1)
  end
  local x = BX + 1026
  choices({ { id("delay.mode"), { "NORMAL", "HOLD", "OFF N", "OFF D", "PLAY" }, orange, 0, "THE TONE STARTS" } }, x, BY + 8, 574, 54)
  choices({ onOff(id("sync"), "SYNC", violet), { T < "c" and "struct.ab" or "struct.cd", { "1", "2", "3", "4", "5", "6" }, violet, 0, T < "c" and "HOW A AND B MEET" or "HOW C AND D MEET" } }, x, BY + 72, 574, 54)
  row({ id("delay.time"), id("fxm.colour"), id("fxm.depth") }, x, BY + 140, 574, 160, orange)
  local kind = at(T < "c" and "struct.ab" or "struct.cd")
  local one, two = T < "c" and "A" or "C", T < "c" and "B" or "D"
  -- the pair's way through ring modulator and filters, as the structure has it
  local ways = { one .. "  AND  " .. two .. "  APART", one .. " + " .. two .. "  THROUGH BOTH FILTERS", one .. " x " .. two .. "  RING", one .. " x " .. two .. " + " .. two, one .. " FILTERED x " .. two, one .. " FILTERED x " .. two .. " + " .. two }
  box(x, BY + 312, 562, 66, violet, false)
  write("TYPE " .. kind + 1, x + 12, BY + 345, 90, 2.5, violet, -1)
  write(ways[kind + 1], x + 110, BY + 345, 440, 2.5, white, -1)
end

function pages.pitch()
  env("pitch", BX + 12, BY + 12, 900, 210, hue[T], true)
  heading("PITCH ENVELOPE", BX + 12, BY + 230, 900, hue[T])
  row({ id("pitch.env"), id("pe.velocity"), id("pe.veltime"), id("pe.keytime") }, BX + 12, BY + 254, 900, 132, hue[T])
  row({ id("coarse"), id("fine"), id("random"), id("pitch.key") }, BX + 930, BY + 12, 670, 170, violet)
  row({ id("lfo1.pitch"), id("lfo2.pitch") }, BX + 930, BY + 210, 340, 170, orange)
  choices({ onOff(id("bend"), "FOLLOWS THE BENDER", red) }, BX + 1300, BY + 210, 290, 60)
end

function pages.filter()
  local c = hue[T]
  choices({ { id("flt.mode"), { "HPF", "BPF", "LPF" }, c, 0, "FILTER" } }, BX + 12, BY + 8, 520, 54)
  response(BX + 12, BY + 70, 520, 176, c)
  env("filter", BX + 546, BY + 12, 1054, 234, c, true)
  row({ id("flt.cutoff"), id("flt.reso"), id("flt.key"), id("lfo1.cutoff"), id("lfo2.cutoff") }, BX + 12, BY + 254, 700, 134, violet)
  row({ id("flt.env"), id("fe.velocity"), id("fe.veltime"), id("fe.keytime") }, BX + 840, BY + 254, 680, 134, c)
end

function pages.amp()
  local c = hue[T]
  choices({ { id("curve"), { "1", "2", "3", "4", "5", "6", "7" }, orange, 0, "VELOCITY CURVE" }, onOff(id("hold"), "HOLD PEDAL", red) }, BX + 12, BY + 8, 520, 54)
  -- louder or softer from a key on
  screen(BX + 12, BY + 70, 520, 110, violet)
  local side, from, by = at(id("bias.side")), at(id("bias.point")) / 127, (at(id("bias.level")) - 10) / 10
  local points = {}
  for i = 0, 64 do
    local k = i / 64
    local d = k > from and (side ~= 1 and k - from or 0) or (side ~= 0 and from - k or 0)
    points[#points + 1], points[#points + 2] = BX + 12 + 520 * k, max(BY + 74, min(BY + 176, BY + 125 - by * d * 160))
  end
  path(points, violet, 3, 6, BY + 180, tint(violet, 0.15))
  line(BX + 12 + 520 * from, BY + 70, BX + 12 + 520 * from, BY + 180, tint(white, 0.6), 2)
  choices({ { id("bias.side"), { "UPPER", "LOWER", "BOTH" }, violet, 0, "LEVEL OVER THE KEYS, SIDE" } }, BX + 12, BY + 188, 420, 56)
  env("amp", BX + 546, BY + 12, 1054, 234, c, true)
  row({ id("bias.point"), id("bias.level"), id("amp.pan"), id("pan.key"), id("lfo1.level"), id("lfo2.level") }, BX + 12, BY + 254, 810, 134, violet)
  row({ id("amp.level"), id("ae.velocity"), id("ae.veltime"), id("ae.keytime") }, BX + 900, BY + 254, 680, 134, c)
end

function pages.envelopes()
  local each = (BW - 24 - 28) / 3
  for i, e in ipairs({ { "pitch", "PITCH", "pitch.env" }, { "filter", "FILTER", "flt.env" }, { "amp", "AMP", "amp.level" } }) do
    local x = BX + 12 + (i - 1) * (each + 14)
    heading(e[2] .. " ENVELOPE", x, BY + 10, each, hue[T])
    env(e[1], x, BY + 34, each, BH - 118, hue[T], true)
    bar(id(e[3]), x + 6, BY + BH - 74, each - 12, 62, hue[T], e[3] == "amp.level" and "TONE LEVEL" or "HOW MUCH OF IT")
  end
end

function pages.lfo()
  for n = 1, 2 do
    local l, x, w, c = "lfo" .. n, BX + 12 + (n - 1) * 800, 788, n == 1 and orange or violet
    heading("LFO " .. n, x, BY + 8, w, c)
    choices({ { id(l .. ".wave"), { "TRI", "SIN", "SAW", "SQU", "TRP", "S+H", "RND", "CHS" }, c, 0, "WAVE" }, { id(l .. ".offset"), { "+", "0", "-" }, c, 0, "OFFSET" }, onOff(id(l .. ".key"), "BY KEY", c) }, x, BY + 34, w, 54)
    lfoWave(l, x, BY + 96, w, 134, c)
    row({ id(l .. ".rate"), id(l .. ".delay"), id(l .. ".fade"), id(l .. ".pitch"), id(l .. ".cutoff"), id(l .. ".level") }, x, BY + 240, w, 146, c, true)
  end
end

local from6 = { "MOD", "AFTER", "EXP", "BREATH", "BEND", "FOOT" }
function pages.control()
  for n = 1, 2 do
    local x, c = BX + 12 + (n - 1) * 800, n == 1 and red or orange
    choices({ { "src" .. n, from6, c, 0, "SOURCE " .. n .. ", FOR ALL FOUR TONES" } }, x, BY + 8, 788, 52)
    for i = 1, 4 do
      local y = BY + 70 + (i - 1) * 56
      write("TO", x, y + 25, 40, 2.5, tint(c, 0.9), 0)
      strip(id("c" .. n .. ".to" .. i), x + 46, y, 330, 48, c)
      bar(id("c" .. n .. ".by" .. i), x + 392, y, 390, 48, hue[T], "DEPTH")
    end
    -- the effects have two of their own
    local f, y = "fxc" .. n, BY + 312
    heading("INTO THE EFFECTS " .. n, x, y - 10, 788, blue)
    strip(f .. ".source", x, y + 18, 230, 48, blue)
    strip(f .. ".to", x + 240, y + 18, 230, 48, blue)
    bar(f .. ".depth", x + 484, y + 18, 298, 48, blue, "DEPTH")
  end
end

-- ---- the patch's pages

-- a tone's keys: a hundred and twenty-eight, both ends dragged
local function keys(t, x, y, w, h)
  local c, low, high = hue[t], t .. ".key.low", t .. ".key.high"
  local each, a, b = w / 128, at(low), at(high)
  rect(x, y, w, h, { colour = "#05050f", fill = true })
  for o = 0, 10 do line(x + o * 12 * each, y, x + o * 12 * each, y + h, tint(white, o == 5 and 0.5 or 0.16), 1) end
  rect(x + a * each, y + 4, max(3, (b - a + 1) * each), h - 8, { colour = tint(c, sounds(t) and 0.55 or 0.2), fill = true, glow = 5 })
  rect(x, y, w, h, { colour = tint(c, 0.55), thick = 2 })
  if tap(x, y, w, h) then
    local k = ((px - ox) / s - x) / each
    local near = abs(k - a) < abs(k - b) and low or high
    if a == b then near = k < a and low or high end
    touched = near
    if last.id == near and frame - last.at < 25 then letGo(near) last.at = -100
    else grab = { id = near, x = px, y = py, value = at(near), moved = false } last.id, last.at = near, frame end
  end
  for _, e in ipairs({ low, high }) do
    if held(e) then
      local dx = dragged()
      if dx then
        local v = floor(grab.value + dx / each + 0.5)
        param.set(e, e == low and max(0, min(at(high), v)) or max(at(low), min(127, v)))
      end
    end
    local ex = x + (e == low and at(low) or at(high) + 1) * each
    rect(ex - 5, y, 10, h, { colour = held(e) and white or changed(e) and c or "#dcd6ff", fill = true })
  end
  write(param.text(low), x + a * each + 10, y + h / 2, 70, 2.5, white, -1)
  write(param.text(high), x + (b + 1) * each - 80, y + h / 2, 70, 2.5, white, 1)
end

function pages.keys()
  local tall = (BH - 34) / 4
  write("THE KEYS THAT PLAY EACH TONE", BX + 170, BY + 17, 800, 2, tint(dim, 1), -1)
  write("AND HOW HARD THEY ARE PLAYED", BX + 1010, BY + 17, 580, 2, tint(dim, 1), -1)
  for i, t in ipairs(letters4) do
    local y = BY + 30 + (i - 1) * tall
    if tap(BX + 12, y, 140, tall - 10) then T = t end
    box(BX + 12, y, 140, tall - 10, hue[t], T == t)
    write("TONE " .. t, BX + 12, y + tall / 2 - 5, 140, 3, white, 0)
    keys(t, BX + 170, y, 820, tall - 10)
    choices({ { t .. ".vel.range", { "ALL", "LOWER", "UPPER" }, hue[t], 0, "VELOCITY" } }, BX + 1010, y, 270, tall - 12)
    bar(t .. ".vel.point", BX + 1296, y, 145, tall - 12, hue[t], "POINT")
    bar(t .. ".vel.fade", BX + 1454, y, 145, tall - 12, hue[t], "FADE")
  end
end

function pages.patch()
  row({ "patch.level", "patch.pan", "analog.feel", "bend.down", "bend.up", "porta.time" }, BX + 12, BY + 8, 780, 146, cyan)
  choices({ onOff("porta.on", "PORTAMENTO", orange), { "porta.mode", { "ALWAYS", "LEGATO" }, orange, 0, "GLIDES" }, { "porta.type", { "TIME", "RATE" }, orange, 0, "BY" } }, BX + 12, BY + 166, 780, 58)
  choices({ onOff("solo.on", "SOLO", red), onOff("solo.legato", "LEGATO", red), { "solo.sync", { "OFF", "A", "B", "C", "D" }, red, 0, "SYNC MASTER" } }, BX + 12, BY + 236, 780, 58)
  choices({ { "octave", { "-1", "0", "+1" }, cyan, 0, "OCTAVE" }, { "priority", { "LAST", "LOUDEST" }, cyan, 0, "KEEPS THE VOICES" } }, BX + 12, BY + 306, 780, 58)
  -- the equaliser
  local x, w = BX + 816, 784
  screen(x, BY + 8, w, 146, yellow)
  local fl, fm, fh = at("eq.low.freq") == 0 and 200 or 400, 200 * 2 ^ (at("eq.mid.freq") / 3), at("eq.high.freq") == 0 and 4000 or 8000
  local q = ({ 0.5, 1, 2, 4, 9 })[at("eq.mid.q") + 1]
  local gl, gm, gh, points = at("eq.low.gain") - 15, at("eq.mid.gain") - 15, at("eq.high.gain") - 15, {}
  for i = 0, 90 do
    local f = 30 * 600 ^ (i / 90)
    local d = log(f / fm) / log(2) * q
    local db = gl / (1 + (f / fl) ^ 2) + gh / (1 + (fh / f) ^ 2) + gm / (1 + d * d * 2)
    points[#points + 1], points[#points + 2] = x + w * i / 90, max(BY + 12, min(BY + 150, BY + 81 - db / 18 * 66))
  end
  path(points, yellow, 3, 6, BY + 81, tint(yellow, 0.16))
  choices({ { "eq.low.freq", { "200", "400" }, red, 0, "LOW Hz" }, { "eq.mid.q", { "0.5", "1", "2", "4", "9" }, yellow, 0, "MID Q" }, { "eq.high.freq", { "4k", "8k" }, cyan, 0, "HIGH Hz" } }, x, BY + 166, w, 58)
  row({ "eq.low.gain", "eq.mid.freq", "eq.mid.gain", "eq.high.gain" }, x, BY + 236, w, 150, yellow)
end

-- ---- the effects: blocks in their order, each with the switch of its place

local fx = {
  D = { "DISTORTION", red, { "dst.drive", "dst.level" } }, P = { "PHASER", violet, { "pha.manual", "pha.rate", "pha.depth", "pha.reso", "pha.mix" } },
  S = { "SPECTRUM", yellow, { "spc.width" } }, E = { "ENHANCER", cyan, { "enh.sens", "enh.mix" } },
}
-- another place for a block: the two change places with their switches
local function swap(group, orders, order, i, k)
  local a, b = orders[order + 1]:sub(i, i), orders[order + 1]:sub(k, k)
  local want = orders[order + 1]:gsub(".", { [a] = b, [b] = a })
  for n, o in ipairs(orders) do if o == want then param.set(group .. ".order", n - 1) end end
  local si, sk = at(group .. "." .. i), at(group .. "." .. k)
  param.set(group .. "." .. i, sk) param.set(group .. "." .. k, si)
  touched = group .. ".order"
end
local function blocks(group, orders, x, y, w, h, names, body, wides)
  local order = at(group .. ".order")
  local list, n = orders[order + 1], #orders[1]
  local all = 0
  for i = 1, n do all = all + wides[list:sub(i, i)] end
  for i = 1, n do
    local key = list:sub(i, i)
    local b, sw = names[key], group .. "." .. i
    local bw, on = (w - (n - 1) * 22) * wides[key] / all, at(sw) == 1
    if i > 1 then line(x - 22, y + 24, x, y + 24, tint(white, 0.7), 3, heat * 8) end
    box(x, y, bw, h, b[2], false)
    rect(x, y, bw, 46, { colour = tint(b[2], on and 0.8 or 0.16), fill = true, glow = on and 6 or 0 })
    if tap(x + 44, y, bw - 88, 46) then param.set(sw, on and 0 or 1) touched = sw end
    write(b[1], x + 46, y + 16, bw - 92, 2.5, on and night or b[2], 0)
    write(on and "ON" or "OFF", x + 46, y + 35, bw - 92, 2, on and night or tint(white, 0.6), 0)
    if i > 1 then write("<", x, y + 24, 44, 4, on and night or b[2], 0) if tap(x, y, 44, 46) then swap(group, orders, order, i, i - 1) end end
    if i < n then write(">", x + bw - 44, y + 24, 44, 4, on and night or b[2], 0) if tap(x + bw - 44, y, 44, 46) then swap(group, orders, order, i, i + 1) end end
    body[key](x + 8, y + 54, bw - 16, h - 60, b[2])
    x = x + bw + 22
  end
end

local bodyA = {}
function bodyA.D(x, y, w, h, c)
  write("TYPE", x, y + 8, w, 2, c, -1)
  strip("dst.type", x, y + 16, w, 44, c)
  row(fx.D[3], x, y + 80, w, h - 90, c)
end
function bodyA.P(x, y, w, h, c)
  local half = (h - 14) / 2
  row({ "pha.manual", "pha.rate", "pha.depth" }, x, y, w, half, c)
  row({ "pha.reso", "pha.mix" }, x + w / 6, y + half + 10, w * 2 / 3, half, c)
end
function bodyA.S(x, y, w, h, c)
  for i, n in ipairs({ "250", "500", "1k", "2k", "4k", "8k" }) do fader("spc." .. i, x + (i - 1) * w / 6, y, w / 6, h - 64, c, n, true) end
  choices({ { "spc.width", { "1", "2", "3", "4", "5" }, c, 0, "WIDTH" } }, x, y + h - 58, w, 52)
end
function bodyA.E(x, y, w, h, c) dial("enh.sens", x, y, w, h / 2 - 8, c) dial("enh.mix", x, y + h / 2, w, h / 2 - 8, c) end
pages["fx a"] = function() blocks("fxa", ordersA, BX + 12, BY + 10, BW - 24, BH - 20, fx, bodyA, { D = 0.8, P = 1.1, S = 1.35, E = 0.55 }) end

local fxb = { C = { "CHORUS", green }, D = { "DELAY", cyan }, R = { "REVERB", pink } }
local bodyB = {}
function bodyB.C(x, y, w, h, c)
  local half = (h - 10) / 2
  row({ "cho.rate", "cho.depth", "cho.level" }, x, y, w, half, c)
  row({ "cho.delay", "cho.feedback" }, x + w / 6, y + half + 8, w * 2 / 3, half, c)
end
-- a tap's time in milliseconds: its display's words, or for a note a guess at 120 BPM
local function tapTime(i)
  local t = param.text(i)
  local n = tonumber(t:match("^([%d.]+) ms")) if n then return n end
  n = tonumber(t:match("^([%d.]+) s")) if n then return n * 1000 end
  local a, b, more = t:match("^(%d+)/(%d+)(.?)")
  if a then return 2000 * a / b * (more == "T" and 2 / 3 or more == "." and 1.5 or 1) end
  return 0
end
function bodyB.D(x, y, w, h, c)
  choices({ { "dly.mode", { "NORMAL", "MIDI", "MANUAL" }, c, 0, "TEMPO" } }, x, y, w * 0.55, 48)
  bar("dly.feedback", x + w * 0.6, y, w * 0.4, 50, c)
  local sy, sh = y + 58, 84
  screen(x, sy, w, sh, c)
  local back, loop = abs(at("dly.feedback") - 49) / 50, max(1, tapTime("dly.c.time"))
  for i, l in ipairs({ { "dly.l", violet, -1 }, { "dly.c", white, 0 }, { "dly.r", pink, 1 } }) do
    local size = at(l[1] .. ".level") / 100
    for k = 0, 12 do
      local px1, tall = x + 6 + (tapTime(l[1] .. ".time") + k * loop) / 2400 * (w - 16), size * back ^ k * (sh / 2 - 6)
      if px1 < x + w - 8 and tall > 1 and (k == 0 or back > 0.02) then
        if l[3] <= 0 then rect(px1, sy + sh / 2 - tall, 6, tall, { colour = tint(l[2], 0.9), fill = true }) end
        if l[3] >= 0 then rect(px1, sy + sh / 2, 6, tall, { colour = tint(l[2], 0.9), fill = true }) end
      end
    end
  end
  local each, top = w / 6, sy + sh + 8
  for i, n in ipairs({ "l", "c", "r" }) do
    local name, col = ({ "LEFT", "CENTRE", "RIGHT" })[i], ({ violet, c, pink })[i]
    dial("dly." .. n .. ".time", x + (i - 1) * 2 * each, top, each, y + h - top, col, name)
    dial("dly." .. n .. ".level", x + ((i - 1) * 2 + 1) * each, top, each, y + h - top, col, "LEVEL")
  end
end
function bodyB.R(x, y, w, h, c)
  write("TYPE", x, y + 8, w, 2, c, -1)
  strip("rev.type", x, y + 16, w * 0.5 - 8, 42, c)
  screen(x + w * 0.5, y, w * 0.5, 58, c)
  local long, pre, kind = 0.08 + at("rev.time") / 99 * 0.85, at("rev.predelay") / 120 * 0.12, at("rev.type")
  for i = 0, 39 do
    local t = i / 40
    if t >= pre then
      local e = kind == 6 and (t - pre < long * 0.6 and 0.9 or 0) or kind == 7 and (t - pre < long and (t - pre) / long or 0) or math.exp(-3.4 * (t - pre) / long)
      local tall = e * (0.7 + 0.3 * share(i + 5)) * 48
      if tall > 1 then rect(x + w * 0.5 + 6 + t * (w * 0.5 - 12), y + 54 - tall, max(2, w / 100), tall, { colour = tint(c, 0.4 + 0.5 * e), fill = true }) end
    end
  end
  local half = (h - 76) / 2
  row({ "rev.time", "rev.level", "rev.early" }, x, y + 66, w, half, c)
  row({ "rev.predelay", "rev.damp" }, x + w / 6, y + 74 + half, w * 2 / 3, half, c)
end
pages["fx b"] = function()
  blocks("fxb", ordersB, BX + 12, BY + 10, BW - 196, BH - 20, fxb, bodyB, { C = 0.75, D = 1.2, R = 0.8 })
  fader("fx.balance", BX + BW - 162, BY + 10, 150, BH - 20, orange, "DRY / EFFECTS")
end

-- the keys a finger plays, and what stands in for a player's hands
local down1, lowest = nil, 48
function pages.play()
  row({ "bend", "wheel", "touch", "velocity" }, BX + 12, BY + 8, 640, 160, red)
  strip("channel", BX + 700, BY + 40, 300, 48, blue)
  write("MIDI CHANNEL IT LISTENS TO", BX + 700, BY + 26, 300, 2, tint(blue, 1), -1)
  write("NOTES SENT TO " .. (core.slot():match("^poly") and "POLY" or "VACMOD") .. " IN THE MIDI HUB PLAY IT,", BX + 700, BY + 116, 880, 2, tint(dim, 1), -1)
  write("AND SO DO THE KEYS BELOW", BX + 700, BY + 140, 880, 2, tint(dim, 1), -1)
  strip("note", BX + 1020, BY + 40, 300, 48, orange)
  write("THE KEYBOARD'S LOWEST KEY IS BY THIS NOTE", BX + 1020, BY + 26, 560, 2, tint(orange, 1), -1)
  local x, y, w, h, first = BX + 12, BY + 184, BW - 24, BH - 196, lowest
  if not down1 then first = floor(pick("note") / 12) * 12 lowest = first end
  local white1, n, hit = { 0, 2, 4, 5, 7, 9, 11 }, 21, nil
  local each = w / n
  for i = 0, n - 1 do
    local k = first + 12 * (i // 7) + white1[i % 7 + 1]
    if down and over(x + i * each, y, each, h) then hit = k end
  end
  for i = 0, n - 1 do
    if i % 7 ~= 2 and i % 7 ~= 6 and down and over(x + (i + 0.68) * each, y, each * 0.64, h * 0.6) then hit = first + 12 * (i // 7) + white1[i % 7 + 1] + 1 end
  end
  if grab then hit = nil end
  if hit and hit <= 127 and (pressed or down1) then
    if down1 ~= hit then   -- another key: the last one up first, for a frame
      if down1 and param.get("hit") > 0.5 then param.set("hit", 0) else param.set("note", hit) param.set("hit", 1) down1 = hit end
    end
  elseif down1 then param.set("hit", 0) down1 = nil end
  for i = 0, n - 1 do
    local k = first + 12 * (i // 7) + white1[i % 7 + 1]
    rect(x + i * each, y, each - 4, h, { colour = tint(down1 == k and pink or white, down1 == k and 0.9 or 0.16), fill = true, glow = down1 == k and 12 or 0 })
    rect(x + i * each, y, each - 4, h, { colour = tint(pink, 0.7), thick = 2 })
    if i % 7 == 0 then write("C" .. k // 12 - 1, x + i * each, y + h - 16, each - 4, 2, tint(white, 0.7), 0) end
  end
  for i = 0, n - 1 do
    if i % 7 ~= 2 and i % 7 ~= 6 then
      local k = first + 12 * (i // 7) + white1[i % 7 + 1] + 1
      rect(x + (i + 0.68) * each, y, each * 0.62, h * 0.6, { colour = down1 == k and cyan or night, fill = true, glow = down1 == k and 12 or 0 })
      rect(x + (i + 0.68) * each, y, each * 0.62, h * 0.6, { colour = tint(cyan, 0.8), thick = 2 })
    end
  end
end

-- ---- the program and its list

local function choose(p)   -- another program: every value its own again
  for _, i in ipairs(param.list()) do if infoOf(i).follows and param.get(i) >= 0 then set(i, infoOf(i).default) end end
  set("program", p % 192)
end
local banks = { "INTERNAL", "PRESET A", "PRESET B" }
local function programs()
  rect(BX, 98, BW, 512, { colour = "#070716", fill = true })
  rect(BX, 98, BW, 512, { colour = cyan, thick = 2 })
  local shown = listing == "shown"
  for i = 0, 2 do
    local x = BX + 10 + i * 230
    if shown and tap(x, 106, 220, 44) then bank = i end
    box(x, 106, 220, 44, cyan, bank == i)
    write(banks[i + 1], x, 128, 220, 3, white, 0)
  end
  local have = floor(meter.get("waves") + 0.5)
  if have < 195 then write("A RED MARK: A TONE THAT NEEDS THE JD-990'S OWN WAVES", BX + 720, 128, 870, 2, tint(red, 1), -1) end
  local now, cw, ch = pick("program"), (BW - 16) / 4, 446 / 16
  for k = 0, 63 do
    local i, x, y = bank * 64 + k, BX + 8 + (k // 16) * cw, 156 + (k % 16) * ch
    if shown and tap(x, y, cw, ch) then choose(i) listing = false return end
    if i == now then rect(x, y + 1, cw - 8, ch - 3, { colour = tint(cyan, 0.85), fill = true, glow = 6 }) end
    local miss, all = programWaves[i + 1][1], programWaves[i + 1][2]
    if have == 0 then miss = all elseif have >= 195 then miss = 0 end
    write(string.format("%d-%d", k // 8 + 1, k % 8 + 1), x + 8, y + ch / 2, 40, 2, i == now and night or tint(pink, 0.9), -1)
    write(programNames[i + 1], x + 56, y + ch / 2, cw - 130, 2.5, i == now and night or tint(white, miss >= all and 0.4 or 1), -1)
    for m = 1, miss do rect(x + cw - 14 - m * 14, y + ch / 2 - 5, 10, 10, { colour = red, fill = true }) end
  end
  listing = "shown"
end

-- ---- the whole

local tabs = { "wave", "pitch", "filter", "amp", "envelopes", "lfo", "control", "keys", "patch", "fx a", "fx b", "play" }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  heat = max(min(1, meter.get("out") * 1.5), heat * 0.9)
  sky(w, h, heat, { pink, cyan, violet, orange })
  title("JD-990", 18, 34, 240, 6, heat)
  write("ROLAND'S FIRMWARE, UNSEEN", 18, 68, 236, 2, tint(dim, 1), -1)

  -- the program
  local p, loading, own = pick("program"), meter.get("busy") > 0.5, 0
  for _, i in ipairs(param.list()) do if changed(i) then own = own + 1 end end
  if button("<", 266, 10, 56, 76, cyan) then choose(p + 191) end
  if button(">", 846, 10, 56, 76, cyan) then choose(p + 1) end
  box(328, 10, 512, 76, cyan, listing and true or false)
  write(string.format("%s%d%d", ({ "I", "A", "B" })[p // 64 + 1], p % 64 // 8 + 1, p % 8 + 1), 340, 48, 100, 6, pink, -1, 6)
  write(param.text("program"), 446, 40, 384, 4.5, loading and tint(white, 0.5) or white, -1, 5)
  write(own > 0 and own .. " CHANGED, TAP TO PICK A PROGRAM" or "TAP TO PICK A PROGRAM", 446, 72, 384, 2, tint(own > 0 and yellow or dim, 1), -1)
  if own > 0 and button("RESET", 910, 10, 150, 36, yellow) then choose(p) end
  local have = floor(meter.get("waves") + 0.5)
  write(have .. " OF 195 WAVES", 912, 66, 150, 2, tint(have == 195 and green or have > 0 and orange or red, 1), -1)
  local alone = core.slot():match("^poly") ~= nil   -- the POLY page's: no sound comes in, and the page has its switch
  if not alone then switch("input", "INPUT", 1076, 10, 190, 76, green, "PASSES BY", "INTO EFFECTS") end
  switch("analog", "ANALOG OUT", alone and 1466 or 1276, 10, 160, 76, violet, "OFF", "ON")
  if not alone then switch("power", "POWER", 1446, 10, 180, 76, red, "OFF", "ON") end
  if tap(328, 10, 512, 76) then listing = not listing if listing then bank = p // 64 end end

  if listing then programs()
  else
    -- the tones: one open, each with its switch
    for i, t in ipairs(letters4) do
      local x, on, c = BX + (i - 1) * 340, sounds(t), hue[t]
      if tap(x, 98, 256, 58) then T = t if open == "keys" or open == "patch" or open == "play" or open:sub(1, 2) == "fx" then open = "envelopes" end end
      box(x, 98, 256, 58, c, T == t)
      write(t, x + 12, 128, 40, 6, on and c or tint(c, 0.4), -1, on and 5 or 0)
      write(param.text(t .. ".wave"), x + 60, 117, 188, 3, tint(white, on and 1 or 0.4), -1)
      write("LEVEL " .. param.text(t .. ".amp.level"), x + 60, 142, 188, 2, tint(white, on and 0.7 or 0.3), -1)
      if tap(x + 260, 98, 66, 58) then param.set("layer", at("layer") ~ (1 << (i - 1))) touched = "layer" end
      box(x + 260, 98, 66, 58, c, on)
      write(on and "ON" or "OFF", x + 260, 128, 66, 3, on and white or tint(c, 0.8), 0)
    end
    if tap(BX + 1364, 98, 248, 58) then link = not link end
    box(BX + 1364, 98, 248, 58, orange, link)
    write("LINK", BX + 1376, 118, 224, 3, link and white or orange, 0)
    write(link and "ALL FOUR TONES AT ONCE" or "ONE TONE AT A TIME", BX + 1376, 142, 224, 2, tint(white, 0.8), 0)
    -- the pages
    local each = (BW - 20) / 12
    for i, t in ipairs(tabs) do
      local x, c = BX + (i - 1) * each + (i > 7 and 20 or 0), i <= 7 and hue[T] or blue
      if tap(x, 164, each - 6, 42) then open = t end
      box(x, 164, each - 6, 42, c, open == t)
      write(t, x + 4, 186, each - 14, 2.5, open == t and white or tint(c, 1), 0, open == t and 5 or 0)
    end
    for i, t in ipairs(tabs) do if t == open then box(BX, BY, BW, BH, i <= 7 and hue[T] or blue, false) end end
    pages[open]()
  end

  -- the foot: the insert's own, the palette, the value in hand, the levels
  local y = 618
  box(BX, y, 420, 114, violet, false)
  bar("level", BX + 14, y + 10, alone and 392 or 188, 94, green)
  if not alone then bar("thru", BX + 218, y + 10, 188, 94, cyan) end
  box(BX + 430, y, 640, 114, orange, false)
  local rest = touched and touched:match("^[abcd]%.(.+)$") or "flt.cutoff"
  write("PALETTE", BX + 442, y + 14, 120, 2, orange, -1)
  write(infoOf("a." .. rest).label, BX + 560, y + 14, 400, 2, white, -1)
  for i, t in ipairs(letters4) do bar(t .. "." .. rest, BX + 444 + (i - 1) * 156, y + 26, 144, 80, sounds(t) and hue[t] or dim, t:upper()) end
  readout(BX + 1080, y, 290, 114, cyan, "TURN SOMETHING")
  box(BX + 1380, y, 232, 114, green, false)
  ladder("in", "IN", BX + 1392, y + 14, 210, cyan)
  ladder("out", "OUT", BX + 1392, y + 44, 210, pink)
  write("VOICES", BX + 1392, y + 86, 70, 2, tint(dim, 1), -1)
  local voices = floor(meter.get("voices") + 0.5)
  for i = 0, 23 do rect(BX + 1468 + i * 5.7, y + 78, 4, 16, { colour = tint(yellow, i < voices and 1 or 0.15), fill = true }) end
  scanlines(w, h)
end
