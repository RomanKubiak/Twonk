-- The M1's panel, drawn whole with the neon kit (src/CELLS/runtime/neon.lua). The unit had one display of two lines, eight
-- values at a time, for twenty-nine pages; here the two oscillators stand side by side, one of them is open, and what
-- it is made of is on pages: the hundred sounds all in sight, the envelopes drawn and dragged by their corners with
-- the other oscillator's behind them, both effects with the values each has.
--
-- A value nobody has touched is as the loaded program has it, and dim; turned, it is lit; two quick taps (or a tap on
-- a lit choice) give it back to the program. See scripture/brain/cells/korgm1.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 14, 214, 1612, 394      -- the open page's room
local T, open, listing, heat, link, picking = "a", "envelopes", false, 0, false, 0
local hue = { a = pink, b = cyan }
local other = { a = "b", b = "a" }
local function id(x) return T .. "." .. x end
local function now(i) return max(0, at(i)) end   -- no less while the cell has not told yet
local function sounds(t) return t == "a" or now("mode") == 1 end

-- LINK: what is set on one oscillator is set on both
local set = param.set
param.set = function(i, v)
  set(i, v)
  local t, rest = i:match("^([ab])%.(.+)$")
  if link and t then set(other[t] .. "." .. rest, v) end
end

-- the values of an effect are called what the effect it is calls them
local function slotOf(i)
  local e, n = i:match("^fx([12])%.(%w+)$")
  if not e or n == "type" or n == "on" then return end
  local list = effectSlots[now("fx" .. e .. ".type") + 1]
  n = tonumber(n)
  if n then return n < #list and list[n] or nil end
  return list[#list]
end
function nameOf(i)
  local slot, info = slotOf(i), infoOf(i)
  return info.group .. " " .. (slot and slot[1] or info.label)
end

-- ---- what the pages are made of

local shapes = {
  pitch = { "pe", 3, { { nil, "sl" }, { "at", "al" }, { "dt", nil }, { "rt", "rl" } } },
  filter = { "fe", 3, { { "at", "al" }, { "dt", "bp" }, { "st", "sl" }, { "rt", "rl" } } },
  amp = { "ae", 3, { { "at", "al" }, { "dt", "bp" }, { "st", "sl" }, { "rt", nil } } },
}
local stepsOf = {}
for name, e in pairs(shapes) do
  stepsOf[name] = {}
  for t in pairs(hue) do
    local steps = {}
    for i, p in ipairs(e[3]) do steps[i] = { time = p[1] and t .. "." .. e[1] .. "." .. p[1], level = p[2] and t .. "." .. e[1] .. "." .. p[2] } end
    stepsOf[name][t] = steps
  end
end
local function env(name, x, y, w, h, words)
  local o = other[T]
  envelope(stepsOf[name][T], shapes[name][2], x, y, w, h, hue[T], { ghosts = sounds(o) and { { stepsOf[name][o], hue[o] } } or {}, middle = name ~= "amp", words = words })
end
local function heading(text, x, y, w, c)
  rect(x, y, w, 20, { colour = tint(c, 0.5), fill = true })
  write(text, x + 8, y + 10, w - 16, 2, white, -1)
end
local function row(list, x, y, w, h, c)   -- dials beside each other, sharing the room: ids, or { id, name }
  local each = min(w / #list, 170)
  for i, d in ipairs(list) do
    local two = type(d) == "table"
    dial(two and d[1] or d, x + (i - 1) * each, y, each, h, c, two and d[2] or nil)
  end
end
-- which of an envelope's times are longer or shorter by velocity or by key: a tap goes on to the next of the three
local function sways(prefix, name, x, y, w, c)
  write(name, x, y + 8, w, 2, tint(c, 0.95), -1)
  local each = w / 4
  for i, k in ipairs({ "a", "d", "s", "r" }) do
    local v = id(prefix .. "." .. k)
    local n, own, bx = now(v), changed(v), x + (i - 1) * each
    if tap(bx, y + 18, each - 4, 34) then touched = v n = (n + 1) % 3 param.set(v, n) own = true end
    rect(bx, y + 18, each - 4, 34, { colour = n == 1 and tint("#0c0a22", 0.85) or tint(n == 2 and c or orange, own and 0.85 or 0.4), fill = true, glow = own and n ~= 1 and 5 or 0 })
    rect(bx, y + 18, each - 4, 34, { colour = tint(c, own and 1 or 0.45), thick = 1.5 })
    write(k:upper() .. ({ "-", " 0", "+" })[n + 1], bx, y + 35, each - 4, 2.5, own and n ~= 1 and night or white, 0)
  end
end
local onOff = { "OFF", "ON" }

-- the filter: how far it is open, and what a key from the middle one on does to that
local function response(x, y, w, h, c)
  screen(x, y, w, h, c)
  local cut = now(id("cutoff")) / 99
  for i, t in ipairs({ other[T], T }) do
    if sounds(t) then
      local to, points = now(t .. ".cutoff") / 99, {}
      for k = 0, 60 do
        local db = -10 * log(1 + 2 ^ ((k / 60 - (0.06 + 0.88 * to)) * 36), 10)
        points[#points + 1], points[#points + 2] = x + w * k / 60, min(y + h - 4, y + h * 0.22 - db / 48 * h * 0.9)
      end
      path(points, i == 2 and c or tint(hue[t], 0.45), i == 2 and 3 or 1.5, i == 2 and 6 or 0, i == 2 and y + h or nil, tint(c, 0.16))
    end
  end
  seize(id("cutoff"), x, y, w, h)
  local mine = held(id("cutoff"))
  if mine then local dx = dragged() if dx then place(id("cutoff"), grab.value + dx / (w * 0.88)) end end
  rect(x + w * (0.06 + 0.88 * cut) - 9, y + h * 0.22 + h * 0.056 - 9, 18, 18, { colour = tint(white, mine and 1 or 0.85), fill = true, glow = mine and 12 or 5 })
  write("CUTOFF " .. param.text(id("cutoff")), x + 10, y + h - 14, w - 20, 2.5, white, -1)
end
local function byKey(amount, from, x, y, w, h, c)
  screen(x, y, w, h, c)
  local by, k0 = (now(id(amount)) - 99) / 99, now(id(from)) / 127
  path({ x + 4, y + h / 2 + by * k0 * h * 0.9, x + w * k0, y + h / 2, x + w - 4, y + h / 2 - by * (1 - k0) * h * 0.9 }, c, 3, 6)
  rect(x + w * k0 - 1, y + 4, 2, h - 8, { colour = tint(white, 0.4), fill = true })
end

-- ---- an oscillator's pages

local pages = {}

function pages.sound()
  local c, i, n = hue[T], id("wave"), now(id("wave"))
  if T == "a" and now("mode") == 2 then   -- drums: which of the four kits
    for k = 0, 3 do
      local x, lit = BX + 12 + k * 290, n == k
      if tap(x, BY + 12, 278, BH - 24) then touched = i if lit and changed(i) then letGo(i) else param.set(i, k) end end
      box(x, BY + 12, 278, BH - 24, orange, lit)
      write("DRUM KIT", x, BY + 130, 278, 3, tint(orange, 1), 0)
      write(tostring(k + 1), x, BY + 220, 278, 18, white, 0, lit and 10 or 0)
    end
  else
    local cw, ch = 1160 / 7, (BH - 14) / 15
    for k = 0, 99 do
      local x, y, lit = BX + 12 + (k // 15) * cw, BY + 8 + (k % 15) * ch, k == n
      if tap(x, y, cw - 4, ch) then touched = i if lit and changed(i) then letGo(i) else param.set(i, k) end end
      if lit then rect(x, y + 1, cw - 6, ch - 2, { colour = tint(c, changed(i) and 0.95 or 0.6), fill = true, glow = 6 }) end
      if sounds(other[T]) and now("mode") ~= 2 and now(other[T] .. ".wave") == k then rect(x + cw - 18, y + 8, 8, ch - 16, { colour = hue[other[T]], fill = true }) end
      write(waveNames[k + 1], x + 8, y + ch / 2, cw - 30, 2, lit and night or tint(white, k >= 77 and 0.8 or 1), -1)
    end
  end
  local x = BX + 1190
  choices({ { id("octave"), { "16'", "8'", "4'" }, c, 0, "OCTAVE" } }, x, BY + 8, 200, 56)
  if T == "b" then
    row({ { id("level"), "LEVEL" }, "interval" }, x, BY + 80, 340, 146, c)
    row({ "detune", { "delay", "STARTS LATER" } }, x, BY + 238, 340, 146, violet)
  else
    row({ { id("level"), "LEVEL" }, { id("vel"), "BY VELOCITY" } }, x, BY + 80, 340, 146, c)
    row({ { id("cutoff"), "CUTOFF" }, { id("env"), "FILTER ENV" } }, x, BY + 238, 340, 146, violet)
  end
end

function pages.pitch()
  local c = hue[T]
  env("pitch", BX + 12, BY + 12, 1100, 250, true)
  heading("PITCH ENVELOPE: DRAG ITS CORNERS", BX + 12, BY + 270, 420, c)
  write("IT ENDS WHERE IT IS LET GO; THE KEY'S OWN PITCH IS THE LINE IN THE MIDDLE", BX + 12, BY + 312, 640, 2, tint(dim, 1), -1)
  row({ id("pe.level.vel"), id("pe.time.vel") }, BX + 700, BY + 268, 340, 120, c)
  choices({ { id("octave"), { "16'", "8'", "4'" }, c, 0, "OCTAVE" } }, BX + 1140, BY + 12, 300, 60)
  if T == "b" then row({ "interval", "detune", "delay" }, BX + 1130, BY + 96, 470, 170, violet)
  else write("THE INTERVAL AND DETUNE ARE OSC 2'S", BX + 1140, BY + 110, 440, 2, tint(dim, 1), -1) end
end

function pages.filter()
  local c = hue[T]
  response(BX + 12, BY + 12, 420, 180, c)
  env("filter", BX + 446, BY + 12, 1154, 236, true)
  row({ id("cutoff"), { id("env"), "ENVELOPE" } }, BX + 12, BY + 200, 300, 186, violet)
  byKey("cutoff.key", "cutoff.from", BX + 316, BY + 200, 116, 60, violet)
  row({ { id("cutoff.key"), "BY KEY" }, { id("cutoff.from"), "FROM KEY" } }, BX + 316, BY + 266, 240, 120, violet)
  row({ { id("env.vel"), "ENV BY VEL" }, { id("fe.vel"), "TIMES BY VEL" }, { id("fe.key"), "TIMES BY KEY" } }, BX + 590, BY + 258, 400, 128, c)
  sways("fe.vel", "WHICH TIMES VELOCITY TURNS", BX + 1010, BY + 262, 580, c)
  sways("fe.key", "WHICH TIMES THE KEY TURNS", BX + 1010, BY + 328, 580, c)
end

function pages.amp()
  local c = hue[T]
  env("amp", BX + 446, BY + 12, 1154, 236, true)
  row({ { id("level"), "LEVEL" }, { id("vel"), "BY VELOCITY" } }, BX + 12, BY + 12, 340, 180, violet)
  byKey("key", "key.from", BX + 12, BY + 204, 180, 180, violet)
  row({ { id("key"), "BY KEY" }, { id("key.from"), "FROM KEY" } }, BX + 200, BY + 254, 300, 132, violet)
  row({ { id("ae.vel"), "TIMES BY VEL" }, { id("ae.key"), "TIMES BY KEY" } }, BX + 640, BY + 258, 300, 128, c)
  sways("ae.vel", "WHICH TIMES VELOCITY TURNS", BX + 1010, BY + 262, 580, c)
  sways("ae.key", "WHICH TIMES THE KEY TURNS", BX + 1010, BY + 328, 580, c)
end

function pages.envelopes()
  local c, w = hue[T], 520
  for i, name in ipairs({ "pitch", "filter", "amp" }) do
    local x = BX + 12 + (i - 1) * (w + 14)
    heading(name:upper(), x, BY + 10, w, c)
    env(name, x, BY + 34, w, 230, false)
  end
  local each = w + 14
  row({ { id("pe.level.vel"), "BY VELOCITY" }, { T == "b" and "detune" or id("pe.time.vel"), T == "b" and "DETUNE" or "TIMES BY VEL" } }, BX + 12, BY + 270, 340, 120, violet)
  row({ id("cutoff"), { id("env"), "ENVELOPE" }, { id("env.vel"), "BY VELOCITY" } }, BX + 12 + each, BY + 270, 510, 120, c)
  row({ { id("level"), "LEVEL" }, { id("vel"), "BY VELOCITY" }, { id("key"), "BY KEY" } }, BX + 12 + 2 * each, BY + 270, 510, 120, orange)
end

-- ---- what both share

local function modulation(m, name, x, w, c)
  heading(name, x, BY + 10, w, c)
  local kind, rate, wait = now(m .. ".wave"), now(m .. ".freq") / 99, now(m .. ".delay") / 99
  local size = 0.25 + 0.75 * now(m .. ".int") / 99
  screen(x, BY + 36, w, 110, c)
  local points = {}
  for i = 0, 140 do
    local t = i / 140
    local p, v = (t * (1.5 + rate * 12)) % 1, 0
    if kind == 0 then v = p < 0.5 and 4 * p - 1 or 3 - 4 * p elseif kind == 1 then v = 2 * p - 1 elseif kind == 2 then v = 1 - 2 * p else v = p < 0.5 and 1 or -1 end
    if t < 0.5 * wait then v = 0 end
    points[#points + 1], points[#points + 2] = x + 6 + (w - 12) * t, BY + 91 - v * size * 46
  end
  local on = now(m .. ".for") > 0
  path(points, on and c or tint(c, 0.35), 3, on and 6 or 0)
  choices({ { m .. ".wave", { "TRI", "SAW UP", "SAW DN", "SQUARE" }, c, 0, "WAVE" }, { m .. ".for", { "OFF", "OSC 1", "OSC 2", "BOTH" }, orange, 0, "FOR" } }, x, BY + 156, w - 128, 56)
  choices({ { m .. ".sync", onOff, violet, 0, "KEY SYNC" } }, x + w - 116, BY + 156, 116, 56)
  row({ m .. ".freq", m .. ".int", m .. ".delay" }, x + (w - 510) / 2, BY + 224, 510, 164, c)
end
function pages.mg()
  modulation("pmg", "PITCH MG", BX + 12, 786, yellow)
  modulation("fmg", "FILTER MG", BX + 814, 786, green)
end

function pages.control()
  heading("AFTER TOUCH", BX + 12, BY + 10, 1588, red)
  row({ "touch.pitch", "touch.cutoff", "touch.level", "touch.pmg", "touch.fmg" }, BX + 12, BY + 36, 850, 154, red)
  heading("JOYSTICK", BX + 12, BY + 202, 1588, blue)
  row({ { "joy.pitch", "< > PITCH" }, { "joy.cutoff", "< > CUTOFF" }, { "joy.pmg", "UP PITCH MG" }, { "joy.pmg.freq", "UP FASTER" }, { "joy.fmg", "DOWN FILTER MG" }, { "joy.fmg.freq", "DOWN FASTER" } }, BX + 12, BY + 228, 1020, 160, blue)
  write("HOW FAR EACH GOES IS HERE;", BX + 1060, BY + 290, 540, 2, tint(dim, 1), -1)
  write("THE HANDS THEMSELVES ARE ON PLAY", BX + 1060, BY + 314, 540, 2, tint(dim, 1), -1)
end

local function clash(a, b)   -- Controls.hpp's, which the OS says with "Can't Select"
  local function big(t) return t == 23 or t == 24 end
  local function sweeps(t) return big(t) or t >= 11 and t <= 18 or t >= 29 and t <= 32 end
  return big(a) and sweeps(b) or big(b) and sweeps(a)
end
local function effect(e, x, w, c)
  local fx = "fx" .. e
  local kind, on = now(fx .. ".type"), now(fx .. ".on") == 1
  local list = effectSlots[kind + 1]
  box(x, BY + 10, w, BH - 20, c, false)
  rect(x, BY + 10, w, 50, { colour = tint(c, on and 0.8 or 0.16), fill = true, glow = on and 6 or 0 })
  if tap(x, BY + 10, 110, 50) then touched = fx .. ".on" param.set(fx .. ".on", on and 0 or 1) end
  write(on and "ON" or "OFF", x, BY + 35, 110, 3, on and night or white, 0)
  if tap(x + 110, BY + 10, w - 110, 50) then picking = e touched = fx .. ".type" end
  write(e .. "  " .. param.text(fx .. ".type"), x + 116, BY + 35, w - 250, 3.5, on and night or white, -1)
  write("PICK", x + w - 110, BY + 35, 100, 2.5, on and night or c, 1)
  if #list == 0 then write("NOTHING HERE", x, BY + 220, w, 3, tint(dim, 1), 0) return end
  local n = #list
  local across = n > 4 and 4 or n
  local cw = min((w - 16) / across, 190)
  for i, slot in ipairs(list) do
    local v = fx .. "." .. (i == n and "mix" or tostring(i))
    ranges[v] = { 0, slot[2] }
    dial(v, x + 8 + (i - 1) % across * cw, BY + 70 + (i - 1) // across * 156, cw, 148, i == n and orange or c, slot[1])
  end
end
local function pickEffect(e)
  local fx, c = "fx" .. e, e == 1 and green or violet
  heading("EFFECT " .. e .. ": A DIM ONE CANNOT STAND WITH WHAT THE OTHER IS", BX + 12, BY + 10, 1470, c)
  if button("X", BX + 1490, BY + 6, 110, 36, c) then picking = 0 return end
  local kind, its = now(fx .. ".type"), now("fx" .. 3 - e .. ".type")
  local cw, ch = 1588 / 5, (BH - 56) / 7
  for t = 0, 33 do
    local x, y, can = BX + 12 + t // 7 * cw, BY + 48 + t % 7 * ch, not clash(t, its)
    if picking > 0 and can and tap(x, y, cw - 8, ch - 5) then
      for _, n in ipairs({ "1", "2", "3", "4", "5", "6", "7", "mix" }) do letGo(fx .. "." .. n) end   -- its own values, not the last one's
      param.set(fx .. ".type", t) picking = 0 touched = fx .. ".type"
    end
    box(x, y, cw - 8, ch - 5, c, t == kind)
    write(effectNames[t + 1], x + 12, y + (ch - 5) / 2, cw - 32, 2.5, tint(white, can and 1 or 0.3), -1)
  end
end
function pages.effects()
  if picking > 0 then return pickEffect(picking) end
  effect(1, BX + 12, 720, green)
  effect(2, BX + 880, 720, violet)
  local serial = now("fx.placement") == 1
  if tap(BX + 744, BY + 10, 124, BH - 20) then touched = "fx.placement" param.set("fx.placement", serial and 0 or 1) end
  box(BX + 744, BY + 10, 124, BH - 20, orange, changed("fx.placement"))
  write(serial and "SERIAL" or "PARALLEL", BX + 750, BY + 40, 112, 2.5, white, 0)
  local y1, y2, mid = BY + 170, BY + 250, BX + 806
  if serial then
    line(mid, BY + 80, mid, y1 - 24, orange, 3, 6) line(mid, y1 + 24, mid, y2 - 24, orange, 3, 6) line(mid, y2 + 24, mid, BY + 350, orange, 3, 6)
    for i, y in ipairs({ y1, y2 }) do box(mid - 28, y - 24, 56, 48, i == 1 and green or violet, true) write(tostring(i), mid - 28, y, 56, 3, white, 0) end
  else
    for i, x in ipairs({ mid - 30, mid + 30 }) do
      line(x, BY + 80, x, BY + 186, orange, 3, 6) line(x, BY + 234, x, BY + 350, orange, 3, 6)
      box(x - 24, BY + 186, 48, 48, i == 1 and green or violet, true) write(tostring(i), x - 24, BY + 210, 48, 3, white, 0)
    end
  end
end

function pages.play()
  row({ "bend", "joy.up", "joy.down", "touch", "velocity" }, BX + 12, BY + 8, 800, 160, red)
  write("MIDI CHANNEL IT LISTENS TO", BX + 840, BY + 26, 340, 2, tint(blue, 1), -1)
  strip("channel", BX + 840, BY + 40, 340, 48, blue)
  write("THE LOWEST KEY IS BY THIS NOTE", BX + 1220, BY + 26, 380, 2, tint(orange, 1), -1)
  strip("note", BX + 1220, BY + 40, 380, 48, orange)
  write("NOTES SENT TO POLY IN THE MIDI HUB PLAY IT, AND SO DO THE KEYS BELOW", BX + 840, BY + 128, 760, 2, tint(dim, 1), -1)
  keyboard(BX + 12, BY + 184, BW - 24, BH - 196)
end

-- ---- the program and its list

local function choose(p)   -- another program: every value its own again
  for _, i in ipairs(param.list()) do if infoOf(i).follows and param.get(i) >= 0 then set(i, infoOf(i).default) end end
  set("program", p % 100)
end
local kinds = { { white, "ONE OSCILLATOR" }, { cyan, "TWO" }, { orange, "DRUMS" } }
local function programs()
  rect(BX, 98, BW, 512, { colour = "#070716", fill = true })
  rect(BX, 98, BW, 512, { colour = cyan, thick = 2 })
  local shown, now1, cw, ch = listing == "shown", pick("program"), (BW - 16) / 5, 500 / 20
  for i = 0, 99 do
    local x, y, own = BX + 8 + (i // 20) * cw, 104 + (i % 20) * ch, programNames[i + 1]
    if shown and tap(x, y, cw, ch) then choose(i) listing = false return end
    if i == now1 then rect(x, y + 1, cw - 8, ch - 3, { colour = tint(cyan, 0.85), fill = true, glow = 6 }) end
    write(string.format("%02d", i), x + 8, y + ch / 2, 30, 2, i == now1 and night or tint(pink, 0.9), -1)
    write(own[1], x + 48, y + ch / 2, cw - 110, 2.5, i == now1 and night or own[2] == 3 and orange or white, -1)
    for k = 1, own[2] == 3 and 0 or own[2] do rect(x + cw - 18 - k * 14, y + ch / 2 - 4, 8, 8, { colour = k == 1 and pink or cyan, fill = true }) end
  end
  listing = "shown"
end

-- ---- the whole

local tabs = { "sound", "pitch", "filter", "amp", "envelopes", "mg", "control", "effects", "play" }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  heat = max(min(1, meter.get("out") * 1.5), heat * 0.9)
  sky(w, h, heat, { pink, cyan, violet, orange })
  title("M1", 18, 34, 240, 8, heat)
  write("KORG'S OWN SYSTEM INSIDE", 18, 72, 236, 2, tint(dim, 1), -1)

  -- the program
  local p, loading, own = pick("program"), meter.get("busy") > 0.5, 0
  for _, i in ipairs(param.list()) do if changed(i) then own = own + 1 end end
  if button("<", 266, 10, 56, 76, cyan) then choose(p + 99) end
  if button(">", 846, 10, 56, 76, cyan) then choose(p + 1) end
  box(328, 10, 512, 76, cyan, listing and true or false)
  write(string.format("I%02d", p), 340, 48, 100, 6, pink, -1, 6)
  write(param.text("program"), 446, 40, 384, 4.5, loading and tint(white, 0.5) or white, -1, 5)
  write(own > 0 and own .. " CHANGED, TAP TO PICK A PROGRAM" or "TAP TO PICK A PROGRAM", 446, 72, 384, 2, tint(own > 0 and yellow or dim, 1), -1)
  if own > 0 and button("RESET", 910, 10, 150, 36, yellow) then choose(p) end
  choices({ { "mode", { "SINGLE", "DOUBLE", "DRUMS" }, orange, 0, "OSCILLATORS" }, { "poly", { "POLY", "MONO" }, green, 0, "VOICES" }, { "hold", onOff, red, 0, "HOLD" } }, 1080, 14, 546, 70)
  if tap(328, 10, 512, 76) then listing = not listing end

  if listing then programs()
  else
    -- the two oscillators: one open
    for i, t in ipairs({ "a", "b" }) do
      local x, on, c = BX + (i - 1) * 680, sounds(t), hue[t]
      if tap(x, 98, 668, 58) then T = t if open == "mg" or open == "control" or open == "effects" or open == "play" then open = "envelopes" end end
      box(x, 98, 668, 58, c, T == t)
      write("OSC " .. i, x + 12, 128, 150, 5, on and c or tint(c, 0.4), -1, on and 5 or 0)
      write(on and param.text(t .. ".wave") or "SILENT: ONLY DOUBLE HAS IT", x + 180, 117, 470, 3, tint(white, on and 1 or 0.4), -1)
      write("LEVEL " .. param.text(t .. ".level") .. "   CUTOFF " .. param.text(t .. ".cutoff") .. "   " .. param.text(t .. ".octave"), x + 180, 142, 470, 2, tint(white, on and 0.7 or 0.3), -1)
    end
    if tap(BX + 1364, 98, 248, 58) then link = not link end
    box(BX + 1364, 98, 248, 58, orange, link)
    write("LINK", BX + 1376, 118, 224, 3, link and white or orange, 0)
    write(link and "BOTH AT ONCE" or "ONE AT A TIME", BX + 1376, 142, 224, 2, tint(white, 0.8), 0)
    -- the pages
    local each = (BW - 20) / 9
    for i, t in ipairs(tabs) do
      local x, c = BX + (i - 1) * each + (i > 5 and 20 or 0), i <= 5 and hue[T] or blue
      if tap(x, 164, each - 6, 42) then open = t end
      box(x, 164, each - 6, 42, c, open == t)
      write(t, x + 4, 186, each - 14, 2.5, open == t and white or tint(c, 1), 0, open == t and 5 or 0)
      if t == open then box(BX, BY, BW, BH, c, false) end
    end
    if open ~= "effects" then picking = 0 end
    pages[open]()
  end

  -- the foot: the level, the value last touched for both oscillators, the value in hand, the levels
  local y = 618
  box(BX, y, 420, 114, violet, false)
  bar("level", BX + 14, y + 10, 392, 94, green)
  box(BX + 430, y, 640, 114, orange, false)
  local rest = touched and touched:match("^[ab]%.(.+)$") or "cutoff"
  write("BOTH", BX + 442, y + 14, 120, 2, orange, -1)
  write(infoOf("a." .. rest).group:gsub(" 1$", "") .. " " .. infoOf("a." .. rest).label, BX + 520, y + 14, 500, 2, white, -1)
  for i, t in ipairs({ "a", "b" }) do bar(t .. "." .. rest, BX + 444 + (i - 1) * 312, y + 26, 300, 80, sounds(t) and hue[t] or dim, "OSC " .. i) end
  readout(BX + 1080, y, 290, 114, cyan, "TURN SOMETHING")
  box(BX + 1380, y, 232, 114, green, false)
  ladder("out", "OUT", BX + 1392, y + 24, 210, pink)
  write("VOICES", BX + 1392, y + 76, 70, 2, tint(dim, 1), -1)
  local voices = floor(meter.get("voices") + 0.5)
  for i = 0, 15 do rect(BX + 1468 + i * 8.4, y + 66, 6, 20, { colour = tint(yellow, i < voices and 1 or 0.15), fill = true }) end
  scanlines(w, h)
end
