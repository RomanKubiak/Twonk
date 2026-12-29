-- SPDX-License-Identifier: GPL-3.0-or-later
-- OPENRIG's panel, on the rack kit (src/CELLS/runtime/rack.lua): three pedals side by side in the order the sound
-- goes through them, on its strip each with its footswitch and three knobs, in its full view whole - its presets
-- on top, what it does to a wave, its knobs, its choice, its footswitch - and the board's input and mix beside
-- them (scripture/brain/cells/openrig.md). A pedal that is off is dim.

-- TIGHT's rotation for a corner in hertz
local function turn(hz) return 100 * math.log(hz / 5) / math.log(140) end

-- The boxes. A preset's values stand in the order of `keys`, as OpenRig's own presets have them.
local boxes = {
  { id = "green", c = "#46e07a", name = "GREEN", about = "MID-HUMP OVERDRIVE",
    knobs = { { "drive", "DRIVE" }, { "tone", "TONE" }, { "tight", "TIGHT" }, { "level", "LEVEL" } },
    choice = "voicing", names = { "CLASSIC", "FAT", "ASYMMETRIC" },
    keys = { "drive", "tone", "tight", "level", "voicing" },
    presets = {
      { "CLEAN PUSH", 0, 50, 0, 6, 0 }, { "TIGHT BOOST", 0, 55, turn(250), 9, 0 }, { "CLASSIC GREEN", 50, 50, 0, 0, 0 },
      { "LEAD HUMP", 80, 60, 0, 0, 0 }, { "FAT RHYTHM", 40, 40, 0, 0, 1 }, { "ASYMMETRIC CRUNCH", 70, 55, 0, -2, 2 },
    } },
  { id = "drive", c = orange, name = "DRIVE", about = "FOUR CIRCUITS",
    knobs = { { "drive", "DRIVE" }, { "tone", "TONE" }, { "bass", "BASS" }, { "level", "LEVEL" } },
    choice = "mode", names = { "BOOST", "OVERDRIVE", "DISTORTION", "FUZZ" },
    keys = { "mode", "drive", "tone", "bass", "level" },
    presets = {
      { "CLEAN BOOST", 0, 60, 55, 0, 0 }, { "EDGE OF BREAKUP", 1, 25, 55, 0, 2 }, { "MID LEAD", 1, 70, 60, -3, 0 },
      { "CRUNCH", 2, 45, 60, -2, 0 }, { "SATURATED LEAD", 2, 85, 45, 0, 0 }, { "WALL OF FUZZ", 3, 80, 50, 0, 0 },
    } },
  { id = "black", c = "#b9a4ff", name = "BLACK", about = "HARD CLIPPING",
    knobs = { { "dist", "DIST" }, { "tone", "TONE" }, { "level", "LEVEL" } },
    choice = "diodes", names = { "SILICON", "LED", "NONE" },
    keys = { "dist", "tone", "level", "diodes" },
    presets = {
      { "GRIT", 30, 60, 0, 0 }, { "CLASSIC BLACK", 60, 50, 0, 0 }, { "WALL", 90, 40, -2, 0 },
      { "OPEN LED", 70, 55, 0, 1 }, { "RAW RAILS", 80, 35, 0, 2 },
    } },
}

local given = {}   -- the preset each box was last given, for the arrows to go on from

-- which preset a box stands at now, or nil
local function presetOf(b)
  for i, p in ipairs(b.presets) do
    local same = true
    for k, key in ipairs(b.keys) do
      if abs(param.get(b.id .. "." .. key) - p[k + 1]) > 0.05 then same = false; break end
    end
    if same then return i end
  end
end

local function load_(b, i)
  for k, key in ipairs(b.keys) do param.set(b.id .. "." .. key, b.presets[i][k + 1]) end
  given[b.id] = i
end

-- what a pedal does to a wave: a sketch from its choice and how far it is driven
local function shaped(b, v)
  local kind, gain = at(b.id .. "." .. b.choice), 1 + param.get(b.id .. "." .. b.knobs[1][1]) * 0.09
  if b.id == "green" then
    if kind == 2 and v < 0 then return -0.6 * (1 - math.exp(v * gain)) end
    v = v * gain * (kind == 1 and 1.4 or 1)
    return v / (1 + abs(v)) * 1.1
  elseif b.id == "drive" then
    if kind == 0 then return v * (0.5 + gain * 0.05) end
    if kind == 1 then v = v * gain return v / (1 + abs(v)) * 1.1 end
    return max(-1, min(1, v * gain * (kind == 3 and 6 or 1.6)))
  end
  local top = kind == 0 and 0.5 or kind == 1 and 0.75 or 1
  return max(-top, min(top, v * gain))
