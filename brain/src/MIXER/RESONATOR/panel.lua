-- RESONATOR's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels", and
-- scripture/brain/cells/resonator.md): GLITCH's neon on a night sky, everything in square pixels.
--
-- From the top: the name and the six models (or, with SYNTH, the string synth's effects); the strings,
-- as many as the polyphony, shaking with what comes out, with where they are struck and the note; the
-- five knobs of the module as bars; then what plays it (STRIKE, STRUM on the beat, MIDI), the input and
-- the output. A bar is dragged sideways, its whole width its whole range; two quick taps put it back.

local put, hold = write, pad   -- the kit's, which is in front of this file: hidden below by this panel's own
local floor, max, min, abs = math.floor, math.max, math.min, math.abs

local night, white, dim = "#070714", "#f4f0ff", "#8a86b8"
local pink, cyan = "#ff2bd6", "#21e6ff"
local neon = { "#ff2e55", "#ff8a1f", "#ffe234", "#3dff6e", "#21f3ff", "#3d7dff", "#8a5bff", "#cf3bff", "#ff2bb0" }
local modelColour = { [0] = neon[5], neon[4], neon[3], neon[2], neon[7], neon[6] }
local models = { [0] = "MODAL", "SYMPATH", "STRING", "FM", "SYMP QNT", "STR+VERB" }   -- short: each fits its button in big letters
local effects = { [0] = "FORMANT", "CHORUS", "REVERB", "FORMANT 2", "ENSEMBLE", "REVERB 2" }
local names = { [0] = "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local middle = { gain = true }   -- lit from the middle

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
  ["-"] = "00000E0000", ["+"] = "00040E0400", ["/"] = "0102040810", ["."] = "0000000004", ["%"] = "1902041013", ["<"] = "0204080402",
  [">"] = "0804020408", ["#"] = "0A1F0A1F0A",
}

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
  if text == "" then return end
  local rows, wide = word(text)
  if wide * dot > w then dot = w / wide end
  if dot >= 2 then dot = floor(dot) end
  draw.pixels(rows, floor(x + (w - wide * dot) * ((align or -1) + 1) * 0.5), floor(y), dot, { colour = colour, glow = glow or 0 })
end

local grab = nil                       -- the bar dragged: { id, x, value, moved }
local last = { id = "", at = -100 }    -- the last bar tapped, and when
local frame = 0
local swing, flash = 0, 0              -- how far the strings shake; how bright a strum is
local phase = 0
local striking = false

local infos = {}
local function infoOf(id)
  if not infos[id] then infos[id] = param.info(id) end
  return infos[id]
end
local function pick(id) return floor(param.get(id) + 0.5) end

-- the rack strip, on the kits in front of this file (src/CELLS/runtime/rack.lua)
do
  local swinging, struck, turn = 0, 0, 0
  -- a string a voice, shaking with what comes out, struck where POSITION says
  local function strings(x, y, w, h, c)
    frameOf(x, y, w, h, c)
    swinging = max(min(1, meter.get("out") * 1.6), swinging * 0.9)
    struck = meter.get("strum") > 0.5 and 1 or struck * 0.88
    turn = turn + 0.35 + 0.5 * param.get("frequency")
    local voices, bright = pick("polyphony") + 1, param.get("brightness")
    for v = 1, voices do
      local yy, p = y + h * v / (voices + 1), {}
      local a = h / (voices + 1) * 0.42 * min(1, swinging * (1.2 - 0.6 * param.get("damping")) + struck * 0.4)
      for i = 0, 40 do
        local u = i / 40
        p[#p + 1] = x + 10 + (w - 20) * u
        p[#p + 1] = yy + a * sin(math.pi * u) * (1 + bright * 0.6 * sin(3 * math.pi * u)) * sin(turn * (1 + v * 0.13) + v)
      end
      path(p, v % 2 == 0 and cyan or c, 3, 5 + 6 * swinging)
      rect(x + 10 + (w - 20) * (0.05 + 0.9 * param.get("position")) - 4, yy - 9, 8, 18, { colour = tint(white, 0.5 + 0.5 * struck), fill = true })
    end
    local heard = meter.get("pitch")
    local n = heard > 1 and floor(heard + 0.5) or 30 + floor(param.get("frequency") * 60 + 0.5)
    put(names[n % 12] .. n // 12 - 1, x + w - 90, y + 20, 80, 4, white, 1)
  end
  function onRack(w, h)
    local model, egg = max(0, min(5, pick("model"))), pick("egg") == 1
    local c = modelColour[model]
    front(w, h, c, "foot", function()
      camo(227, 0, 0, 470, 226, violet, 1, 0.44)
      logo("RESONATOR", 24, 26, 380, 66, "ghost", pink, cyan)
      tag(egg and "STRING SYNTH: " .. effects[model] or "STRINGS, TUBES AND PLATES", 26, 104, 290, 14, white)
      picks("model", 26, 164, 220, 44, c)
      picks("polyphony", 262, 164, 130, 44, c, "VOICES")
      strings(424, 34, 280, 172, c)
      hold("strike", 730, 36, 130, 84, neon[1], "STRIKE")
      picks("every", 730, 164, 130, 40, neon[9], "STRUM")
      row({ "frequency", "structure", "brightness", "damping", "position" }, 928, 124, 100, 35, { c, neon[3], neon[4], neon[6], neon[8] })
      row({ "volume", "mix" }, 1458, 124, 100, 35, white)
    end)
  end
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  local px, py, down, pressed = draw.pointer()
  local function over(x, y, ww, hh) return px ~= nil and px >= x and px < x + ww and py >= y and py < y + hh end
  if not down then grab = nil end

  local model, egg = max(0, min(5, pick("model"))), param.get("egg") > 0.5
  local colour = modelColour[model]
  local loud = min(1, meter.get("out") * 1.6)
  if meter.get("strum") > 0.5 then flash = 1 end
  flash = flash * 0.88
  swing = max(loud, swing * 0.9)
  phase = phase + 0.35 + 0.5 * param.get("frequency")

  local g = max(3, min(w * 0.006, h * 0.014))
  local dot = max(2, min(floor(h / 190), floor(w / 420)))   -- never one: letters five pixels high cannot be read
  local line = max(1, dot * 0.75)
  local light = g * 1.6

  -- the sky and the sun's grid
  draw.rect(0, 0, w, h, { colour = night, fill = true })
  local horizon = h * 0.62
  for i = 0, 8 do
    local y = horizon + (h - horizon) * (i / 8) ^ 2
    draw.line(0, y, w, y, { colour = tint(pink, 0.10 + 0.012 * i), thick = line })
  end
  for i = -12, 12 do draw.line(w * 0.5 + i * w * 0.035, horizon, w * 0.5 + i * w * 0.16, h, { colour = tint(pink, 0.13), thick = line }) end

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

  -- a bar: its label and text above, cells lit to its value; dragged sideways
  local function bar(id, x, y, ww, hh, c)
    local info = infoOf(id)
    local v = param.get(id)
    local least, most = info.min, info.max
    local held = grab and grab.id == id
    write(info.label, x, y, ww * 0.55, dot, held and white or c)
    write(param.text(id), x + ww * 0.45, y, ww * 0.55, dot, white, 1)
    local by = y + 5 * dot + g * 0.7
    local bh = max(4, hh - 5 * dot - g * 1.9)
    local n = max(10, min(32, floor(ww / (bh * 0.45))))
    local cw = ww / n
    local t = (v - least) / max(1e-6, most - least)
    local off = { colour = tint(c, 0.13), fill = true }
    local on, bright = { colour = tint(c, held and 1 or 0.85), fill = true }, { colour = tint(c, held and 1 or 0.85), fill = true, glow = g }
    for i = 0, n - 1 do
      local at, lit = (i + 0.5) / n, false
      if middle[id] then
        local zero = -least / (most - least)
        lit = (at >= zero and at <= t + 0.5 / n) or (at <= zero and at >= t - 0.5 / n)
      else lit = at <= t end
      draw.rect(x + i * cw, by, cw - max(1, dot), bh, not lit and off or i % 2 == 0 and bright or on)
    end
    draw.rect(x + max(0, min(1, t)) * (ww - 2 * dot), by - dot, 2 * dot, bh + 2 * dot, { colour = white, fill = true })
    if pressed and over(x, y, ww, hh) then
      if last.id == id and frame - last.at < 25 then
        param.set(id, info.default)
        last.at = -100
      else
        grab = { id = id, x = px, value = v, moved = false }
        last.id, last.at = id, frame
      end
    elseif held and down then
      if abs(px - grab.x) > 4 then grab.moved = true end
      if grab.moved then
        last.at = -100
        local to = max(least, min(most, grab.value + (px - grab.x) / ww * (most - least)))
        if to ~= v then param.set(id, to) end
      end
    end
  end
  local function choices(id, labels, x, y, ww, hh, c)
    local n, now = #labels, pick(id)
    local each = (ww + g) / n
    for i = 1, n do
      if button(labels[i], x + (i - 1) * each, y, each - g, hh, c, now == i - 1) then param.set(id, i - 1) end
    end
  end
  local function section(title, x, y, ww, hh, c)
    box(x, y, ww, hh, c, false)
    write(title, x + g * 1.5, y + g, ww - 3 * g, dot, tint(c, 0.9))
    return x + g * 1.5, y + g * 2 + 5 * dot, ww - 3 * g, hh - g * 3 - 5 * dot
  end

  -- the head: the name, struck in two colours, the models, SYNTH
  local top, headH = g, h * 0.105
  do
    local big = max(1, floor(min(headH / 7, w * 0.22 / 53)))
    local rows, wide = word("RESONATOR")
    local tear = flash > 0.15 and floor(flash * 4 * (math.sin(frame * 1.7) * 0.5 + 0.2)) * dot or 0
    local y = top + (headH - 5 * big) * 0.5
    draw.pixels(rows, g * 2 - dot - tear, y, big, { colour = tint(pink, 0.9), glow = light })
    draw.pixels(rows, g * 2 + dot + tear, y + dot * 0.5, big, { colour = tint(cyan, 0.8) })
    draw.pixels(rows, g * 2, y, big, { colour = white })
    local x = g * 4 + wide * big
    local each = (w - g - x) / 14
    for m = 0, 5 do
      if button(egg and effects[m] or models[m], x + m * each * 2, top, each * 2 - g, headH, modelColour[m], m == model) then param.set("model", m) end
    end
    if button(egg and "SYNTH ON" or "SYNTH", x + 12 * each, top, each * 2 - g, headH, neon[9], egg) then param.set("egg", egg and 0 or 1) end
  end

  -- the strings: one a voice, shaking with the sound, struck where POSITION says
  local stringY, stringH = top + headH + g * 1.5, h * 0.30
  do
    box(g, stringY, w - 2 * g, stringH, colour, false)
    local voices = pick("polyphony") + 1
    local position = param.get("position")
    local damping, bright = param.get("damping"), param.get("brightness")
    local x0, x1 = g * 4, w - g * 4
    local seg = max(16, floor((x1 - x0) / (dot * 3)))
    for s = 1, voices do
      local y = stringY + stringH * s / (voices + 1)
      local amp = stringH / (voices + 1) * 0.42 * min(1, swing * (1.2 - 0.6 * damping) + flash * 0.4)
      local pts, prevX, prevY = {}, x0, y
      for i = 1, seg do
        local u = i / seg
        local shape = math.sin(math.pi * u) * (1 + bright * 0.6 * math.sin(3 * math.pi * u))
        local yy = y + amp * shape * math.sin(phase * (1 + s * 0.13) + s)
        local xx = x0 + (x1 - x0) * u
        draw.line(prevX, prevY, xx, yy, { colour = tint(s % 2 == 0 and cyan or colour, 0.55 + 0.45 * swing), thick = dot * 1.5, glow = light * (0.4 + swing) })
        prevX, prevY = xx, yy
      end
      -- where it is struck
      local sx = x0 + (x1 - x0) * (0.05 + 0.9 * position)
      draw.rect(sx - dot * 2, y - dot * 6, dot * 4, dot * 12, { colour = tint(white, 0.4 + 0.6 * flash), fill = true, glow = flash > 0.2 and light or 0 })
    end
    -- the note, and whether the input or the exciter plays it
    local heard = meter.get("pitch")
    local note = heard > 1 and floor(heard + 0.5) or 60 + floor(param.get("frequency") * 60 + 0.5) - 30   -- the cell not yet heard from: as set
    local label = names[note % 12] .. tostring(note // 12 - 1)
    write(label, w - g * 4 - w * 0.12, stringY + g * 1.5, w * 0.12, dot * 3, tint(white, 0.9), 1)
    write(meter.get("patched") > 0.5 and "PLAYED BY THE INPUT" or "PLAYED BY ITS EXCITER", g * 4, stringY + g * 1.5, w * 0.4, dot, dim)
  end

  -- the module's five knobs
  local knobY, knobH = stringY + stringH + g * 1.5, h * 0.17
  do
    local ids = { "frequency", "structure", "brightness", "damping", "position" }
    local cs = { colour, neon[3], neon[4], neon[6], neon[8] }
    local each = (w - g) / #ids
    for i, id in ipairs(ids) do
      local x = g + (i - 1) * each
      box(x, knobY, each - g, knobH, cs[i], false)
      bar(id, x + g * 1.5, knobY + g * 1.2, each - 4 * g, knobH - g * 2.4, cs[i])
    end
  end

  -- what plays it, what goes in, what comes out
  local footY = knobY + knobH + g * 1.5
  local footH = h - g - footY
  local unit = (w - g) / 10
  do   -- PLAY
    local x, y, ww, hh = section("PLAY", g, footY, unit * 4 - g, footH, neon[9])
    local row = (hh - 2 * g) / 3
    -- STRIKE: held, it strums once
    local sw = ww * 0.3
    local on = down and over(x, y, sw, hh)
    box(x, y, sw, hh, neon[1], on or flash > 0.3, tint(neon[1], 0.12 + 0.3 * flash))
    write("STRIKE", x + g, y + hh * 0.5 - 2.5 * dot * 2, sw - 2 * g, dot * 2, white, 0, flash > 0.3 and light or 0)
    if on ~= striking then
      striking = on
      param.set("strike", on and 1 or 0)
    end
    local rx, rw = x + sw + g, ww - sw - g
    write("STRUM ON THE BEAT", rx, y, rw, dot, dim)
    choices("every", { "OFF", "BAR", "1/2", "1/4", "1/8", "1/16" }, rx, y + 5 * dot + g * 0.5, rw, row - 5 * dot - g, neon[9])
    write("VOICES", rx, y + row + g, rw, dot, dim)
    choices("polyphony", { "1", "2", "3", "4" }, rx, y + row + g + 5 * dot + g * 0.5, rw, row - 5 * dot - g, colour)
    local by = y + 2 * (row + g)
    local half = (rw - g) / 2
    if button("MIDI PITCH", rx, by, half, row, cyan, param.get("midi.pitch") > 0.5) then param.set("midi.pitch", param.get("midi.pitch") > 0.5 and 0 or 1) end
    if button("MIDI STRUM", rx + half + g, by, half, row, cyan, param.get("midi.strum") > 0.5) then param.set("midi.strum", param.get("midi.strum") > 0.5 and 0 or 1) end
  end
  local function level(m, x, y, ww)
    local t = max(0, min(1, 1 + math.log(max(meter.get(m), 1e-5), 10) / 3))   -- -60..0 dB
    local n = 20
    local cw = ww / n
    for k = 0, n - 1 do
      local lit = (k + 0.5) / n <= t
      draw.rect(x + k * cw, y, cw - max(1, dot), 5 * dot, { colour = tint(k > 17 and neon[1] or k > 13 and neon[3] or neon[4], lit and 0.95 or 0.13), fill = true })
    end
  end
  do   -- IN
    local x, y, ww, hh = section("IN", g + unit * 4, footY, unit * 3 - g, footH, cyan)
    local row = (hh - 2 * g) / 3
    choices("input", { "AUTO", "AUDIO", "EXCITER" }, x, y, ww, row, cyan)
    bar("gain", x, y + row + g, ww, row, cyan)
    level("in", x, y + 2 * (row + g) + row * 0.3, ww)
  end
  do   -- OUT
    local x, y, ww, hh = section("OUT", g + unit * 7, footY, unit * 3 - g, footH, pink)
    local row = (hh - 3 * g) / 4
    bar("stereo", x, y, ww, row, pink)
    bar("volume", x, y + row + g, ww, row, pink)
    bar("mix", x, y + 2 * (row + g), ww, row, pink)
    level("out", x, y + 3 * (row + g) + row * 0.3, ww)
  end

  local shade = { colour = "#00000040" }
  for y = 0, h, max(4, dot * 3) do draw.line(0, y, w, y, shade) end   -- an old tube's lines
end
