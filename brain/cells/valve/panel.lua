-- The VALVE's panel, drawn whole with the neon kit (cells/runtime/neon.lua): the presets, then the sound's way from the left to the
-- right on one page, what moves it on the second, its supply and heaters on the third, then the sockets with whatever
-- is plugged into each, on the last how it is played. See scripture/brain/cells/valve.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 14, 154, 1612, 452      -- the open page's room
local open, picking, heat, shot = "sound", 0, 0, 0
local warm = { orange, red, yellow, pink }
local hueOf = { green, orange, cyan, red, violet, yellow, pink }   -- the pages'
local ember = 1   -- how hot the cathodes are

ranges.cutoff = { 16, 20000, "log" }
ranges["lfo1.rate"], ranges["lfo2.rate"] = { 0.002, 5000, "log" }, { 0.002, 5000, "log" }
for e = 1, 3 do
  for _, t in ipairs({ "a", "d", "r" }) do ranges["env" .. e .. "." .. t] = { t == "a" and 0.001 or 0.002, 20, "log" } end
end
ranges.glide = { 0, 3, 3 }

function nameOf(id) local info = infoOf(id) return info.group .. " " .. info.label end

local function group(name, x, y, w, h, c)
  box(x, y, w, h, c, false)
  rect(x, y, w, 26, { colour = tint(c, 0.22), fill = true })
  write(name, x + 10, y + 14, w - 20, 2.5, c, -1, 4)
end
-- a bulb of square pixels, its heater as bright as `glow`
local bulb = {
  "   ####   ",
  "  #    #  ",
  " #      # ",
  " # #### # ",
  " # #--# # ",
  " # #--# # ",
  " # #--# # ",
  " # #### # ",
  " #  ||  # ",
  " ######## ",
  "  # ## #  ",
}
local function tube(x, y, p, c, glow, letter)
  if letter == "T" or letter == "P" or letter == "G" then
    for j, row in ipairs(bulb) do
      for i = 1, 10 do
        local k = row:sub(i, i)
        if k ~= " " then
          local hot = k == "-" or k == "|"
          local glow = hot and letter ~= "G" and glow * ember or glow
          rect(x + (i - 1) * p, y + (j - 1) * p, p - 0.5, p - 0.5, { colour = hot and tint(letter == "G" and violet or orange, 0.25 + 0.75 * glow) or tint(c, k == "#" and 0.75 or 0.4), fill = true, glow = hot and 9 * glow or 0 })
        end
      end
    end
  elseif letter == "D" then   -- four in a ring
    for i = 0, 3 do
      local a = rad(45 + 90 * i)
      local bx, by = x + 5 * p + cos(a) * 3.2 * p, y + 5 * p + sin(a) * 3.2 * p
      rect(bx - p, by - p, 2 * p, 2 * p, { colour = tint(c, 0.9), fill = true, glow = 4 })
    end
    rect(x + 1.7 * p, y + 1.7 * p, 6.6 * p, 6.6 * p, { colour = tint(c, 0.5), thick = 2 })
  elseif letter == "X" then   -- two windings
    for i = 0, 3 do rect(x + p, y + (1 + 2 * i) * p, 3 * p, 1.4 * p, { colour = tint(c, 0.8), fill = true }) rect(x + 6 * p, y + (1 + 2 * i) * p, 3 * p, 1.4 * p, { colour = tint(c, 0.8), fill = true }) end
    rect(x + 4.7 * p, y, p * 0.6, 9 * p, { colour = white, fill = true })
  else                        -- a chip
    rect(x + 2 * p, y + p, 6 * p, 9 * p, { colour = tint(c, 0.35), fill = true })
    rect(x + 2 * p, y + p, 6 * p, 9 * p, { colour = tint(c, 0.9), thick = 2 })
    for i = 0, 3 do for side = 0, 1 do rect(x + (side == 0 and 0.6 or 8) * p, y + (2 + 2 * i) * p, 1.3 * p, p, { colour = tint(white, 0.7), fill = true }) end end
  end
end
local function kindOf(n) return param.text("shelf" .. n):sub(1, 1) end
local function fitted(socket) return kindOf(pick("tube" .. socket)) end

local pages = {}