end
local function wave(b, x, y, w, h, lit)
  frameOf(x, y, w, h, b.c)
  local clean, dirty, cy = {}, {}, y + h / 2
  for i = 0, 110 do
    local t = i / 110
    local v = sin(t * 5 * math.pi - (lit and frame * 0.06 or 0))
    clean[#clean + 1] = x + 4 + (w - 8) * t clean[#clean + 1] = cy - v * h * 0.24
    dirty[#dirty + 1] = x + 4 + (w - 8) * t dirty[#dirty + 1] = cy - (lit and shaped(b, v) or v * 0.55) * h * 0.40
  end
  if lit then path(clean, tint(white, 0.35), 1.5) end
  path(dirty, tint(b.c, lit and 1 or 0.4), lit and 3.5 or 2, lit and 7 or 0, cy, tint(b.c, lit and 0.16 or 0.05))
end

-- a pedal's body, its lamp and its footswitch at fx, fy; it answers a good way round the switch
local function body(b, x, y, w, h, fx, fy, fr)
  local id = b.id .. ".on"
  if tap(fx - fr * 1.5, fy - fr * 1.9, fr * 3, fr * 3.5) then param.set(id, 1 - at(id)) touched = id end
  local lit = at(id) == 1
  rect(x, y, w, h, { colour = "#08070c", fill = true, round = 5 * s })
  rect(x, y, w, h, { colour = tint(b.c, lit and 0.15 or 0.04), fill = true, round = 5 * s })
  rect(x, y, w, h, { colour = tint(b.c, lit and 1 or 0.4), thick = 2, round = 5 * s, glow = 0 })
  for i, q in ipairs({ { 1.12, "#000000" }, { 1, "#8f8c99" }, { 0.74, lit and "#ffffff" or "#c9c6d2" } }) do
    draw.circle(ox + fx * s, oy + fy * s, fr * q[1] * s, { colour = q[2], fill = true })
  end
  rect(fx - 9, fy - fr * 1.12 - 16, 18, 9, { colour = tint(b.c, lit and 1 or 0.2), fill = true, glow = lit and 10 or 0 })
  return lit
end

function onRack(w, h)
  front(w, h, hot, "none", function()
    camo(61, 0, 0, 238, 250, hot, 1, 0.44)
    logo("OPEN", 20, 28, 190, 54, "split", hot)
    logo("RIG", 48, 96, 150, 54, "split", hot)
    tag("THREE PEDALS, ONE BOX", 18, 166, 200, 13, white)
    pill("GREEN > DRIVE > BLACK", 18, 198, 196)
    for i, b in ipairs(boxes) do
      local x = 244 + (i - 1) * 426
      local lit = body(b, x, 16, 418, 214, x + 64, 154, 37)
      logo(b.name, x + 14, 28, 130, 34, "split", tint(b.c, lit and 1 or 0.6))
      say(lit and "ON" or "BYPASS", x + 20, 204, 88, 12, white)
      for k, j in ipairs({ 1, 2, #b.knobs }) do kn(b.id .. "." .. b.knobs[j][1], x + 176 + (k - 1) * 94, 134, 31, b.c, b.knobs[j][2], not lit) end
    end
    kn("mix", 1580, 134, 33, hot)
  end)
end

function onDraw(w, h)
  begin(w, h, RW, FH)
  plate(FH, hot, "none")
  for i, b in ipairs(boxes) do
    local x, y, bw, bh = 16 + (i - 1) * 508, 14, 496, FH - 28
    local lit = body(b, x, y, bw, bh, x + bw - 86, y + bh - 76, 46)
    camo(61 + i, x + 3, y + bh - 164, bw - 170, 161, tint(b.c, 0.4), 1, 0.36)
    -- the presets: a display between two arrows, each half of it a step
    local now = presetOf(b)
    if tap(x + 20, y + 18, bw - 40, 56) then
      local way, from = over(x + 20, y + 18, bw / 2 - 20, 56) and -1 or 1, now or given[b.id]
      now = from and (from - 1 + way) % #b.presets + 1 or (way > 0 and 1 or #b.presets)
      load_(b, now)
    end
    lcd(x + 68, y + 22, bw - 136, 48, "dark", { now and b.presets[now][1] or "MANUAL" }, 3)
    write("<", x + 18, y + 46, 40, 5, b.c, 0)
    write(">", x + bw - 58, y + 46, 40, 5, b.c, 0)
    wave(b, x + 24, y + 98, bw - 48, 162, lit)
    local n = #b.knobs
    local each = (bw - 24) / n
    for k, knob_ in ipairs(b.knobs) do kn(b.id .. "." .. knob_[1], x + 12 + each * (k - 0.5), y + 364, n > 3 and 40 or 46, b.c, knob_[2], not lit) end
    keys(b.id .. "." .. b.choice, x + 18, y + 482, (bw - 36) / #b.names, 54, b.c, b.names, b.choice:upper())
    logo(b.name, x + 24, y + bh - 148, bw - 220, 78, "split", tint(b.c, lit and 1 or 0.6))
    tag(b.about, x + 28, y + bh - 44, 300, 14, white)
    if i < 3 then rect(x + bw, y + 300, 12, 10, { colour = "#8f8c99", fill = true }) end
  end
  -- the board: how hard it is played, how much of it, and the levels
  local x = 1540
  rect(x, 14, RW - x - 14, FH - 28, { colour = "#08070c", fill = true, round = 5 * s })
  rect(x, 14, RW - x - 14, FH - 28, { colour = tint(hot, 0.8), thick = 2, round = 5 * s })
  kn("input", x + 90, 130, 44, hot)
  kn("mix", x + 90, 330, 44, hot)
  levels(450, 250)
end
