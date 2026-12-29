-- GLITCH's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels", and
-- scripture/brain/cells/glitch.md): neon on a night sky, everything in square pixels.
--
-- From the top: the patterns and their tools; the steps, two rows of sixteen, painted with a finger;
-- a pad for each effect (its upper part chooses it, to paint with and to set; HOLD plays it while
-- touched); the chosen effect's bars, and the ones of the whole. A bar is dragged sideways, its whole
-- width its whole range; two quick taps put it back where a fresh cell has it.

local put = write   -- the kit's, which is in front of this file: hidden below by this panel's own
local floor, max, min, abs = math.floor, math.max, math.min, math.abs
local RANDOM, CUT, CODES = 14, 15, 30

local night, white, dim = "#070714", "#f4f0ff", "#8a86b8"
local pink, cyan = "#ff2bd6", "#21e6ff"
local neon = { "#ff2e55", "#ff8a1f", "#ffe234", "#3dff6e", "#21f3ff", "#3d7dff", "#8a5bff", "#cf3bff", "#ff2bb0",
  "#ffa58f", "#1fd6a8", "#b6ff3d", "#9fc4ff", "#f4f0ff" }
neon[0] = "#4a4770"
local names = { "STOP", "RING", "RETRIG", "SHUFFLE", "REVERSE", "CRUSH", "GATE", "ECHO", "STRETCH", "DRIVE", "BBD", "SPRING", "DROP", "RANDOM" }
names[0] = "ERASE"
local own = {   -- each effect's bars
  { "stop", "spin" }, { "freq", "sweep" }, { "repeat", "pitch", "decay" }, { "slice", "reach" }, { "back", "speed" },
  { "rate", "bits", "mode" }, { "gate", "width" }, { "time", "feedback" }, { "stretch", "grain" },
  { "model", "drive", "tone" }, { "clock", "depth", "regen" }, { "coil", "tail", "splash" }, { "drop", "glide" }, {},
}
own[0] = {}
local all = { { "step", "length", "amount" }, { "seed", "smooth", "shape" }, { "mix", "level" } }
local middle = { sweep = true, pitch = true, shape = true }   -- nothing in the middle of their range

-- a colour with its alpha, in 64 steps so that each is made once
local tints = {}
local function tint(hex, a)
  local of = tints[hex]
  if not of then of = {}; tints[hex] = of end
  local k = floor((a < 0 and 0 or a > 1 and 1 or a) * 63 + 0.5)
  local t = of[k]
  if not t then t = string.format("%s%02x", hex, floor(k * 255 / 63 + 0.5)); of[k] = t end
  return t
end

-- letters of five by five pixels, a hexadecimal pair a row
local font = {
  A = "0E111F1111", B = "1E111E111E", C = "0F1010100F", D = "1E1111111E", E = "1F101E101F", F = "1F101E1010", G = "0F1013110F",
  H = "11111F1111", I = "0E0404040E", J = "070202120C", K = "11121C1211", L = "101010101F", M = "111B151111", N = "1119151311",
  O = "0E1111110E", P = "1E111E1010", Q = "0E1115120D", R = "1E111E1211", S = "0F100E011E", T = "1F04040404", U = "111111110E",
  V = "1111110A04", W = "1111151B11", X = "110A040A11", Y = "110A040404", Z = "1F0204081F",
  ["0"] = "0E1315190E", ["1"] = "040C04040E", ["2"] = "1E010E101F", ["3"] = "1E010E011E", ["4"] = "11111F0101", ["5"] = "1F101E011E",
  ["6"] = "0E101E110E", ["7"] = "1F01020408", ["8"] = "0E110E110E", ["9"] = "0E110F010E",
  ["-"] = "00000E0000", ["+"] = "00040E0400", ["/"] = "0102040810", ["."] = "0000000004", ["%"] = "1902041013", ["<"] = "0204080402", [">"] = "0804020408",
}
local icons = {   -- seven by seven
  "0000000|0111110|0111110|0111110|0111110|0111110|0000000", "0100010|1010101|0010100|0001000|0010100|1010101|0100010",
  "1001001|1001001|1101101|1111111|1101101|1001001|1001001", "0000011|1100111|0011010|0001100|0011010|1100111|0000011",
  "0001000|0011000|0111111|1111111|0111111|0011000|0001000", "0000011|0000011|0011000|0011000|1100000|1101100|0001100",
  "1110111|1010101|1010101|1010101|1010101|1010101|1011101", "1000000|1010000|1010100|1010101|1010100|1010000|1000000",
  "0000000|0100010|1100011|1111111|1100011|0100010|0000000", "0001110|0011100|0111000|1111110|0011100|0110000|1000000",
  "0101010|1111111|1000001|1011001|1000001|1111111|0101010", "0110000|0001100|0000011|0011100|1100000|0011000|0000110",
  "0011100|0011100|0011100|1111111|0111110|0011100|0001000", "0111110|1100011|0000011|0001110|0001100|0000000|0001100",
}
icons[0] = "1000001|0100010|0010100|0001000|0010100|0100010|1000001"
for i = 0, RANDOM do icons[i] = icons[i]:gsub("|", "\n"):gsub("0", " ") end