function pages.sound()
  local x, y, h = BX, BY, BH
  for o, c in ipairs({ pink, cyan }) do
    local top = y + (o - 1) * (h / 2 + 3)
    group("OSC " .. o .. "  " .. param.text("tube" .. o), x, top, 500, h / 2 - 3, c)
    dials({ "osc" .. o .. ".oct", "osc" .. o .. ".semi", "osc" .. o .. ".fine", "osc" .. o .. ".wave", "osc" .. o .. ".width" }, x + 6, top + 36, 488, h / 2 - 46, c)
  end
  x = x + 508
  group("SUB, UNDER OSC 1", x, y, 236, h / 2 - 3, green)
  choice("sub.oct", x + 10, y + 36, 216, 70, green, { "-1 OCT", "-2 OCT" })
  choice("sub.shape", x + 10, y + 122, 216, 70, green, { "TRIANGLE", "SINE" })
  group("RING  " .. param.text("tube5"), x, y + h / 2 + 3, 236, h / 2 - 3, violet)
  dials({ "ring.drive", "ring.depth" }, x + 6, y + h / 2 + 40, 224, h / 2 - 50, violet)
  x = x + 244
  group("MIXER  " .. param.text("tube9"), x, y, 380, h, yellow)
  for i, m in ipairs({ { "osc1", pink }, { "osc2", cyan }, { "sub", green }, { "ring", violet }, { "noise", white } }) do
    fader("mix." .. m[1], x + 8 + (i - 1) * 73, y + 34, 70, h - 134, m[2])
  end
  bar("colour", x + 14, y + h - 84, 352, 74, white, "NOISE: DARK < > WHITE")
  x = x + 388
  group("FILTER  " .. param.text("tube6"), x, y, 312, h, orange)
  dial("cutoff", x + 10, y + 34, 180, 214, orange)
  dial("reso", x + 192, y + 34, 112, 106, red)
  dial("drive", x + 192, y + 142, 112, 106, red)
  dials({ "f.env1", "key" }, x + 10, y + 256, 292, 116, orange)
  choice("slope", x + 10, y + h - 72, 292, 62, orange, { "12 DB", "24 DB" })
  x = x + 320
  group("VCA  " .. param.text("tube8"), x, y, BX + BW - x, h, red)
  dial("vca.drive", x + 6, y + 34, 140, 130, red)
  dial("open", x + 6, y + 172, 140, 130, red)
  tube(x + 24, y + 316, 10, red, heat, fitted(8))
end

