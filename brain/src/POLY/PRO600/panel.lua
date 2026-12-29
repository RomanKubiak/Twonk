-- The PRO-600's panel, drawn whole with the neon kit (src/CELLS/runtime/neon.lua): where a Prophet-600 has its knobs, its
-- programmer's ten digits under them, its wheels and keys at the foot; then the hundred programs, and what the
-- instrument did not have. See scripture/brain/cells/pro600.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 18, 100, 1604, 424      -- the open page's room
local open = "panel"
local heat, shake = 0, 0
local warm = { orange, red, yellow, violet }
local voiceHues = { red, orange, yellow, green, cyan, violet }
ranges["osca.freq"], ranges["oscb.freq"] = { -24, 24, 1 }, { -24, 24, 1 }
function nameOf(id) local info = infoOf(id) return info.group .. "  " .. info.label end

local function group(name, x, y, w, h, c)
  box(x, y, w, h, c, false)
  rect(x, y, w, 24, { colour = tint(c, 0.24), fill = true })
  write(name, x + 10, y + 13, w - 20, 2.5, c, -1, 5)
end
-- a square button with its lamp, as the 600's: a tap turns it over
local function key(id, x, y, w, h, c, name)
  local on = pick(id) == 1
  if tap(x, y, w, h) then on = not on param.set(id, on and 1 or 0) touched = id end
  rect(x, y, w, h, { colour = "#15122e", fill = true })
  rect(x, y, w, h, { colour = tint(c, on and 1 or 0.45), thick = 2 })
  rect(x + w / 2 - 9, y + 7, 18, 8, { colour = on and red or tint(red, 0.18), fill = true, glow = on and 9 or 0 })
  write(name or infoOf(id).label, x + 3, y + h * 0.64, w - 6, 2, on and white or tint(white, 0.65), 0)
end
local function keys(ids, x, y, w, h, c, names)
  local each = w / #ids
  for i, id in ipairs(ids) do key(id, x + (i - 1) * each, y, each - 5, h, c, names and names[i]) end
end

-- the programs: a hundred numbers, the factory's under the user's own
local program, looked = nil, false      -- the one loaded: its number, nil for none of them
local own, ownVersion = {}, -1
local typed, recording, over, said, saidAt = "", false, nil, "", -1000
local off, offAt, basic, erase = 0, -1000, false, -1000
for _, p in ipairs(presets) do
  p.values = {}
  for id, v in p[2]:gmatch("([%w%.]+)=(%S+)") do p.values[id] = tonumber(v) end
