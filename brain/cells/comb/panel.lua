-- COMB's panel, drawn whole (no panel.json; see scripture/brain/cells.md, "Panels", and
-- scripture/brain/cells/comb.md): GLITCH's neon on a night sky, everything in square pixels.
--
-- From the top: the name, FWD and BACK, NOTE; the comb's teeth, as the plugin draws its response
-- (with the level compensation and GAIN, 20 Hz to 20 kHz, -16 to +16 dB), lit by what comes out;
-- the four values as bars. FREQ's bar runs on a log scale, as the ear hears it.

local floor, max, min, abs, log = math.floor, math.max, math.min, math.abs, math.log

local night, white, dim = "#070714", "#f4f0ff", "#8a86b8"
local pink, cyan, amber, green, violet = "#ff2bd6", "#21e6ff", "#ffe234", "#3dff6e", "#8a5bff"
local names = { [0] = "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }

local tints = {}
local function tint(hex, a)
  local of = tints[hex]
  if not of then of = {}; tints[hex] = of end
  local k = floor((a < 0 and 0 or a > 1 and 1 or a) * 63 + 0.5)
  local t = of[k]
  if not t then t = string.format("%s%02x", hex, floor(k * 255 / 63 + 0.5)); of[k] = t end
  return t
end

local font = {
  A = "0E111F1111", B = "1E111E111E", C = "0F1010100F", D = "1E1111111E", E = "1F101E101F", F = "1F101E1010", G = "0F1013110F",
  H = "11111F1111", I = "0E0404040E", J = "070202120C", K = "11121C1211", L = "101010101F", M = "111B151111", N = "1119151311",
  O = "0E1111110E", P = "1E111E1010", Q = "0E1115120D", R = "1E111E1211", S = "0F100E011E", T = "1F04040404", U = "111111110E",
  V = "1111110A04", W = "1111151B11", X = "110A040A11", Y = "110A040404", Z = "1F0204081F",
  ["0"] = "0E1315190E", ["1"] = "040C04040E", ["2"] = "1E010E101F", ["3"] = "1E010E011E", ["4"] = "11111F0101", ["5"] = "1F101E011E",
  ["6"] = "0E101E110E", ["7"] = "1F01020408", ["8"] = "0E110E110E", ["9"] = "0E110F010E",
  ["-"] = "00000E0000", ["+"] = "00040E0400", ["/"] = "0102040810", ["."] = "0000000004", ["%"] = "1902041013", ["#"] = "0A1F0A1F0A",
}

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

local function write(text, x, y, w, dot, colour, align, glow)
  if text == "" then return end
  local rows, wide = word(text)
  if wide * dot > w then dot = w / wide end
  if dot >= 2 then dot = floor(dot) end
  draw.pixels(rows, floor(x + (w - wide * dot) * ((align or -1) + 1) * 0.5), floor(y), dot, { colour = colour, glow = glow or 0 })
end

local grab = nil
local last = { id = "", at = -100 }
local frame = 0
local glowing = 0
local infos = {}
local function infoOf(id)
  if not infos[id] then infos[id] = param.info(id) end
  return infos[id]
end

-- FREQ as the bar has it: 0..1 over 20 Hz to 20 kHz on a log scale
local function toUnit(hz) return log(max(hz, 20) / 20) / log(1000) end
local function fromUnit(t) return 20 * 1000 ^ max(0, min(1, t)) end

-- the response in dB at f, as the plugin's display has it (CombFilterDSP.hpp, responseDb)
local function response(freq, fb, mode, gainDb, f, sr)
  local delay = max(1, min(sr / 20 + 2, sr / freq))
  local th = 2 * math.pi * f / sr * delay
  local m
  if mode == 0 then m = 1 + 2 * fb * math.cos(th) + fb * fb else m = 1 / (1 - 2 * fb * math.cos(th) + fb * fb) end
  local norm = mode == 0 and 1 / (1 + fb) or (1 - fb)
  return 10 * log(max(m, 1e-10), 10) + 20 * log(max(10 ^ (gainDb / 20) * norm, 1e-5), 10)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  frame = frame + 1
  local px, py, down, pressed = draw.pointer()
  local function over(x, y, ww, hh) return px ~= nil and px >= x and px < x + ww and py >= y and py < y + hh end
  if not down then grab = nil end

  local freq, fb, gainDb = param.get("freq"), param.get("feedback"), param.get("gain")
  local mode, note = floor(param.get("mode") + 0.5), param.get("note") > 0.5
  if note then freq = 440 * 2 ^ (floor(12 * log(max(freq, 1) / 440, 2) + 0.5) / 12) end
  local loud = min(1, meter.get("out") * 1.6)
  glowing = max(loud, glowing * 0.9)
  local colour = mode == 0 and cyan or pink

  local g = max(3, min(w * 0.006, h * 0.014))
  local dot = max(2, min(floor(h / 190), floor(w / 420)))   -- never one: letters five pixels high cannot be read
  local line = max(1, dot * 0.75)
  local light = g * 1.6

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
  local function bar(id, x, y, ww, hh, c)
    local info = infoOf(id)
    local v = param.get(id)
    local least, most = info.min, info.max
    local logged = id == "freq"
    local held = grab and grab.id == id
    write(info.label, x, y, ww * 0.5, dot, held and white or c)
    write(param.text(id), x + ww * 0.5, y, ww * 0.5, dot, white, 1)
    local by = y + 5 * dot + g * 0.7
    local bh = max(4, hh - 5 * dot - g * 1.9)
    local n = max(10, min(40, floor(ww / (bh * 0.45))))
    local cw = ww / n
    local t = logged and toUnit(v) or (v - least) / max(1e-6, most - least)
    local zero = id == "gain" and 0.5 or nil
    for i = 0, n - 1 do
      local at = (i + 0.5) / n
      local lit
      if zero then lit = (at >= zero and at <= t + 0.5 / n) or (at <= zero and at >= t - 0.5 / n) else lit = at <= t end
      draw.rect(x + i * cw, by, cw - max(1, dot), bh, { colour = tint(c, lit and (held and 1 or 0.85) or 0.13), fill = true, glow = lit and i % 2 == 0 and g or 0 })
    end
    draw.rect(x + max(0, min(1, t)) * (ww - 2 * dot), by - dot, 2 * dot, bh + 2 * dot, { colour = white, fill = true })
    if pressed and over(x, y, ww, hh) then
      if last.id == id and frame - last.at < 25 then
        param.set(id, info.default)
        last.at = -100
      else
        grab = { id = id, x = px, value = t, moved = false }
        last.id, last.at = id, frame
      end
    elseif held and down then
      if abs(px - grab.x) > 4 then grab.moved = true end
      if grab.moved then
        last.at = -100
        local u = max(0, min(1, grab.value + (px - grab.x) / ww))
        local to = logged and floor(fromUnit(u) + 0.5) or least + u * (most - least)
        if to ~= v then param.set(id, to) end
      end
    end
  end

  -- the head
  local top, headH = g, h * 0.105
  do
    local big = max(1, floor(min(headH / 7, w * 0.16 / 23)))
    local rows, wide = word("COMB")
    local tear = glowing > 0.5 and floor((glowing - 0.5) * 6 * math.sin(frame * 2.1)) * dot or 0
    local y = top + (headH - 5 * big) * 0.5
    draw.pixels(rows, g * 2 - dot - tear, y, big, { colour = tint(pink, 0.9), glow = light })
    draw.pixels(rows, g * 2 + dot + tear, y + dot * 0.5, big, { colour = tint(cyan, 0.8) })
    draw.pixels(rows, g * 2, y, big, { colour = white })
    local x = g * 4 + wide * big
    local each = (w - g - x) / 10
    if button("FWD  ADD ONCE", x, top, each * 3 - g, headH, cyan, mode == 0) then param.set("mode", 0) end
    if button("BACK  RING", x + each * 3, top, each * 3 - g, headH, pink, mode == 1) then param.set("mode", 1) end
    if button(note and "ON THE NOTE" or "ANY PITCH", x + each * 6, top, each * 2.2 - g, headH, green, note) then param.set("note", note and 0 or 1) end
    local n = floor(12 * log(max(freq, 1) / 440, 2) + 69.5)
    write(names[n % 12] .. tostring(n // 12 - 1), x + each * 8.2, top + (headH - 15 * dot) * 0.5, each * 1.8 - g, dot * 3, tint(white, 0.9), 0)
  end

  -- the teeth
  local plotY, plotH = top + headH + g * 1.5, h * 0.52
  do
    box(g, plotY, w - 2 * g, plotH, colour, false)
    local x0, y0, pw, ph = g * 8, plotY + g * 2, w - g * 10, plotH - g * 4 - 5 * dot
    local function yOf(db) return y0 + ph * (1 - (max(-16, min(16, db)) + 16) / 32) end
    -- the grid: octaves of 20 Hz and the dB lines
    for k, hz in ipairs({ 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 }) do
      local x = x0 + pw * toUnit(hz)
      draw.line(x, y0, x, y0 + ph, { colour = tint(violet, 0.18), thick = line })
      write(hz >= 1000 and (floor(hz / 1000) .. "K") or tostring(hz), x - g * 3, y0 + ph + dot, g * 6, dot, dim, 0)
    end
    for _, db in ipairs({ -12, -6, 0, 6, 12 }) do
      draw.line(x0, yOf(db), x0 + pw, yOf(db), { colour = tint(db == 0 and white or violet, db == 0 and 0.3 or 0.15), thick = line })
      write((db > 0 and "+" or "") .. db, g * 2, yOf(db) - 2.5 * dot, g * 5, dot, dim, 1)
    end
    local zy = yOf(0)
    local cols = max(32, min(320, floor(pw / (dot * 2))))
    local cw = pw / cols
    for i = 0, cols - 1 do
      local hi, lo = -1000, 1000
      for j = 0, 4 do
        local d = response(freq, fb, mode, gainDb, fromUnit((i + j / 4) / cols), 48000)
        hi, lo = max(hi, d), min(lo, d)
      end
      local x = x0 + i * cw
      local yt, yb = yOf(hi), yOf(lo)
      if yt < zy then draw.rect(x, yt, cw - max(1, dot * 0.5), zy - yt, { colour = tint(colour, 0.10 + 0.25 * glowing), fill = true }) end
      draw.rect(x, yt - dot, cw - max(1, dot * 0.5), max(dot * 2, yb - yt + dot * 2), { colour = tint(i % 2 == 0 and colour or white, 0.85), fill = true, glow = glowing > 0.05 and g * glowing * 2 or 0 })
    end
    local fx = x0 + pw * toUnit(freq)
    for y = y0, y0 + ph, dot * 4 do draw.rect(fx - dot * 0.5, y, dot, dot * 2, { colour = tint(amber, 0.9), fill = true }) end
  end

  -- the values
  local footY = plotY + plotH + g * 1.5
  local footH = h - g - footY
  do
    local ids = { "freq", "feedback", "gain", "mix" }
    local cs = { amber, colour, green, violet }
    local each = (w - g) / 4
    for i, id in ipairs(ids) do
      local x = g + (i - 1) * each
      box(x, footY, each - g, footH, cs[i], false)
      local inner = footH - g * 2.4
      bar(id, x + g * 1.5, footY + g * 1.2, each - 4 * g, inner * (id == "mix" and 0.62 or 1), cs[i])
      if id == "mix" then
        for k, m in ipairs({ "in", "out" }) do
          local yy = footY + g * 1.2 + inner * 0.66 + (k - 1) * (inner * 0.17)
          local t = max(0, min(1, 1 + log(max(meter.get(m), 1e-5), 10) / 3))
          write(m, x + g * 1.5, yy, (each - 4 * g) * 0.14, dot, violet)
          local n, ww = 20, (each - 4 * g) * 0.82
          for q = 0, n - 1 do
            draw.rect(x + g * 1.5 + (each - 4 * g) * 0.18 + q * ww / n, yy, ww / n - max(1, dot), 5 * dot,
              { colour = tint(q > 17 and "#ff2e55" or q > 13 and amber or green, (q + 0.5) / n <= t and 0.95 or 0.13), fill = true })
          end
        end
      end
    end
  end

  local shade = { colour = "#00000040" }
  for y = 0, h, max(4, dot * 3) do draw.line(0, y, w, y, shade) end
end