-- what bends the oscillators: each other, and a folder of tubes; the picture is a sketch of the wave
function pages.warp()
  local h = (BH - 6) / 2
  for o, c in ipairs({ pink, cyan }) do
    local x, y, id, other = BX, BY + (o - 1) * (h + 6), "osc" .. o .. ".", 3 - o
    group("OSC " .. o, x, y, BW, h, c)
    choice(id .. "shape", x + 12, y + 34, 400, 70, c, { "SAW", "TRIANGLE" })
    choice(id .. "by", x + 12, y + 128, 400, 70, orange, { "LFO 1", "LFO 2", "ENV 1", "ENV 2", "ENV 3" }, 0, "WHAT MOVES FOLD AND FM")
    dial(id .. "fold", x + 424, y + 34, 150, h - 44, c, "FOLD")
    dial(id .. "fold.move", x + 578, y + 34, 130, h - 44, orange, "MOVED")
    dial(id .. "fm", x + 716, y + 34, 150, h - 44, violet, "FM BY OSC " .. other)
    dial(id .. "fm.move", x + 870, y + 34, 130, h - 44, orange, "MOVED")
    dial(id .. "cross", x + 1008, y + 34, 170, h - 44, red, "CROSS BY OSC " .. other)
    local sx, sy, sw, sh = x + 1192, y + 36, BW - 1206, h - 48
    rect(sx, sy, sw, sh, { colour = tint(c, 0.08), fill = true })
    line(sx, sy + sh / 2, sx + sw, sy + sh / 2, tint(c, 0.3), 1)
    local fold, wave, wide, tri = param.at(id .. "fold"), param.at(id .. "wave"), param.at(id .. "width"), pick(id .. "shape") == 1
    local points = {}
    for i = 0, 120 do
      local t = i / 60 % 1
      local w = 2 * t - 1
      if tri then w = 2 * abs(w) - 1 end
      w = w + wave * ((t > 1 - wide and 0.9 or -0.9) - w)
      if fold > 0 then w = w + min(1, 8 * fold) * (sin(3.14159 * w * (0.5 + 2.2 * fold)) - w) end
      points[#points + 1], points[#points + 2] = sx + sw * i / 120, sy + sh / 2 - w * sh * 0.42
    end
    path(points, c, 3, 6)
  end
end

local rows = { { "lfo1", "LFO 1", cyan }, { "lfo2", "LFO 2", blue }, { "env1", "ENV 1", green }, { "env2", "ENV 2", yellow }, { "env3", "ENV 3", orange }, { "noise", "NOISE", white }, { "osc1", "OSC 1", pink }, { "osc2", "OSC 2", violet } }
function pages.motion()
  local x, y, h = BX, BY, BH
  group("WHAT MOVES", x, y, 720, h, blue)
  for k, t in ipairs({ { "p.", "PITCH" }, { "f.", "FILTER" }, { "v.", "VOLUME" } }) do
    local cx = x + 90 + (k - 1) * 208
    write(t[2], cx, y + 40, 196, 3, white, 0)
    for i, r in ipairs(rows) do
      if k == 2 or i < 7 then bar(t[1] .. r[1], cx, y + 52 + (i - 1) * 49, 196, 45, r[3], "") end
    end
  end
  for i, r in ipairs(rows) do write(r[2], x + 8, y + 81 + (i - 1) * 49, 78, 2.5, r[3], -1) end
  choice("p.to", x + 90, y + h - 48, 196, 44, blue, { "BOTH", "OSC 1", "OSC 2" })
  x = x + 728
  for n, c in ipairs({ cyan, blue }) do
    local top, id = y + (n - 1) * (h / 2 + 3), "lfo" .. n
    group("LFO " .. n, x, top, 434, h / 2 - 3, c)
    bar(id .. ".rate", x + 12, top + 34, 196, 66, c)
    bar(id .. ".env3", x + 214, top + 34, 134, 66, orange, "ENV 3")
    local glow = meter.get(id)
    rect(x + 356, top + 46, 64, 50, { colour = tint(c, 0.12 + 0.88 * glow), fill = true, glow = 10 * glow })
    choice(id .. ".shape", x + 12, top + 106, 410, 52, c, { "SINE", "TRI", "SAW", "SQUARE", "S&H" })
    switch(id .. ".key", "FOLLOWS THE KEY", x + 12, top + 166, 202, 50, c, "NO", "YES")
    switch(id .. ".reset", "A KEY STARTS IT", x + 220, top + 166, 202, 50, c, "NO", "YES")
  end
  x = x + 442
  choice("env3.by", x, y + h - 98, BX + BW - x, 44, orange, { "KEY", "LFO 1", "LFO 2", "CLOCK" }, 0, "ENV 3 IS STARTED BY")
  local ticks = pick("env3.by") == 3
  choice("env3.every", x, y + h - 44, BX + BW - x, 44, ticks and orange or dim, { "1/32", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BAR", "4 BAR" }, 0, "")
  for n, c in ipairs({ green, yellow, orange }) do
    local eh = (h - 120) / 3
    local top, id = y + (n - 1) * (eh + 4), "env" .. n .. "."
    write("ENV " .. n, x + 8, top + 12, 200, 2.5, c, -1)
    envelope({ { time = id .. "a", full = true }, { time = id .. "d", level = id .. "s" }, { time = id .. "r" } }, 2, x, top + 24, BX + BW - x, eh - 24, c)
    for k, t in ipairs({ "a", "d", "s", "r" }) do write(t:upper() .. " " .. param.text(id .. t), x + 92 + (k - 1) * 86, top + 12, 84, 2, tint(white, 0.8), 0) end
    local e = meter.get("env" .. n)
    rect(x + 4, top + 24 + (eh - 24) * (1 - e), 6, (eh - 24) * e, { colour = c, fill = true, glow = 6 })
  end
end

-- the mains part: a rail with its volts as they stand, what gives way, what moves it
function pages.power()
  local x, y, h = BX, BY, BH
  local volts = meter.get("volts") * 250
  group("SUPPLY OF THE PLATES", x, y, 560, h, red)
  dial("supply", x + 10, y + 34, 220, 250, red)
  local low = volts < 60 and red or volts > 180 and yellow or green
  write(string.format("%d V", floor(volts + 0.5)), x + 246, y + 62, 300, 9, low, -1, 8)
  write("AS IT STANDS NOW, AT ITS LOWEST", x + 246, y + 98, 300, 2, tint(white, 0.7), -1)
  for i = 0, 22 do   -- 20 to 250 V
    local on = volts >= 20 + i * 10
    local c = i < 4 and red or i < 16 and green or yellow
    rect(x + 246 + i * 13, y + 116, 10, 60, { colour = tint(c, on and 0.95 or 0.13), fill = true, glow = on and 5 or 0 })
  end
  rect(x + 246 + 13 * 13, y + 180, 10, 5, { colour = white, fill = true })
  write("150: AS DRAWN", x + 246, y + 200, 300, 2, tint(white, 0.7), -1)
  dials({ "current", "sag", "hum" }, x + 240, y + 216, 312, 130, orange)
  choice("power.to", x + 12, y + h - 92, 536, 80, red, { "ALL", "FILTER", "VCA", "OSC+RING" }, 0, "WHOSE POWER THIS IS")
  x = x + 568
  group("WHAT MOVES THE SUPPLY", x, y, 520, h, violet)
  for i, r in ipairs({ rows[3], rows[4], rows[5], rows[1], rows[2], rows[6], rows[7] }) do
    write(r[2], x + 10, y + 62 + (i - 1) * 59, 90, 3, r[3], -1)
    bar("s." .. r[1], x + 104, y + 34 + (i - 1) * 59, 404, 54, r[3], "")
  end
  x = x + 528
  group("CATHODES", x, y, BX + BW - x, h, orange)
  dial("heater", x + 10, y + 34, 200, 220, orange)
  tube(x + 270, y + 50, 16, orange, 1, "T")
  write("HEAT", x + 14, y + 272, 90, 3, orange, -1)
  local hot = max(0, min(1, (ember - 0.7) / 0.3))
  rect(x + 104, y + 262, BX + BW - x - 118, 20, { colour = tint(orange, 0.14), fill = true })
  rect(x + 104, y + 262, (BX + BW - x - 118) * hot, 20, { colour = tint(orange, 0.4 + 0.6 * hot), fill = true, glow = 8 * hot })
  write("THEY TAKE SECONDS TO WARM AND TO COOL", x + 14, y + 304, BX + BW - x - 24, 2, tint(white, 0.8), -1)
  write("UNDER 4 V THEY RUN OUT OF ELECTRONS", x + 14, y + 326, BX + BW - x - 24, 2, tint(white, 0.8), -1)
  local over = 0
  for s = 1, 8 do if param.text("warning" .. s):find("OVER ITS", 1, true) then over = over + 1 end end
  box(x + 12, y + h - 92, BX + BW - x - 24, 80, over > 0 and red or green, over > 0)
  write(over > 0 and "TOO MUCH FOR " .. over .. (over == 1 and " SOCKET" or " SOCKETS") or "NO TUBE HAS TOO MUCH", x + 20, y + h - 62, BX + BW - x - 40, 3, over > 0 and white or green, 0, over > 0 and 6 or 0)
  write(over > 0 and "THE TUBES PAGE SAYS WHICH" or "ALL PLATES WITHIN THEIR VOLTS AND WATTS", x + 20, y + h - 32, BX + BW - x - 40, 2, tint(white, 0.8), 0)
end

-- which letters go into which socket, as Bench.hpp's fits() has it
local takes = { "TPG", "TPG", "TP", "TPO", "TPDM", "TP", "TP", "TP", "O", "O", "X" }
local hues = { pink, cyan, green, violet, violet, orange, red, red, yellow, yellow, violet }
local kinds = { T = "TRIODE", P = "PENTODE", G = "GAS", O = "OP-AMP", D = "DIODES", M = "MULTIPLIER", X = "TRANSFORMER" }
local function picker()
  local c = hues[picking]
  group("WHAT GOES INTO " .. infoOf("tube" .. picking).label .. "? NEW ONES: FILES IN THE FOLDER TUBES", BX, BY, BW, BH, c)
  if button("X", BX + BW - 116, BY + 32, 104, 40, c) then picking = 0 return end
  local n, cw, ch = 0, 292, 74
  for i = 0, 47 do
    local own = param.text("shelf" .. i)
    local kind, name = own:sub(1, 1), own:sub(2)
    local bad = kind == "!"
    if own ~= "-" and (bad or takes[picking]:find(kind, 1, true)) then
      local x, y = BX + 12 + n % 5 * cw, BY + 36 + n // 5 * (ch + 6)
      n = n + 1
      if y + ch < BY + BH then
        local lit = pick("tube" .. picking) == i
        if shot > 3 and not bad and tap(x, y, cw - 8, ch) then param.set("tube" .. picking, i) touched = "tube" .. picking picking = 0 return end
        box(x, y, cw - 8, ch, bad and red or c, lit)
        tube(x + 8, y + 8, 5, bad and red or c, lit and 1 or 0.4, kind)
        write(name, x + 72, y + 28, cw - 88, 4, tint(white, bad and 0.4 or 1), -1)
        write(bad and "ITS FILE IS NOT RIGHT" or kinds[kind] or "", x + 72, y + 54, cw - 88, 2, tint(c, 1), -1)
      end
    end
  end
  shot = shot + 1
end
function pages.tubes()
  if picking > 0 then return picker() end
  local cw, ch = BW / 6, 222
  local glows = { heat, heat, 0.6, 0.6, 0.6, heat, 0.6, heat, 0, 0, 0 }
  for s = 1, 11 do
    local x, y, c = BX + (s - 1) % 6 * cw, BY + (s - 1) // 6 * (ch + 8), hues[s]
    local warning = param.text("warning" .. s)
    if tap(x, y, cw - 8, ch) then picking, shot = s, 0 end
    group(infoOf("tube" .. s).label, x, y, cw - 8, ch, c)
    tube(x + 12, y + 40, 9, c, 0.35 + 0.65 * glows[s], fitted(s))
    write(param.text("tube" .. s), x + 112, y + 62, cw - 128, 4, white, -1, 5)
    write(kinds[fitted(s)] or "", x + 112, y + 92, cw - 128, 2, tint(c, 1), -1)
    write(param.text("parts" .. s), x + 12, y + 168, cw - 32, 2, tint(white, 0.85), -1)
    if warning ~= "-" then write(warning, x + 12, y + 194, cw - 32, 2, warning:find("FLOAT") and yellow or red, -1, 5) end
  end
  local x, y = BX + 5 * cw, BY + ch + 8
  group("ALL OF THEM", x, y, cw, ch, orange)
  choice("parts", x + 8, y + 32, cw - 16, 58, orange, { "AS DRAWN", "MATCHED" }, 0, "THE PARTS AROUND A TUBE")
  bar("age", x + 10, y + 100, cw - 20, 60, orange, "AGE")
  write(string.format("%d BULBS, %d W OF HEAT", floor(meter.get("bulbs") + 0.5), floor(meter.get("watts") + 0.5)), x + 10, y + 188, cw - 20, 2.5, yellow, -1)
end

function pages.play()
  local x, y = BX, BY
  group("KEYS", x, y, 620, 200, pink)
  choice("mode", x + 12, y + 36, 290, 70, pink, { "TWO NOTES", "ONE NOTE" })
  choice("retrig", x + 316, y + 36, 290, 70, pink, { "EVERY KEY", "FIRST KEY" })
  write("TWO KEYS: THE LOWER HAS OSC 1 AND THE SUB, THE HIGHER OSC 2", x + 12, y + 130, 596, 2, tint(white, 0.8), -1)
  write("ONE KEY HAS BOTH. THEY SHARE THE FILTER, THE VCA AND THE ENVELOPES", x + 12, y + 156, 596, 2, tint(white, 0.8), -1)
  group("HOW IT ANSWERS", x + 628, y, 640, 200, cyan)
  dials({ "glide", "bend", "wheel", "tune" }, x + 636, y + 40, 624, 150, cyan)
  group("TOUCH", x + 1276, y, BW - 1276, 200, green)
  dials({ "vel.filter", "vel.vol" }, x + 1284, y + 40, BW - 1292, 150, green)
  write("MIDI CHANNEL", x + 12, y + 222, 200, 2, tint(blue, 1), -1)
  strip("channel", x + 180, y + 208, 300, 40, blue)
  write("NOTES SENT TO POLY IN THE MIDI HUB PLAY IT, AND SO DO THESE KEYS", x + 510, y + 228, 900, 2, tint(dim, 1), -1)
  keyboard(BX + 4, BY + 258, BW - 8, BH - 262)
end

-- ---- the presets (presets.lua, in front of this, and the user's own), and the two sounds MORPH goes between: A, the
-- one that is played and turned, and B, its values again under "b."

local kindsOf, kindHues = { "BASS", "LEAD", "KEYS", "PAD", "MOTION", "WARP", "STARVED", "RING", "TUBES" }, { orange, pink, yellow, violet, red, cyan, blue, green, "#8c94c8" }
local chosen = {}                    -- by side: the preset it was last set to, false for INIT, nil for not known
local side = "A"                     -- whose turn it is to be set
local own, ownNames, ownVersion = {}, {}, -1
local shelfOpen, leaf = "factory", 0
local naming, sure, said, saidAt = nil, -1000, "", -1000
for _, p in ipairs(presets) do
  p.values, p.shows = {}, {}
  for show, id, v in p[5]:gmatch("(!?)([%w%.]+)=(%S+)") do
    p.values[id] = tonumber(v)
    if show == "!" then p.shows[#p.shows + 1] = id end
  end
end
local sound                          -- the ids of a sound's values: those B has too
local function sounds()
  if not sound then
    sound = {}
    for _, id in ipairs(param.list()) do if id:sub(1, 2) == "b." then sound[#sound + 1] = id:sub(3) end end
  end
  return sound
end
local function of(which, id) return which == "B" and "b." .. id or id end
local function hasB() return param.get("morph.b") > 0.5 end
local function valueIn(p, id)
  local info = infoOf(id)
  return max(info.min, min(info.max, p and p.values[id] or info.default))
end
local function load(p, which)   -- p nil: every value its default
  for _, id in ipairs(sounds()) do
    local v, to = valueIn(p, id), of(which, id)
    if param.get(to) ~= v then param.set(to, v) end
  end
  if which == "B" then param.set("morph.b", 1) end
  chosen[which] = p or false
end
local function same(a, b) return abs(a - b) <= 1e-4 + 1e-3 * abs(b) end
local function apart(p, which, enough)   -- how many values are not as it has them
  local n = 0
  for _, id in ipairs(sounds()) do
    if not same(param.get(of(which, id)), valueIn(p, id)) then n = n + 1 if n >= enough then break end end
  end
  return n
end
local function recognise(which)   -- after a start: the one it is nearest to, if near at all
  local least = apart(nil, which, 5)
  if least < 5 then chosen[which] = false end
  for _, list in ipairs({ presets, own }) do
    for _, p in ipairs(list) do
      if least == 0 then return end
      local n = apart(p, which, least)
      if n < least then least, chosen[which] = n, p end
    end
  end
end
local function refresh()   -- the user's own, when they have changed (another VALVE may have saved one)
  if mine.version() == ownVersion then return end
  ownVersion, own, ownNames = mine.version(), {}, {}
  for i, m in ipairs(mine.list()) do
    local n = 0
    for _ in pairs(m.values) do n = n + 1 end
    own[i] = { m.name, "MINE", "YOUR OWN, WITH " .. n .. " VALUES TURNED", "AS YOU LIKE", mine = true, values = m.values, shows = { "cutoff", "reso", "drive" } }
    ownNames[m.name] = own[i]
  end
  for _, which in ipairs({ "A", "B" }) do   -- the same names, in the new list
    if chosen[which] and chosen[which].mine then chosen[which] = ownNames[chosen[which][1]] end
  end
end
local function hueFor(p) for k, kind in ipairs(kindsOf) do if p and p[2] == kind then return kindHues[k] end end return p and white or green end
local function nameFor(which)
  if which == "B" and not hasB() then return "EMPTY" end
  return chosen[which] and chosen[which][1] or chosen[which] == false and "INIT" or "YOUR SOUND"
end
-- a value as it is heard, where MORPH stands: as the cell mixes it (ValveCell::morph)
local function heard(id)
  local a, t = param.get(id), param.get("morph")
  if not hasB() or t <= 0 then return a end
  local b, info = param.get("b." .. id), infoOf(id)
  if (id:find("^tube") or id == "parts") and param.get("morph.tubes") < 0.5 then return a end
  if info.kind == "option" or id:find("^tube") or id:find("%.oct$") or id:find("%.semi$") then return t > 0.5 and b or a end
  if info.min > 0 and info.max >= 100 * info.min then return a * (b / a) ^ t end
  return a + (b - a) * t
end
local function keep(name)
  local values = {}
  for _, id in ipairs(sounds()) do
    local v = heard(id)
    if not same(v, infoOf(id).default) then values[id] = v end
  end
  if not mine.save(name, values) then said, saidAt = "IT COULD NOT BE SAVED", frame return end
  refresh()
  if not hasB() or param.get("morph") <= 0 then chosen.A = ownNames[name] end
  said, saidAt, shelfOpen = name .. " IS SAVED", frame, "mine"
end
local function exchange()   -- A and B change places, and MORPH turns round: it sounds as before
  for _, id in ipairs(sounds()) do
    local a, b = param.get(id), param.get("b." .. id)
    if a ~= b then param.set(id, b) param.set("b." .. id, a) end
  end
  param.set("morph", 1 - param.get("morph"))
  chosen.A, chosen.B = chosen.B, chosen.A
end

local looked, off, offFor, offAt = false, 0, nil, -1000
local function cell(p, x, y, w, h)
  local c, a, b = hueFor(p), p == chosen.A, p == chosen.B and hasB()
  if tap(x, y, w, h) then load(p, side) offAt = -1000 end
  box(x, y, w, h, c, a)
  if b then rect(x + 3, y + 3, w - 6, h - 6, { colour = cyan, thick = 3, glow = 5 }) end
  write(p[1], x + 8, y + h / 2, w - 16, 2, white, 0, (a or b) and 6 or 0)
end
local function morphing(x, y, w, h)
  local function slot(which, at)
    local on = side == which
    if tap(at, y, 250, h) then side = which offAt = -1000 end
    box(at, y, 250, h, which == "A" and orange or cyan, on)
    write(which, at + 12, y + 30, 40, 6, white, -1, on and 6 or 0)
    write(on and "THE NEXT PRESET GOES HERE" or "TAP TO SET IT", at + 60, y + 24, 180, 2, on and white or tint(dim, 1), -1)
    write(nameFor(which), at + 12, y + 64, 228, 2.5, white, -1)
  end
  slot("A", x)
  slot("B", x + 1000)
  bar("morph", x + 262, y + 4, 726, h - 8, yellow, "MORPH")
  local stands = hasB() and meter.get("morph") or 0   -- with what the core moves it by
  rect(x + 262 + stands * 720, y + 22, 7, h - 22, { colour = cyan, fill = true, glow = 8 })
  if not hasB() then write("B IS EMPTY: TAP B, THEN A PRESET", x + 262, y + 54, 726, 2.5, white, 0) end
  if button("SWAP", x + 1262, y, 110, h, violet) and hasB() then exchange() offAt = -1000 end
  choice("morph.tubes", x + 1384, y + 4, w - 1384, h - 6, yellow, { "STAY A'S", "CHANGE" }, 0, "TUBES, HALF WAY")
end

function pages.presets()
  refresh()
  if not looked then
    looked = true
    recognise("A")
    if hasB() then recognise("B") end
  end
  if naming then
    local what = typing(naming, BX, BY, BW, BH, green, ownNames)
    if what == "save" then keep(naming.text) end
    if what then naming = nil end
    return
  end
  local cw = BW / 9
  if shelfOpen == "factory" then
    for k, kind in ipairs(kindsOf) do
      local x, n = BX + (k - 1) * cw, 0
      rect(x, BY, cw - 6, 22, { colour = tint(kindHues[k], 0.22), fill = true })
      write(kind, x + 4, BY + 12, cw - 14, 2, kindHues[k], 0, 4)
      for _, p in ipairs(presets) do
        if p[2] == kind then cell(p, x, BY + 25 + n * 40, cw - 6, 37) n = n + 1 end
      end
    end
  else
    local pages = max(1, (#own + 44) // 45)
    leaf = min(leaf, pages - 1)
    rect(BX, BY, BW - 6, 22, { colour = tint(white, 0.14), fill = true })
    write("YOUR OWN" .. (pages > 1 and ", PAGE " .. leaf + 1 .. " OF " .. pages .. ": TAP HERE FOR THE NEXT" or ""), BX + 10, BY + 12, BW - 30, 2, white, -1)
    if pages > 1 and tap(BX, BY, BW - 6, 24) then leaf = (leaf + 1) % pages end
    for k = 1, 45 do
      local p = own[leaf * 45 + k]
      if p then cell(p, BX + (k - 1) % 9 * cw, BY + 25 + (k - 1) // 9 * 40, cw - 6, 37) end
    end
    if #own == 0 then write("NONE YET. TURN THE SOUND AS YOU LIKE IT, THEN TAP SAVE AS", BX, BY + 120, BW, 3, tint(white, 0.8), 0) end
  end

  local y, h = BY + 230, 134
  local p = chosen[side] or nil
  local c = side == "B" and cyan or hueFor(p)
  local empty = side == "B" and not hasB()
  box(BX, y, BW, h, c, false)
  if offFor ~= side or frame - offAt > 12 then offFor, offAt, off = side, frame, (empty or chosen[side] == nil) and 0 or apart(p, side, 1000) end
  local list = shelfOpen == "mine" and own or presets
  local function step(by)
    if #list == 0 then return end
    local at = by > 0 and 0 or 1
    for i, q in ipairs(list) do if q == p then at = i end end
    load(list[(at - 1 + by) % #list + 1], side)
    offAt = -1000
  end
  if button("<", BX + 8, y + 8, 56, 56, c) then step(-1) end
  if button(">", BX + 68, y + 8, 56, 56, c) then step(1) end
  if button("INIT", BX + 128, y + 8, 104, 56, c) then load(nil, side) offAt = -1000 end
  if button("SAVE AS", BX + 8, y + 70, 116, 56, green) then naming = { text = p and p.mine and p[1] or "" } end
  if button(shelfOpen == "mine" and "FACTORY" or "MINE " .. #own, BX + 128, y + 70, 104, 56, white) then shelfOpen, leaf = shelfOpen == "mine" and "factory" or "mine", 0 end
  local x = BX + 250
  write(side .. "  " .. nameFor(side), x, y + 26, 480, 5, white, -1, 6)
  local about = empty and "THE SOUND MORPH GOES TO" or p and p[3] or chosen[side] == false and "EVERY VALUE AS IT CAME" or "NOT ONE OF THE PRESETS"
  write(about, x, y + 58, 480, 2.5, c, -1)
  if frame - saidAt < 180 then write(said, x, y + 82, 480, 2, green, -1, 5)
  else write(empty and "TAP ANY PRESET ABOVE" or p and "PLAY: " .. p[4] or "CHANNEL, TUNE AND BEND ARE LEFT ALONE", x, y + 82, 480, 2, tint(white, 0.8), -1) end
  if off > 0 then
    write(off .. " CHANGED SINCE", x, y + 112, 160, 2, yellow, -1)
    if button("PUT BACK", x + 170, y + 94, 140, 34, yellow) then load(p, side) offAt = -1000 end
  end
  if p and p.mine then
    local asked = frame - sure < 150
    if button(asked and "SURE?" or "DELETE", x + 330, y + 94, 140, 34, red) then
      if asked then mine.remove(p[1]) chosen[side] = nil sure = -1000 refresh() else sure = frame end
    end
  end
  -- what it is there to show, to be turned here
  if not empty then
    local shows = p and p.shows or { "cutoff", "reso", "drive" }
    local w = (BW - 750) / 3
    for i, id in ipairs(shows) do
      local x, info, id1 = BX + 746 + (i - 1) * w, infoOf(id), of(side, id)
      write(info.group .. (id:find("^tube") and " " .. info.label or ""), x, y + 16, w - 14, 2, tint(c, 0.8), -1)
      if id:find("^tube") then
        local socket = tonumber(id:sub(5))
        tube(x, y + 30, 8.5, c, 0.35 + 0.65 * heat, kindOf(pick(id1)))
        write(param.text(id1), x + 104, y + 58, w - 120, 4, white, -1, 5)
        write(side == "A" and "TAP TO CHANGE" or "SWAP TO CHANGE IT", x + 104, y + 92, w - 120, 2, tint(c, 1), -1)
        if side == "A" and tap(x, y + 24, w - 14, 104) then open, picking, shot = "tubes", socket, 0 end
      elseif info.kind == "option" then choice(id1, x, y + 34, w - 14, 70, c, info.options, 0)
      else bar(id1, x, y + 34, w - 14, 92, c) end
    end
  end
  morphing(BX, BY + 370, BW, 82)
end

local tabs = { { "presets", "PRESETS" }, { "sound", "SOUND" }, { "warp", "WARP" }, { "motion", "MOTION" }, { "power", "POWER" }, { "tubes", "TUBES" }, { "play", "PLAY" } }
local notes = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  heat = max(min(1, meter.get("heat")), heat * 0.9)
  ember = meter.get("glow")
  if ember <= 0 then ember = 1 end
  sky(w, h, heat, warm)
  title("VALVE", 18, 40, 330, 10, heat)
  local on = hasB() and param.get("morph") > 0   -- the other pages show A: say that more is heard
  write(on and string.format("%s > %s %.0f%%", nameFor("A"), nameFor("B"), param.get("morph") * 100) or chosen.A and chosen.A[1] or "TWO NOTES THROUGH GLASS", 18, 84, 330, 2, tint(on and yellow or chosen.A and orange or dim, 1), -1)
  for i, s in ipairs({ 1, 2, 5, 6, 7, 8 }) do   -- what is in it, along the top
    local x = 380 + (i - 1) * 124
    tube(x, 10, 6.4, hues[s], 0.3 + 0.7 * heat, fitted(s))
    if tap(x, 10, 100, 84) then open, picking, shot = "tubes", s, 0 end
    write(param.text("tube" .. s), x - 18, 90, 104, 2, tint(white, 0.8), 0)
  end
  for o, c in ipairs({ pink, cyan }) do
    local n = floor(meter.get("gate" .. o) * 128 + 0.5) - 1
    box(1140 + (o - 1) * 246, 14, 238, 72, c, n >= 0)
    write("OSC " .. o, 1152 + (o - 1) * 246, 50, 80, 3, n >= 0 and white or c, -1)
    if n >= 0 then write(notes[n % 12 + 1] .. (n // 12 - 1), 1240 + (o - 1) * 246, 50, 126, 6, white, 1, 6) end
  end
  local each = BW / #tabs
  for i, t in ipairs(tabs) do
    local x, c = BX + (i - 1) * each, hueOf[i]
    if tap(x, 104, each - 6, 42) then open, picking = t[1], 0 end
    box(x, 104, each - 6, 42, c, open == t[1])
    write(t[2], x + 4, 126, each - 14, 3, open == t[1] and white or c, 0, open == t[1] and 5 or 0)
  end
  pages[open]()
  local y = 618
  box(BX, y, 420, 114, violet, false)
  bar("level", BX + 14, y + 10, 392, 94, green)
  readout(BX + 430, y, 700, 114, orange, "TURN SOMETHING")
  box(BX + 1140, y, 472, 114, green, false)
  ladder("out", "OUT", BX + 1152, y + 24, 448, pink)
  for i, e in ipairs({ { "env1", green }, { "env2", yellow }, { "env3", orange }, { "heat", red } }) do
    write(e[1]:upper(), BX + 1152 + (i - 1) * 114, y + 62, 106, 2, tint(e[2], 1), -1)
    rect(BX + 1152 + (i - 1) * 114, y + 76, 106, 14, { colour = tint(e[2], 0.15), fill = true })
    rect(BX + 1152 + (i - 1) * 114, y + 76, 106 * min(1, meter.get(e[1])), 14, { colour = e[2], fill = true, glow = 4 })
  end
  scanlines(w, h)
end