-- a word as the rows draw.pixels takes, and its width in pixels; kept, as most come every frame
local words, kept = {}, 0
local function word(text)
  local w = words[text]
  if w then return w[1], w[2] end
  local rows = { {}, {}, {}, {}, {} }
  local upper = text:upper()
  for i = 1, #upper do
    local glyph = font[upper:sub(i, i)]
    for r = 1, 5 do
      local bits = glyph and tonumber(glyph:sub(r * 2 - 1, r * 2), 16) or 0
      for b = 4, 0, -1 do rows[r][#rows[r] + 1] = (bits >> b) & 1 == 1 and "1" or " " end
      rows[r][#rows[r] + 1] = " "
    end
  end
  for r = 1, 5 do rows[r] = table.concat(rows[r]) end
  if kept > 500 then words, kept = {}, 0 end
  kept = kept + 1
  words[text] = { table.concat(rows, "\n"), max(1, #upper * 6 - 1) }
  return words[text][1], words[text][2]
end

-- text in x..x+w, its letters dot-sized pixels or less to fit; align -1 left, 0 centre, 1 right
local function write(text, x, y, w, dot, colour, align, glow)
  local rows, wide = word(text)
  if wide * dot > w then dot = w / wide end
  if dot >= 2 then dot = floor(dot) end
  local at = x + (w - wide * dot) * ((align or -1) + 1) * 0.5
  draw.pixels(rows, floor(at), floor(y), dot, { colour = colour, glow = glow or 0 })
  return dot
end

local brush = 3          -- the effect chosen
local grab = nil         -- the bar dragged: { id, x, value, moved }
local stroke = nil       -- the steps being painted: { from, code, before = the pattern as it was }
local pad = 0            -- the pad held
local last = { id = "", at = -100 }   -- the last bar tapped, and when
local frame = 0
local burst, seed, shown = 0, 1, -1   -- the streaks: how bright, where, for which step

-- what a value is, asked once
local infos = {}
local function infoOf(id)
  if not infos[id] then infos[id] = param.info(id) end
  return infos[id]
end

local function pick(id) return floor(param.get(id) + 0.5) end

local function readPattern(p)
  local s = {}
  for i = 0, 7 do
    local v = floor(param.get(string.char(97 + p) .. "." .. (i + 1)) + 0.5)
    for k = 0, 3 do
      s[i * 4 + k] = v % CODES
      v = v // CODES
    end
  end
  return s
end

local function writePattern(p, s)
  for i = 0, 7 do
    local v = 0
    for k = 3, 0, -1 do v = v * CODES + s[i * 4 + k] end
    local id = string.char(97 + p) .. "." .. (i + 1)
    if floor(param.get(id) + 0.5) ~= v then param.set(id, v) end
  end
end

local function begins(s, i) return i == 0 or s[i] >= CUT or s[i] % CUT ~= s[i - 1] % CUT end

-- the steps from a to b as one new block of what is painted; the neighbours stay blocks of their own
local function paint(before, a, b, code)
  if a > b then a, b = b, a end
  local s = {}
  for i = 0, 31 do s[i] = before[i] end
  if b < 31 and s[b + 1] % CUT ~= 0 and s[b + 1] < CUT then s[b + 1] = s[b + 1] + CUT end
  for i = a, b do s[i] = code end
  if code ~= 0 then s[a] = code + CUT end
  return s
end

local function randomPattern()
  local s, i = {}, 0
  local long = { 1, 2, 2, 2, 4, 4 }
  while i < 32 do
    local n, code = long[math.random(#long)], math.random() < 0.35 and 0 or math.random(RANDOM - 1)
    for k = i, min(31, i + n - 1) do s[k] = code end
    if code ~= 0 then s[i] = code + CUT end
    i = i + n
  end
  return s
end

local function shifted(s, length, by)
  local t = {}
  for i = 0, 31 do t[i] = s[i] end
  for i = 0, length - 1 do
    local from = (i - by) % length
    -- a block keeps its beginning, however it began
    t[i] = s[from] % CUT + ((begins(s, from) and s[from] % CUT ~= 0) and CUT or 0)
  end
  return t
end

-- a share, 0..1, that stays the same for the same k while the streaks hold still
local function share(k)
  local x = math.sin(k * 12.9898 + seed * 78.233) * 43758.5453
  return x - floor(x)
end

-- the rack strip, on the kits in front of this file (src/CELLS/runtime/rack.lua): the pattern, painted as in the full
-- view, the effects held, the whole's values
do
  local held = 0           -- the effect this strip holds
  function onRack(w, h)
    front(w, h, cyan, "none", function()
      if not down then stroke = nil end
      camo(223, 0, 0, 400, 130, pink, 1, 0.44)
      logo("GLITCH", 24, 24, 300, 72, "ghost", pink, cyan)
      local which, length, run = pick("pattern"), pick("length"), pick("run") == 1
      flip("run", 26, 132, 96, 44, neon[4], "SEQ")
      keys("pattern", 140, 132, 50, 44, cyan, nil, "PATTERN")
      picks("step", 26, 198, 150, 34, cyan, "")
      if tap(190, 198, 150, 34) then writePattern(which, randomPattern()) end
      rect(190, 198, 150, 34, { colour = "#1d1a24", fill = true }) rect(190, 198, 150, 34, { colour = neon[3], thick = 1.5 })
      put("ROLL", 190, 215, 150, 2.5, neon[3], 0)
      -- the steps
      local x0, y0, cw, ch = 372, 22, 42, 60
      local now, playing = floor(meter.get("step") + 0.5), floor(meter.get("effect") + 0.5)
      local function cellAt()
        local i = max(0, min(15, floor(((px - ox) / s - x0) / cw)))
        return i + ((py - oy) / s >= y0 + ch + 3 and 16 or 0)
      end
      local steps = readPattern(which)
      if tap(x0, y0, 16 * cw, 2 * ch + 6) then
        local i = cellAt()
        stroke = { from = i, code = steps[i] % CUT == brush and 0 or brush, before = steps }
      end
      if stroke then steps = paint(stroke.before, stroke.from, cellAt(), stroke.code) writePattern(which, steps) end
      rect(x0 - 5, y0 - 5, 16 * cw + 10, 2 * ch + 16, { colour = "#000000", fill = true, round = 4 })
      for i = 0, 31 do
        local x, y = x0 + i % 16 * cw, y0 + i // 16 * (ch + 6)
        local e, a = steps[i] % CUT, (i < length and 1 or 0.35)
        local new, on = begins(steps, i), run and now == i
        rect(x + (new and 2 or 0), y, cw - (new and 2 or 0), ch, { colour = e == 0 and tint(i % 4 == 0 and "#2a2460" or "#16133a", a) or tint(neon[e], (on and 1 or 0.55) * a), fill = true, glow = on and 9 or 0 })
        if e > 0 and new then draw.pixels(icons[e], ox + (x + 9) * s, oy + (y + 17) * s, max(1, floor(3.6 * s)), { colour = tint(on and night or white, a) }) end
        if on then rect(x, y + ch - 4, cw, 4, { colour = white, fill = true }) end
      end
      -- the effects: the upper part chooses the one painted with, HOLD plays it while touched
      local pw, touching = 672 / (RANDOM - 1), 0
      for e = 1, RANDOM - 1 do
        local x, c, lit = x0 + (e - 1) * pw, neon[e], brush == e
        if tap(x, 162, pw, 34) then brush = e end
        rect(x + 2, 162, pw - 4, 34, { colour = lit and tint(c, 0.9) or "#15121d", fill = true, glow = lit and 7 or 0 })
        draw.pixels(icons[e], ox + (x + pw / 2 - 12) * s, oy + 167 * s, max(1, floor(3.4 * s)), { colour = lit and night or c })
        local on = down and not stroke and over(x, 200, pw, 34) and (pressed or held > 0)
        if on then touching = e end
        rect(x + 2, 200, pw - 4, 34, { colour = tint(c, (on or playing == e) and 0.9 or 0.16), fill = true })
        rect(x + 2, 200, pw - 4, 34, { colour = tint(c, 0.8), thick = 1.5 })
        say("HOLD", x + 2, 209, pw - 4, 12, white)
      end
      if touching ~= held then held = touching param.set("hold", held) end
      row({ "length", "amount" }, 1096, 124, 95, 33, cyan)
      row({ "smooth", "shape" }, 1290, 124, 95, 33, violet)
      row({ "level", "mix" }, 1484, 124, 95, 33, pink)
    end)
  end
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  local px, py, down, pressed = draw.pointer()
  local function over(x, y, ww, hh) return px ~= nil and px >= x and px < x + ww and py >= y and py < y + hh end
  if not down then grab, stroke = nil, nil end

  local which, length = pick("pattern"), pick("length")
  local run = param.get("run") > 0.5
  local steps = readPattern(which)
  local playing, now = floor(meter.get("effect") + 0.5), floor(meter.get("step") + 0.5)
  local loud = min(1, meter.get("out"))
  if playing > 0 and now ~= shown then burst, seed = 1, now + 1 end
  shown = now
  burst = burst * 0.93

  local g = max(3, min(w * 0.006, h * 0.014))      -- the gaps
  local dot = max(1, min(floor(h / 190), floor(w / 420)))   -- a letter's pixel
  local line = max(1, dot * 0.75)
  local light = g * 1.6

  -- the sky, the sun's grid at the foot, and the streaks
  draw.rect(0, 0, w, h, { colour = night, fill = true })
  local horizon = h * 0.62
  for i = 0, 8 do
    local y = horizon + (h - horizon) * (i / 8) ^ 2
    draw.line(0, y, w, y, { colour = tint(pink, 0.10 + 0.012 * i), thick = line })
  end
  for i = -12, 12 do draw.line(w * 0.5 + i * w * 0.035, horizon, w * 0.5 + i * w * 0.16, h, { colour = tint(pink, 0.13), thick = line }) end
  local colour = neon[playing] or white
  for k = 1, 16 do
    local a = 0.22 + burst * (0.25 + 0.5 * share(k)) * (0.5 + 0.5 * loud)
    local long = h * (0.12 + 0.5 * share(k + 20))
    local x, y = w * share(k + 40), h * (0.1 + 0.95 * share(k + 60))
    local c = k % 4 == 0 and pink or k % 4 == 2 and cyan or (playing > 0 and colour or neon[7])
    draw.line(x, y, x + long * 0.6, y - long, { colour = tint(c, a), thick = dot * (1 + 3 * share(k + 80)), glow = light * (0.8 + burst) })
    for i = 1, 4 do   -- its crumbs
      local t, side = share(k * 7 + i), (share(k * 11 + i) - 0.5) * g * 6
      local size = dot * (1 + floor(3 * share(k * 13 + i)))
      draw.rect(x + long * 0.6 * t + side, y - long * t, size * 2, size, { colour = tint(i % 2 == 0 and white or c, a), fill = true })
    end
  end

  -- a box of glass with a neon edge
  local function box(x, y, ww, hh, c, lit, fill)
    draw.rect(x, y, ww, hh, { colour = fill or tint("#0c0a22", 0.72), fill = true })
    if lit then draw.rect(x, y, ww, hh, { colour = tint(c, 0.30), fill = true, glow = light }) end
    draw.rect(x, y, ww, hh, { colour = tint(c, lit and 1 or 0.55), thick = line })
  end
  local function button(text, x, y, ww, hh, c, lit)
    box(x, y, ww, hh, c, lit)
    write(text, x + g * 0.5, y + (hh - 5 * dot) * 0.5, ww - g, dot, lit and white or c, 0)
    return pressed and over(x, y, ww, hh)
  end

  -- the head: the name torn in two colours, SEQ, the patterns, their tools
  local top, headH = g, h * 0.105
  do
    local big = max(1, floor(min(headH / 7, w * 0.2 / 35)))
    local rows, wide = word("GLITCH")
    local tear = burst > 0.12 and floor(burst * 4 * (share(frame % 7) - 0.3)) * dot or 0
    local y = top + (headH - 5 * big) * 0.5
    draw.pixels(rows, g * 2 - dot - tear, y, big, { colour = tint(pink, 0.9), glow = light })
    draw.pixels(rows, g * 2 + dot + tear, y + dot * 0.5, big, { colour = tint(cyan, 0.8) })
    draw.pixels(rows, g * 2, y, big, { colour = white })
    local x = g * 4 + wide * big
    local each = (w - g - x) / 13
    local function nextButton(text, units, c, lit)
      local ww = each * units - g
      local hit = button(text, x, top, ww, headH, c, lit)
      x = x + each * units
      return hit
    end
    if nextButton(run and "SEQ ON" or "SEQ OFF", 2, neon[4], run) then param.set("run", run and 0 or 1) end
    for p = 0, 3 do
      if nextButton(string.char(65 + p), 1, cyan, p == which) then param.set("pattern", p) end
    end
    if nextButton("<", 0.8, neon[7]) then writePattern(which, shifted(steps, length, -1)) end
    if nextButton(">", 0.8, neon[7]) then writePattern(which, shifted(steps, length, 1)) end
    if nextButton("ROLL", 1.8, neon[3]) then writePattern(which, randomPattern()) end
    if nextButton("COPY>" .. string.char(65 + (which + 1) % 4), 2, neon[2]) then
      writePattern((which + 1) % 4, steps)
      param.set("pattern", (which + 1) % 4)
    end
    if nextButton("CLEAR", 1.6, neon[1]) then
      local none = {}
      for i = 0, 31 do none[i] = 0 end
      writePattern(which, none)
    end
  end

  -- the steps
  local seqY, seqH = top + headH + g * 1.5, h * 0.275
  do
    local cw, ch = (w - 2 * g) / 16, (seqH - g) * 0.5
    local function cell(i) return g + (i % 16) * cw, seqY + (i // 16) * (ch + g) end
    if pressed and over(g, seqY, 16 * cw, seqH) then
      local i = min(15, floor((px - g) / cw)) + (py >= seqY + ch + g * 0.5 and 16 or 0)
      stroke = { from = i, code = (steps[i] % CUT == brush) and 0 or brush, before = steps }
    end
    if stroke and px then
      local i = max(0, min(15, floor((px - g) / cw))) + (py >= seqY + ch + g * 0.5 and 16 or 0)
      steps = paint(stroke.before, stroke.from, i, stroke.code)
      writePattern(which, steps)
    end
    for i = 0, 31 do
      local x, y = cell(i)
      local a = i < length and 1 or 0.35
      draw.rect(x + 1, y, cw - 2, ch, { colour = tint(i % 4 == 0 and "#2a2460" or "#16133a", 0.62 * a), fill = true })
    end
    local i = 0
    while i < 32 do
      local e, to = steps[i] % CUT, i + 1
      while to < 32 and to % 16 ~= 0 and not begins(steps, to) do to = to + 1 end
      if e ~= 0 then
        local x, y = cell(i)
        local bw = (to - i) * cw
        local hot = run and pad == 0 and now >= i and now < to
        local a = (i < length and 1 or 0.3) * (run and 1 or 0.55)
        local c = neon[e]
        draw.rect(x + 2, y + 1, bw - 4, ch - 2, { colour = tint(c, (hot and 0.75 or 0.26) * a), fill = true, glow = hot and light * 1.5 or g * 0.7 })
        draw.rect(x + 2, y + 1, bw - 4, ch - 2, { colour = tint(c, a), thick = line * 1.5 })
        local id = max(1, floor(min(ch * 0.42 / 7, cw * 0.5 / 7)))
        draw.pixels(icons[e], x + (min(bw, cw) - 7 * id) * 0.5, y + ch * 0.14, id, { colour = tint(hot and night or c, a) })
        write(names[e], x + g, y + ch * 0.72, bw - 2 * g, dot, tint(white, a), bw > cw * 1.5 and -1 or 0)
      end
      i = to
    end
    if run and now < length then   -- where it plays
      local x, y = cell(now)
      draw.rect(x + 1, y - g * 0.5, cw - 2, max(2, g * 0.5), { colour = white, fill = true, glow = light })
    end
  end

  -- the pads
  local padY, padH = seqY + seqH + g * 1.5, h * 0.225
  do
    local pw = (w - g) / (RANDOM + 1)
    local holdH = padH * 0.40
    local touched = 0
    local small = min(dot, (pw - g * 1.8) / 41)   -- one size for all their names: the longest, SHUFFLE, fits
    if small >= 2 then small = floor(small) end
    for k = 0, RANDOM do
      local e = (k + 1) % (RANDOM + 1)                       -- ERASE last
      local x, c = g + k * pw, e == 0 and dim or neon[e]
      local chosen, sounds = e == brush, e > 0 and e < RANDOM and playing == e
      local chooseH = e > 0 and e < RANDOM and padH - holdH - g * 0.5 or padH
      box(x, padY, pw - g, chooseH, c, chosen)
      local id = max(1, floor(min(chooseH * 0.5, pw * 0.5) / 7))
      draw.pixels(icons[e], floor(x + (pw - g - 7 * id) * 0.5), padY + (chooseH - 5 * dot - g) * 0.5 - 3.5 * id + g * 0.3, id,
        { colour = chosen and white or c, glow = sounds and g or 0 })
      write(names[e], x + g * 0.4, padY + chooseH - 5 * small - g, pw - g * 1.8, small, chosen and white or c, 0)
      if pressed and over(x, padY, pw - g, chooseH) then brush = e end
      if e > 0 and e < RANDOM then
        local y = padY + padH - holdH
        local on = down and not stroke and not grab and over(x, y, pw - g, holdH)
        if on and (pressed or pad ~= 0) then touched = e end   -- pressed here, or slid over from another
        box(x, y, pw - g, holdH, c, sounds, tint(c, 0.16))
        write("HOLD", x + g * 0.5, y + (holdH - 5 * dot) * 0.5, pw - 2 * g, dot, sounds and white or tint(c, 0.9), 0)
      end
    end
    if touched ~= pad then   -- only what this finger did is undone: HOLD may be played from elsewhere
      pad = touched
      param.set("hold", pad)
    end
  end

  -- the bars
  local footY = padY + padH + g * 1.5
  local footH = h - g - footY
  local function bar(id, x, y, ww, hh, c)
    local info = infoOf(id)
    local v = param.get(id)
    local options = info.options and #info.options > 0 and #info.options or 0
    local least, most = info.min, info.max
    if options > 0 then least, most = 0, options - 1 end
    local held = grab and grab.id == id
    write(info.label, x, y, ww * 0.5, dot, held and white or c)
    write(param.text(id), x + ww * 0.5, y, ww * 0.5, dot, white, 1)
    local by = y + 5 * dot + g * 0.7
    local bh = max(4, hh - 5 * dot - g * 1.9)
    local n = options > 0 and options or max(10, min(32, floor(ww / (bh * 0.45))))
    local cw = ww / n
    local t = (v - least) / max(1e-6, most - least)
    local off = { colour = tint(c, 0.13), fill = true }
    local on, bright = { colour = tint(c, held and 1 or 0.85), fill = true }, { colour = tint(c, held and 1 or 0.85), fill = true, glow = g }
    for i = 0, n - 1 do
      local lit
      if options > 0 then lit = i == floor(v + 0.5)
      elseif middle[id] then
        local at = (i + 0.5) / n
        lit = (at > 0.5 and at <= t + 0.5 / n) or (at < 0.5 and at >= t - 0.5 / n)
      else lit = (i + 0.5) / n <= t end
      draw.rect(x + i * cw, by, cw - max(1, dot), bh, not lit and off or (options > 0 or i % 2 == 0) and bright or on)
    end
    if options == 0 then draw.rect(x + max(0, min(1, t)) * (ww - 2 * dot), by - dot, 2 * dot, bh + 2 * dot, { colour = white, fill = true }) end
    if pressed and over(x, y, ww, hh) then
      if last.id == id and frame - last.at < 25 and options == 0 then
        param.set(id, info.default)
        last.at = -100
      else
        grab = { id = id, x = px, value = v, moved = false }
        last.id, last.at = id, frame
        if options > 0 and py >= by then   -- a choice: the one under the finger
          grab.value = max(0, min(options - 1, floor((px - x) / cw)))
          param.set(id, grab.value)
        end
      end
    elseif held and down then
      if abs(px - grab.x) > 4 then grab.moved = true end
      if grab.moved then
        last.at = -100
        local to = max(least, min(most, grab.value + (px - grab.x) / ww * (options > 0 and options or most - least)))
        if options > 0 or id == "length" or id == "seed" or id == "reach" or id == "bits" or id == "drop" then to = floor(to + 0.5) end
        if to ~= v then param.set(id, to) end
      end
    end
  end
  local function bars(ids, x, ww, c, title)
    box(x, footY, ww, footH, c, false)
    local inX, inW = x + g * 1.5, ww - 3 * g
    local rows = 3
    local y, each = footY + g * 1.2, (footH - g * 1.6) / rows
    if title then
      write(title, inX, y + (each - 5 * dot * 1.5) * 0.5, inW, dot * 1.5, c, 0)
      return
    end
    for i, id in ipairs(ids) do bar(id, inX, y + (i - 1) * each, inW, each, c) end
  end
  local unitW = (w - 2 * g) / 4.4
  if #own[brush] > 0 then
    bars(own[brush], g, unitW * 1.4 - g, neon[brush])
  else
    bars({}, g, unitW * 1.4 - g, neon[brush], brush == 0 and "PAINTS NOTHING" or "ANY EFFECT")
  end
  for i, ids in ipairs(all) do bars(ids, g + unitW * (0.4 + i), unitW - (i < 3 and g or 0), i == 3 and pink or cyan) end

  -- what comes in and goes out, under MIX and LEVEL
  do
    local x, ww = g + unitW * 3.4 + g * 1.5, unitW - 3 * g
    local each = (footH - g * 1.6) / 3
    local y = footY + g * 1.2 + 2 * each
    for i, m in ipairs({ "in", "out" }) do
      local yy = y + (i - 1) * each * 0.45
      local t = max(0, min(1, 1 + math.log(max(meter.get(m), 1e-5), 10) / 3))   -- -60..0 dB
      write(m, x, yy, ww * 0.16, dot, pink)
      local n = 20
      local cw = ww * 0.82 / n
      for k = 0, n - 1 do
        local lit = (k + 0.5) / n <= t
        draw.rect(x + ww * 0.18 + k * cw, yy, cw - max(1, dot), 5 * dot, { colour = tint(k > 17 and neon[1] or k > 13 and neon[3] or neon[4], lit and 0.95 or 0.13), fill = true })
      end
    end
  end
  local shade = { colour = "#00000040" }
  for y = 0, h, max(4, dot * 3) do draw.line(0, y, w, y, shade) end   -- an old tube's lines
end