end
local aside = { tune = true, bend = true, channel = true, note = true, velocity = true, hit = true, ["wheel.pitch"] = true, ["wheel.mod"] = true }
local sound
local function sounds()
  if not sound then
    sound = {}
    for _, id in ipairs(param.list()) do if not aside[id] then sound[#sound + 1] = id end end
  end
  return sound
end
local function refresh()
  if mine.version() == ownVersion then return end
  ownVersion, own = mine.version(), {}
  for _, m in ipairs(mine.list()) do
    local n = tonumber(m.name:match("^P(%d%d)$"))
    if n then own[n] = { "YOURS", values = m.values, mine = true } end
  end
end
local function at100(n) return own[n] or presets[n + 1] end
local function valueIn(p, id)
  local info = infoOf(id)
  return max(info.min, min(info.max, p.values[id] or info.default))
end
local function same(a, b) return abs(a - b) <= 1e-4 + 1e-3 * abs(b) end
local function apart(p, enough)
  local n = 0
  for _, id in ipairs(sounds()) do
    if not same(param.get(id), valueIn(p, id)) then n = n + 1 if n >= enough then break end end
  end
  return n
end
local function say(text) said, saidAt = text, frame end
local function load(n)
  local p = at100(n)
  if not p then say("PROGRAM " .. string.format("%02d", n) .. " IS EMPTY") return end
  for _, id in ipairs(sounds()) do
    local v = valueIn(p, id)
    if param.get(id) ~= v then param.set(id, v) end
  end
  program, offAt, shake = n, -1000, 1
end
local function record(n)
  local values = {}
  for _, id in ipairs(sounds()) do
    local v = param.get(id)
    if not same(v, infoOf(id).default) then values[id] = v end
  end
  if mine.save(string.format("P%02d", n), values) then
    refresh()
    program, offAt, shake = n, -1000, 1
    say("RECORDED AS " .. string.format("%02d", n))
  else say("IT COULD NOT BE SAVED") end
  recording, over = false, nil
end
-- a number is there, from the digits or the list
local function chosen(n)
  typed = ""
  if not recording then load(n)
  elseif own[n] and over ~= n then over = n say(string.format("%02d", n) .. " IS YOURS ALREADY: AGAIN TO REPLACE IT")
  else record(n) end
end
local function digit(k)
  typed = typed .. k
  if #typed == 2 then chosen(tonumber(typed)) end
end
local function recognise()   -- after a start: the one it is
  looked = true
  for n = 0, 99 do
    local p = at100(n)
    if p and apart(p, 1) == 0 then program = n return end
  end
end
local function recordButton(x, y, w, h)
  if tap(x, y, w, h) then recording, over, typed = not recording, nil, "" end
  local blink = recording and frame % 30 < 18
  rect(x, y, w, h, { colour = tint(red, blink and 0.75 or 0.14), fill = true, glow = blink and 10 or 0 })
  rect(x, y, w, h, { colour = red, thick = 2 })
  write("RECORD", x, y + h / 2, w, 2.5, white, 0)
end

local pages = {}

function pages.panel()
  local h = (BH - 8) / 2
  local x, y2 = BX, BY + h + 8
  group("POLY-MOD", x, BY, 300, h, violet)
  dials({ "poly.env", "poly.b" }, x + 8, BY + 30, 180, h - 36, violet)
  for i, id in ipairs({ "poly.freq", "poly.pw", "poly.filter" }) do key(id, x + 196, BY + 32 + (i - 1) * 58, 96, 53, violet) end
  group("LFO-MOD", x, y2, 300, h, yellow)
  dials({ "lfo.rate", "lfo.amount" }, x + 8, y2 + 28, 180, 120, yellow)
  choice("lfo.shape", x + 8, y2 + 150, 180, 52, yellow, { "TRI", "SQR", "SAW", "S&H" })
  for i, id in ipairs({ "lfo.freq", "lfo.pw", "lfo.filter" }) do key(id, x + 196, y2 + 30 + (i - 1) * 58, 96, 53, yellow) end
  x = x + 308
  group("OSCILLATOR A", x, BY, 420, h, red)
  dials({ "osca.freq", "osca.pw" }, x + 8, BY + 30, 260, 116, red)
  key("osca.sync", x + 290, BY + 40, 112, 60, red)
  keys({ "osca.saw", "osca.tri", "osca.pulse" }, x + 10, BY + 150, 405, 50, red)
  group("OSCILLATOR B", x, y2, 420, h, orange)
  dials({ "oscb.freq", "oscb.fine", "oscb.pw" }, x + 8, y2 + 28, 404, 118, orange)
  keys({ "oscb.saw", "oscb.tri", "oscb.pulse", "oscb.low", "oscb.fixed" }, x + 10, y2 + 150, 405, 50, orange)
  x = x + 428
  group("MIXER", x, BY, 150, h, green)
  dial("mix", x + 4, BY + 32, 142, h - 40, green)
  group("GLIDE", x, y2, 150, h, cyan)
  dial("glide", x + 4, y2 + 32, 142, h - 40, cyan)
  x = x + 158
  local w = BX + BW - x
  group("FILTER", x, BY, w, h, cyan)
  local cw = (w - 130) / 7
  dial("cutoff", x + 6, BY + 30, cw * 1.5, h - 36, cyan)
  dial("reso", x + 6 + cw * 1.5, BY + 30, cw, 130, cyan)
  dial("env.amount", x + 6 + cw * 2.5, BY + 30, cw, 130, cyan)
  choice("track", x + 12 + cw * 1.5, BY + 158, cw * 2 - 8, 44, cyan, { "OFF", "HALF", "FULL" })
  dials({ "fenv.a", "fenv.d", "fenv.s", "fenv.r" }, x + 12 + cw * 3.5, BY + 30, w - 20 - cw * 3.5, h - 60, cyan)
  write("ENVELOPE", x + 12 + cw * 3.5, BY + h - 16, w - 20 - cw * 3.5, 2, tint(cyan, 0.8), 0)
  group("AMPLIFIER", x, y2, w, h, pink)
  envelope({ { time = "aenv.a", full = true }, { time = "aenv.d", level = "aenv.s" }, { time = "aenv.r" } }, 2, x + 12, y2 + 34, cw * 3.5 - 8, h - 46, pink,
    { ghosts = { { { { time = "fenv.a", full = true }, { time = "fenv.d", level = "fenv.s" }, { time = "fenv.r" } }, cyan } } })
  dials({ "aenv.a", "aenv.d", "aenv.s", "aenv.r" }, x + 12 + cw * 3.5, y2 + 30, w - 20 - cw * 3.5, h - 60, pink)
  write("ENVELOPE", x + 12 + cw * 3.5, y2 + h - 16, w - 20 - cw * 3.5, 2, tint(pink, 0.8), 0)
end

function pages.programs()
  local cw, ch = BW / 10, (BH - 34) / 10
  for k, kind in ipairs(banks) do write(kind, BX + (k - 1) * cw, BY + 10, cw - 8, 2, voiceHues[(k - 1) % 6 + 1], 0, 4) end
  for n = 0, 99 do
    local x, y, p = BX + (n // 10) * cw, BY + 24 + n % 10 * ch, at100(n)
    local c = p and p.mine and green or voiceHues[n // 10 % 6 + 1]
    if tap(x, y, cw - 8, ch - 5) then chosen(n) end
    rect(x, y, cw - 8, ch - 5, { colour = tint(c, n == program and 0.35 or 0.05), fill = true, glow = n == program and 8 or 0 })
    rect(x, y, cw - 8, ch - 5, { colour = tint(c, n == program and 1 or p and 0.5 or 0.2), thick = n == program and 2 or 1.5 })
    write(string.format("%02d", n), x + 5, y + ch / 2 - 2, 30, 2.5, tint(c, p and 1 or 0.5), -1)
    if p then write(p[1], x + 38, y + ch / 2 - 2, cw - 50, 2, n == program and white or tint(white, 0.8), -1) end
  end
  if program and own[program] and not recording then   -- the factory's comes back from under it
    local sure, x = frame - erase < 150, BX + BW - 178
    if tap(x, BY + BH - 11, 170, 18) then
      if sure then mine.remove(string.format("P%02d", program)) refresh() say("ERASED") program, erase = nil, -1000 else erase = frame end
    end
    rect(x, BY + BH - 11, 170, 18, { colour = tint(red, sure and 0.8 or 0.2), fill = true })
    write(sure and "SURE?" or string.format("ERASE %02d", program), x, BY + BH - 2, 170, 2, white, 0)
  end
  write(recording and "TAP WHERE IT GOES" or "TAP ONE TO LOAD IT. RECORD, THEN ONE: YOUR SOUND GOES THERE", BX, BY + BH - 4, BW, 2, recording and red or tint(white, 0.6), 0)
end

local names = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local function noteOf(v) return floor(meter.get("note" .. v) * 128 + 0.5) - 1 end
function pages.more()
  local h = (BH - 8) / 2
  local y2 = BY + h + 8
  group("SIX VOICES", BX, BY, 520, h, orange)
  dials({ "spread", "width", "detune", "noise" }, BX + 8, BY + 30, 504, h - 36, orange)
  group("ARPEGGIATOR", BX + 528, BY, 560, h, green)
  choice("arp.rate", BX + 540, BY + 36, 536, 74, green, infoOf("arp.rate").options)
  choice("arp.octaves", BX + 540, BY + 122, 300, 74, green, { "1", "2", "3" })
  key("arp.hold", BX + 860, BY + 138, 216, 58, green)
  group("TOUCH AND WHEELS", BX + 1096, BY, 508, h, yellow)
  dials({ "vel.filter", "vel.amp", "wheel", "bend" }, BX + 1104, BY + 30, 492, h - 36, yellow)
  group("CHORD: WHAT IT PLAYS OVER THE KEY", BX, y2, 1088, h, violet)
  for i = 1, 5 do dial("chord" .. i, BX + 8 + (i - 1) * 140, y2 + 30, 136, h - 36, violet, i + 1 .. ".") end
  -- the 600's own way: hold a chord, and it is kept
  local held = {}
  for v = 1, 6 do local n = noteOf(v) if n >= 0 then held[#held + 1] = n end end
  table.sort(held)
  local can = #held > 1 and pick("mode") == 0
  if button("TAKE THE KEYS HELD", BX + 720, y2 + 44, 352, 70, can and green or dim) and can then
    local root, k = held[1], 0
    for _, n in ipairs(held) do if n > root and k < 5 then k = k + 1 param.set("chord" .. k, min(48, n - root)) end end
    for i = k + 1, 5 do param.set("chord" .. i, 0) end
    param.set("mode", 2)
  end
  local line = {}
  for _, n in ipairs(held) do line[#line + 1] = names[n % 12 + 1] end
  write(can and table.concat(line, " ") or "HOLD A CHORD IN POLY, THEN TAP", BX + 720, y2 + 146, 352, can and 4 or 2, can and white or tint(white, 0.7), 0)
  group("INSTRUMENT", BX + 1096, y2, 508, h, white)
  dials({ "tune" }, BX + 1104, y2 + 30, 160, h - 36, white)
  strip("channel", BX + 1280, y2 + 70, 306, 60, white)
  write("MIDI CHANNEL", BX + 1280, y2 + 52, 306, 2, tint(white, 0.8), -1)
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
    local at = (i / 9 - v * 0.5) % 1
    rect(x + 5, y + 4 + at * (h - 12), w - 10, 4, { colour = tint(c, 0.15 + 0.5 * (1 - abs(2 * at - 1))), fill = true })
  end
  local to = spring and 0.5 - v * 0.42 or 0.92 - v * 0.84
  rect(x + 3, y + to * h - 5, w - 6, 10, { colour = white, fill = true, glow = 6 })
  rect(x, y, w, h, { colour = tint(c, 0.8), thick = 2 })
end

-- the display's digits, torn in two colours
local function display(x, y, w, h)
  rect(x, y, w, h, { colour = "#14040a", fill = true })
  rect(x, y, w, h, { colour = tint(red, 0.7), thick = 2 })
  local text = recording and (typed .. "--"):sub(1, 2) or typed ~= "" and typed .. "-" or program and string.format("%02d", program) or "--"
  local tear = shake > 0.05 and floor(shake * 14 * (share(frame % 13) - 0.4)) or 0
  write("88", x, y + h / 2, w, 11, tint(red, 0.10), 0)
  write(text, x - 3 - tear, y + h / 2, w, 11, tint(cyan, 0.5), 0)
  write(text, x + 3 + tear, y + h / 2 + 2, w, 11, tint(pink, 0.6), 0)
  write(text, x, y + h / 2, w, 11, recording and frame % 30 < 12 and tint(red, 0.4) or red, 0, 10)
end

local tabs = { { "panel", "PANEL" }, { "programs", "PROGRAMS" }, { "more", "MORE" } }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  local under = core.under()   -- the page's own keys are under the panel: not here too
  begin(w, h, W, under and 604 or H)
  refresh()
  if not looked then recognise() end
  heat = max(min(1, meter.get("heat")), heat * 0.9)
  shake = shake * 0.88
  sky(w, h, 0.6 * heat, warm)
  for _, x in ipairs({ 0, W - 12 }) do   -- its wooden cheeks
    for i = 0, 61 do rect(x, i * 12, 12, 11, { colour = tint(orange, 0.16 + 0.30 * share(i * 3 + x)), fill = true }) end
  end
  title("PRO-600", 22, 40, 330, 8, heat + shake)
  write("SIX PRO-ONES, ONE PANEL", 22, 80, 300, 2, tint(orange, 0.9), -1)
  display(356, 10, 140, 80)
  local p = program and at100(program)
  if frame - offAt > 12 then offAt, off, basic = frame, p and apart(p, 1000) or 0, not p and apart({ values = {} }, 1) == 0 end
  local c = p and p.mine and green or orange
  write(p and p[1] or basic and "BASIC PATCH" or "YOUR SOUND", 510, 30, 270, 4, white, -1, 6)
  write(frame - saidAt < 200 and said or recording and "RECORD: TWO DIGITS, OR ONE IN PROGRAMS" or typed ~= "" and "ONE MORE DIGIT" or off > 0 and off .. " CHANGED SINCE: TAP TO PUT BACK" or p and banks[program // 10 + 1] or basic and "TWO SAWS: TURN, OR PICK A PROGRAM" or "NOT ONE OF THE PROGRAMS", 510, 66, 270, 2, recording and red or off > 0 and yellow or c, -1)
  if off > 0 and p and tap(500, 10, 284, 80) then load(program) end
  for v = 1, 6 do   -- the six voices: what each plays, and how loud
    local x, n, e, hue = 792 + (v - 1) * 68, noteOf(v), meter.get("env" .. v), voiceHues[v]
    rect(x, 10, 62, 80, { colour = "#0a0818", fill = true })
    rect(x, 90 - 80 * e, 62, 80 * e, { colour = tint(hue, 0.45), fill = true, glow = 6 * e })
    rect(x, 10, 62, 80, { colour = tint(hue, n >= 0 and 1 or 0.4), thick = 2 })
    write(n >= 0 and names[n % 12 + 1] .. n // 12 - 1 or tostring(v), x + 3, 50, 56, 3, n >= 0 and white or tint(hue, 0.7), 0, n >= 0 and 5 or 0)
  end
  for i, t in ipairs(tabs) do
    local x, on = 1208 + (i - 1) * 140, open == t[1]
    if tap(x, 10, 134, 44) then open = t[1] end
    box(x, 10, 134, 44, voiceHues[i * 2], on)
    write(t[2], x + 4, 33, 126, 2.5, on and white or voiceHues[i * 2], 0, on and 5 or 0)
  end
  ladder("out", "OUT", 1208, 66, 414, pink)
  pages[open]()

  -- the programmer and the switches beside it
  local y = 532
  recordButton(BX, y, 100, 60)
  for k = 0, 9 do
    local x = BX + 106 + k * 58
    if button(tostring(k), x, y, 53, 60, orange) then digit(tostring(k)) end
  end
  choice("mode", BX + 700, y - 4, 270, 64, violet, { "POLY", "UNISON", "CHORD" })
  choice("arp", BX + 984, y - 4, 330, 64, green, { "OFF", "UP", "UP-DN", "ASSIGN" }, 0, "ARPEGGIATE")
  bar("volume", BX + 1328, y, 276, 60, pink)

  -- the wheels and the keys
  y = 604
  if not under then
    wheel("wheel.pitch", BX, y, 52, 128, cyan, true)
    wheel("wheel.mod", BX + 60, y, 52, 128, yellow, false)
    keyboard(BX + 124, y, 1190, 128)
    readout(BX + 1328, y, 276, 128, orange, "TURN SOMETHING")
  end
  if shake > 0.1 then   -- a program changes: the picture slips
    for i = 1, floor(shake * 9) do
      local k = share(frame * 3 + i)
      rect(W * share(frame + i * 7), H * k, 260 * share(i + frame * 5), 3 + 9 * share(i), { colour = tint(({ cyan, pink, white })[i % 3 + 1], 0.35 * shake), fill = true })
    end
  end
  scanlines(w, h)
end
