-- TUNER's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels", and
-- scripture/brain/cells/tuner.md): GLITCH's neon on a night sky, everything in square pixels.
--
-- The note is a picture that breaks up the further the string is off, and stands still when it is in
-- tune. From the top: the tuning, A4 and MUTE; the note with its cents; the scale, 50 cents each way,
-- and a strobe that runs left when flat, right when sharp; the strings, tapped to keep one.

local put, kitStrip = write, strip   -- the kit's, which is in front of this file: hidden below by this panel's own
local floor, max, min, abs = math.floor, math.max, math.min, math.abs

local night, white, dim = "#070714", "#f4f0ff", "#8a86b8"
local flat, sharp, good, violet, amber = "#21e6ff", "#ff2bd6", "#3dff6e", "#8a5bff", "#ffe234"

-- the strings' notes as MIDI numbers, the thickest first; by the number of the value "tuning", whose
-- names the cell has (main.cpp)
local tunings = { [0] = false,
  { 40, 45, 50, 55, 59, 64 }, { 39, 44, 49, 54, 58, 63 }, { 38, 43, 48, 53, 57, 62 }, { 38, 45, 50, 55, 59, 64 },
  { 36, 43, 48, 53, 57, 62 }, { 38, 43, 50, 55, 59, 62 }, { 38, 45, 50, 54, 57, 62 }, { 40, 47, 52, 56, 59, 64 },
  { 38, 45, 50, 55, 57, 62 }, { 35, 40, 45, 50, 55, 59, 64 }, { 28, 33, 38, 43 }, { 23, 28, 33, 38, 43 },
}
local names = { [0] = "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local inTune = 3       -- cents either way that count as in tune
local settled = 25     -- frames a string must stay there to be ticked off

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

-- letters of five by five pixels, a hexadecimal pair a row (GLITCH's, and the sharp)
local font = {
  A = "0E111F1111", B = "1E111E111E", C = "0F1010100F", D = "1E1111111E", E = "1F101E101F", F = "1F101E1010", G = "0F1013110F",
  H = "11111F1111", I = "0E0404040E", J = "070202120C", K = "11121C1211", L = "101010101F", M = "111B151111", N = "1119151311",
  O = "0E1111110E", P = "1E111E1010", Q = "0E1115120D", R = "1E111E1211", S = "0F100E011E", T = "1F04040404", U = "111111110E",
  V = "1111110A04", W = "1111151B11", X = "110A040A11", Y = "110A040404", Z = "1F0204081F",
  ["0"] = "0E1315190E", ["1"] = "040C04040E", ["2"] = "1E010E101F", ["3"] = "1E010E011E", ["4"] = "11111F0101", ["5"] = "1F101E011E",
  ["6"] = "0E101E110E", ["7"] = "1F01020408", ["8"] = "0E110E110E", ["9"] = "0E110F010E",
  ["-"] = "00000E0000", ["+"] = "00040E0400", ["."] = "0000000004", ["<"] = "0204080402", [">"] = "0804020408", ["#"] = "0A1F0A1F0A",
}

-- a word as five rows for draw.pixels, its width in pixels, and the rows three times as wide, each on
-- its own; kept, as most come every frame
local words, kept = {}, 0
local function word(text)
  local w = words[text]
  if not w then
    local rows, wide = { {}, {}, {}, {}, {} }, {}
    local upper = text:upper()
    for i = 1, #upper do
      local glyph = font[upper:sub(i, i)]
      for r = 1, 5 do
        local bits = glyph and tonumber(glyph:sub(r * 2 - 1, r * 2), 16) or 0
        for b = 4, 0, -1 do rows[r][#rows[r] + 1] = (bits >> b) & 1 == 1 and "1" or " " end
        rows[r][#rows[r] + 1] = " "
      end
    end
    for r = 1, 5 do
      rows[r] = table.concat(rows[r])
      wide[r] = rows[r]:gsub(".", "%0%0%0")
    end
    if kept > 500 then words, kept = {}, 0 end
    kept = kept + 1
    w = { table.concat(rows, "\n"), max(1, #upper * 6 - 1), wide }
    words[text] = w
  end
  return w[1], w[2], w[3]
end

-- text in x..x+w, its letters dot-sized pixels or less to fit; align -1 left, 0 centre, 1 right
local function write(text, x, y, w, dot, colour, align, glow)
  if text == "" then return end
  local rows, wide = word(text)
  if wide * dot > w then dot = w / wide end
  if dot >= 2 then dot = floor(dot) end
  draw.pixels(rows, floor(x + (w - wide * dot) * ((align or -1) + 1) * 0.5), floor(y), dot, { colour = colour, glow = glow or 0 })
end

local function pick(id) return floor(param.get(id) + 0.5) end
local function nameOf(note) return names[note % 12] .. (note // 12 - 1) end

local tick = 0
local note, cents = nil, 0        -- the note aimed at, and how far off the needle stands; kept as the string dies away
local target = nil                -- the string the note is one of
local held, ticked = 0, {}        -- frames in tune; the strings done
local under = ""                  -- the tuning and A4 the ticks were made under
local run = 0                     -- where the strobe is, in its cells

-- a share, 0..1, that stays the same for the same k while the picture holds still
local function share(k)
  local x = math.sin(k * 12.9898 + (tick // 4 % 97) * 78.233) * 43758.5453
  return x - floor(x)
end

-- the note that is meant by a pitch (a MIDI number with its fraction), and its string
local function aimOf(pitch, strings, only)
  if not strings then
    if note and abs(pitch - note) < 0.6 then return note end   -- no flicker half way
    return floor(pitch + 0.5)
  end
  if only > 0 then return strings[#strings + 1 - only], #strings + 1 - only end
  local which = 1
  for i = 2, #strings do
    if abs(pitch - strings[i]) < abs(pitch - strings[which]) then which = i end
  end
  if target and abs(pitch - strings[target]) < abs(pitch - strings[which]) + 0.4 then which = target end
  return strings[which], which
end

-- what is heard, and what it should be: once a frame, for either view
local tuning, a4, strings, count, only, muted, hz, heard
local function listen()
  tuning, a4 = max(0, min(#tunings, pick("tuning"))), param.get("a4")
  if a4 < 1 then a4 = 440 end
  strings = tunings[tuning]
  count = strings and #strings or 0
  only = pick("string")                    -- 1 the thinnest, as guitarists count; 0 AUTO
  if only > count then only = 0 end
  muted = param.get("mute") > 0.5
  local now = tuning .. " " .. a4
  if now ~= under then under, ticked, note, target, held = now, {}, nil, nil, 0 end

  -- what is heard, and what it should be
  hz = meter.get("freq")
  heard = hz > 10
  if heard then
    local pitch = 69 + 12 * math.log(hz / a4, 2)
    local aim, which = aimOf(pitch, strings, only)
    local off = (pitch - aim) * 100
    if aim ~= note or which ~= target then cents, held = off, 0 else cents = cents + 0.3 * (off - cents) end
    note, target = aim, which
    held = abs(cents) <= inTune and held + 1 or 0
    if held >= settled and which then ticked[which] = true end
  else
    held = 0
  end
end

-- the rack strip, on the kits in front of this file (src/CELLS/runtime/rack.lua)
do
  local a4s = {}
  for i = 415, 466 do a4s[#a4s + 1] = i end
  function onRack(w, h)
    tick = tick + 1
    listen()
    local off = abs(cents)
    local tuned = note ~= nil and off <= inTune
    local c = not note and violet or tuned and good or cents < 0 and flat or sharp
    local live = heard and 1 or 0.45
    front(w, h, violet, "foot", function()
      camo(211, 0, 0, 420, 226, violet, 1, 0.44)
      logo("TUNER", 24, 26, 310, 74, "ghost", sharp, flat)
      picks("tuning", 26, 142, 220, 40, violet)
      kitStrip("a4", 262, 142, 160, 40, amber, a4s)
      flip("mute", 440, 142, 80, 40, "#ff2e55", "MUTE")
      -- the note, its cents, and what to do
      frameOf(556, 34, 660, 176, c)
      put(note and nameOf(note) or "-", 570, 84, 190, 15, tint(tuned and good or white, live), 0, tuned and heard and 12 or 0)
      put(not note and "PLAY A STRING" or tuned and "IN TUNE" or cents < 0 and "TUNE UP" or "TUNE DOWN", 780, 62, 260, 4, tint(c, live), -1)
      if note then
        put(string.format("%+.1f", cents), 1040, 62, 164, 5, tint(c, live), 1)
        put(string.format("%.2f HZ", hz), 1040, 98, 164, 2.5, grey, 1)
      end
      local far = note and max(-20, min(20, cents / 2.5)) or 0
      for i = -20, 20 do
        local lit = heard and (abs(i) <= 1 and tuned or i < -1 and i >= far - 0.5 or i > 1 and i <= far + 0.5)
        local tall = i % 5 == 0 and 44 or 32
        rect(886 + i * 15.6 - 5, 192 - tall, 11, tall, { colour = tint(abs(i) <= 1 and good or i < 0 and flat or sharp, lit and 1 or 0.18), fill = true, glow = lit and 6 or 0 })
      end
      if note then rect(886 + far * 15.6 - 3, 140, 6, 58, { colour = tint(white, live), fill = true }) end
      -- the strings; CHROMATIC shows the twelve notes
      local n = strings and count + 1 or 12
      local across = n > 8 and 6 or 4
      local cw, x0 = 384 / across, 1240
      for i = 1, n do
        local x, y = x0 + (i - 1) % across * cw, 40 + (i - 1) // across * 86
        local s1 = i - 1
        local number = strings and count + 1 - s1 or 0
        local lit, colour, text = false, violet, "AUTO"
        if not strings then lit = note ~= nil and note % 12 == s1 text = names[s1]
        elseif i == 1 then lit = only == 0
        else
          lit = only == number or note ~= nil and target == s1
          colour = (ticked[s1] or target == s1 and tuned) and good or target == s1 and note and c or violet
          text = nameOf(strings[s1])
        end
        if strings and tap(x, y, cw, 78) then param.set("string", number > count and 0 or only == number and 0 or number) end
        rect(x + 3, y, cw - 6, 78, { colour = lit and tint(colour, 0.85) or "#15121d", fill = true, glow = lit and 8 or 0 })
        rect(x + 3, y, cw - 6, 78, { colour = tint(colour, lit and 1 or 0.6), thick = 1.5 })
        put(text, x + 6, y + 34, cw - 12, 4, lit and night or white, 0)
        if strings and i > 1 then put(ticked[s1] and "OK" or only == number and "ONLY" or tostring(number), x + 6, y + 64, cw - 12, 2, lit and night or grey, 0) end
      end
    end, "in", false)
  end
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  tick = tick + 1
  listen()
  local px, py, _, pressed = draw.pointer()
  local function over(x, y, ww, hh) return px ~= nil and px >= x and px < x + ww and py >= y and py < y + hh end

  local off = abs(cents)
  local tuned = note ~= nil and off <= inTune
  local locked = heard and tuned
  local colour = not note and violet or tuned and good or cents < 0 and flat or sharp
  local torn = (not heard or tuned) and 0 or min(1, 0.12 + (off - inTune) / 40)   -- how broken the picture is
  local live = heard and 1 or 0.4

  local g = max(3, min(w * 0.006, h * 0.018))               -- the gaps
  local dot = max(1, min(floor(h / 170), floor(w / 400)))   -- a letter's pixel
  local line = max(1, dot * 0.75)
  local light = g * 1.6

  -- the sky, the sun's grid, and the streaks: more of them the further off
  draw.rect(0, 0, w, h, { colour = night, fill = true })
  local horizon, grid = h * 0.60, locked and good or sharp
  for i = 0, 8 do
    local y = horizon + (h - horizon) * (i / 8) ^ 2
    draw.line(0, y, w, y, { colour = tint(grid, 0.10 + 0.012 * i), thick = line })
  end
  for i = -12, 12 do draw.line(w * 0.5 + i * w * 0.035, horizon, w * 0.5 + i * w * 0.16, h, { colour = tint(grid, 0.13), thick = line }) end
  for k = 1, floor(torn * 16 + 0.5) do
    local x, y, long = w * share(k + 40), h * (0.15 + 0.6 * share(k + 60)), w * (0.03 + 0.14 * share(k + 20))
    draw.rect(x, y, long, dot * (1 + floor(3 * share(k + 80))), { colour = tint(k % 3 == 0 and white or k % 3 == 1 and flat or sharp, 0.15 + 0.35 * torn), fill = true })
  end

  -- a box of glass with a neon edge
  local function box(x, y, ww, hh, c, lit, a)
    a = a or 1
    draw.rect(x, y, ww, hh, { colour = tint("#0c0a22", 0.72), fill = true })
    if lit then draw.rect(x, y, ww, hh, { colour = tint(c, 0.30 * a), fill = true, glow = light }) end
    draw.rect(x, y, ww, hh, { colour = tint(c, (lit and 1 or 0.55) * a), thick = line })
  end
  local function button(text, x, y, ww, hh, c, lit)
    box(x, y, ww, hh, c, lit)
    write(text, x + g * 0.5, y + (hh - 5 * dot) * 0.5, ww - g, dot, lit and white or c, 0)
    return pressed and over(x, y, ww, hh)
  end

  -- the head: the name, the tuning, A4, MUTE
  local top, headH = g, h * 0.125
  do
    local big = max(1, floor(min(headH / 7, w * 0.17 / 29)))
    local rows, wide = word("TUNER")
    local tear = torn > 0.1 and floor(torn * 4 * (share(3) - 0.5)) * dot or 0
    local y = top + (headH - 5 * big) * 0.5
    draw.pixels(rows, g * 2 - dot - tear, y, big, { colour = tint(sharp, 0.9), glow = light })
    draw.pixels(rows, g * 2 + dot + tear, y + dot * 0.5, big, { colour = tint(flat, 0.8) })
    draw.pixels(rows, g * 2, y, big, { colour = white })
    local x = g * 4 + wide * big
    local each = (w - g - x) / 13
    local function nextButton(text, units, c, lit)
      local hit = button(text, x, top, each * units - g, headH, c, lit)
      x = x + each * units
      return hit
    end
    local many = #tunings + 1
    if nextButton("<", 1, violet) then param.set("tuning", (tuning - 1) % many) end
    if nextButton(param.text("tuning"), 4, violet, true) then param.set("tuning", (tuning + 1) % many) end
    if nextButton(">", 1, violet) then param.set("tuning", (tuning + 1) % many) end
    if nextButton("-", 1, amber) then param.set("a4", max(415, floor(a4 + 0.5) - 1)) end
    if nextButton("A4 " .. floor(a4 + 0.5), 2.8, amber, abs(a4 - 440) > 0.4) then param.set("a4", 440) end
    if nextButton("+", 1, amber) then param.set("a4", min(466, floor(a4 + 0.5) + 1)) end
    if nextButton("MUTE", 2.2, "#ff2e55", muted) then param.set("mute", muted and 0 or 1) end
  end

  -- the note, each of its rows cut in three that slip sideways by themselves
  local noteY, noteH = top + headH + g * 1.5, h * 0.36
  do
    local _, wide, rows = word(note and names[note % 12] or "-")
    local slice = max(1, floor(noteH / 17))
    local x0, y0 = floor((w - wide * 3 * slice) * 0.5), floor(noteY + (noteH - 15 * slice) * 0.5)
    local ghost = dot + torn * slice
    for k = 0, 14 do
      local row, y = rows[k // 3 + 1], y0 + k * slice
      local slip = torn > 0 and share(k) < 0.25 + 0.6 * torn and floor((share(k + 30) - 0.5) * 8 * torn + 0.5) * slice or 0
      if torn > 0 then
        draw.pixels(row, x0 + slip - ghost, y, slice, { colour = tint(flat, 0.75) })
        draw.pixels(row, x0 + slip + ghost, y, slice, { colour = tint(sharp, 0.75) })
      end
      draw.pixels(row, x0 + slip, y, slice, { colour = tint(locked and good or white, live), glow = locked and light * 1.5 or 0 })
    end
    if note then write(tostring(note // 12 - 1), x0 + (wide * 3 + 7) * slice, y0 + 10 * slice, w * 0.1, slice, tint(colour, live)) end
    -- left: what to do; right: the numbers
    local side, mid = w * 0.27, noteY + noteH * 0.5
    local loudY, smallY = mid - 7.5 * dot - g, mid + 7.5 * dot + g
    local say = not note and "PLAY A STRING" or tuned and "IN TUNE" or cents < 0 and "TUNE UP" or "TUNE DOWN"
    write(say, g * 2, loudY, side, dot * 3, tint(colour, note and live or 0.8), -1, locked and light or 0)
    if note then
      write(string.format("%s IS %.2f HZ", nameOf(note), a4 * 2 ^ ((note - 69) / 12)), g * 2, smallY, side, dot, dim)
      local far = off >= 99.5
      local amount = far and string.format("%+.2f", cents / 100) or string.format("%+.1f", cents)
      if amount == "-0.0" then amount = "+0.0" end
      write(amount, w - side - g * 2, loudY, side, dot * 3, tint(colour, live), 1)
      write((far and "SEMITONES" or "CENTS") .. (heard and string.format("  %.2f HZ", hz) or ""), w - side - g * 2, smallY, side, dot, dim, 1)
    end
  end

  -- the scale: lit from the middle out to where the string is
  local scaleY, scaleH = noteY + noteH + g, h * 0.13
  do
    local n = 51
    local cw = (w - 2 * g) / n
    local at = note and max(-25, min(25, cents / 2)) or 0
    for i = 0, n - 1 do
      local k = i - 25
      local tall = (k % 5 == 0 and 1 or 0.72) * scaleH
      local c = abs(k) <= 1 and good or k < 0 and flat or sharp
      local lit
      if not heard then lit = false
      elseif abs(k) <= 1 then lit = tuned
      elseif k < 0 then lit = k >= at - 0.5
      else lit = k <= at + 0.5 end
      draw.rect(g + i * cw, scaleY + scaleH - tall, cw - max(1, dot), tall, { colour = tint(c, lit and 0.9 or 0.16), fill = true, glow = lit and g * 0.8 or 0 })
    end
    if note then
      draw.rect(g + (at + 25.5) * cw - dot * 1.5, scaleY - g * 0.5, dot * 3, scaleH + g, { colour = tint(white, live), fill = true, glow = heard and light or 0 })
    end
  end

  -- the strobe: it stands when the string is right
  local strobeY, strobeH = scaleY + scaleH + g * 1.2, h * 0.055
  do
    if heard then run = (run + max(-0.45, min(0.45, cents * 0.02))) % 2 end
    local n = 40
    local cw = (w - 2 * g) / n
    local o = { colour = tint(colour, heard and 0.75 or 0.14), fill = true }
    for row = 0, 1 do
      for i = -2, n, 2 do
        local from = i + (run + row) % 2
        local to = min(n, from + 1)
        from = max(0, from)
        if to > from then draw.rect(g + from * cw, strobeY + row * strobeH * 0.5, (to - from) * cw, strobeH * 0.5 - 1, o) end
      end
    end
  end

  -- the strings; CHROMATIC shows the twelve notes
  local stringY = strobeY + strobeH + g * 1.5
  local stringH = h - g - stringY
  do
    local n = strings and count + 1 or 12
    local pw = (w - g) / n
    local big = max(1, min(floor((stringH - 5 * dot - 3 * g) / 5), floor((pw - 3 * g) / 17)))
    for i = 1, n do
      local x = g + (i - 1) * pw
      if not strings then
        local lit = note ~= nil and note % 12 == i - 1
        box(x, stringY, pw - g, stringH, lit and colour or violet, lit, lit and live or 1)
        write(names[i - 1], x + g, stringY + (stringH - 5 * big) * 0.5, pw - 3 * g, big, lit and white or dim, 0)
      elseif i == 1 then
        if button("AUTO", x, stringY, pw - g, stringH, violet, only == 0) then param.set("string", 0) end
      else
        local s = i - 1
        local number = count + 1 - s
        local aimed, kept = note ~= nil and target == s, only == number
        local c = (ticked[s] or aimed and tuned) and good or aimed and colour or kept and white or violet
        box(x, stringY, pw - g, stringH, c, aimed or kept, aimed and max(live, 0.7) or 1)
        write(nameOf(strings[s]), x + g, stringY + g, pw - 3 * g, big, (aimed or kept) and white or c, 0)
        write(ticked[s] and "OK" or kept and "ONLY" or tostring(number), x + g, stringY + stringH - 5 * dot - g, pw - 3 * g, dot, ticked[s] and good or dim, 0)
        if pressed and over(x, stringY, pw - g, stringH) then
          param.set("string", kept and 0 or number)
          ticked[s], note, target, held = nil, nil, nil, 0
        end
      end
    end
  end

  local shade = { colour = "#00000040" }
  for y = 0, h, max(4, dot * 3) do draw.line(0, y, w, y, shade) end   -- an old tube's lines
end
