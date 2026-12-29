-- The TR-707's front in the neon kit (src/CELLS/runtime/neon.lua; scripture/brain/cells/tr707.md): the unit's
-- two greys and its orange, the LCD's grid of ten instruments by sixteen steps - lit here by what comes out
-- of each output, sixteenth by sixteenth - and its row of LEVEL faders. The steps are Twonk's, under it.

local orange707, slate, pale = "#ff6a1f", "#8f949c", "#d4d6d0"
local lcd = "#b8ff5a"
local channels = {
  { "crash", "CRASH", "CC" }, { "ride", "RIDE", "RC" }, { "hat", "HAT", "HH" }, { "clap", "CLAP", "CP" }, { "rim", "RIM", "RS" },
  { "hi", "HIGH", "HT" }, { "mid", "MID", "MT" }, { "low", "LOW", "LT" }, { "snare", "SNARE", "SD" }, { "bass", "BASS", "BD" },
}
local lit = {}                        -- by channel, by column: how loud that sixteenth was
for i = 1, 10 do lit[i] = {} for c = 1, 16 do lit[i][c] = 0 end end
local glowing, was, column = {}, {}, 1
local heat = 0

-- the meters are ahead of the beat, which is counted as it is heard: by about the sound card's three periods
local early = 0.045
local coming = 1                       -- the sixteenth the meters are at, a little before the lamp's

local function listen()
  if core.running() then
    local beat = core.beat()
    column = floor(beat * 4 + 0.02) % 16 + 1
    local now = floor((beat + early * core.tempo() / 60) * 4 + 0.02) % 16 + 1
    if now ~= coming then
      coming = now
      for i = 1, 10 do lit[i][coming] = 0 end
    end
  end
  heat = heat * 0.9
  for i, ch in ipairs(channels) do
    local m = max(0, min(1, meter.get(ch[1]) * 1.6))
    if m > (was[i] or 0) * 1.6 + 0.02 then   -- a hit: louder than what was ringing
      lit[i][coming] = max(lit[i][coming], 0.35 + 0.65 * m)
      glowing[i] = 1
      heat = min(1, heat + 0.12)
    end
    was[i] = m
    glowing[i] = (glowing[i] or 0) * 0.86
  end
end

local function display(x, y, w, h)
  rect(x, y, w, h, { colour = "#0b1408", fill = true })
  rect(x, y, w, h, { colour = tint(lcd, 0.55), thick = 2 })
  local left, top = 34, 8
  local cw, rh = (w - left - 8) / 16, (h - top - 22) / 10
  for i, ch in ipairs(channels) do
    local ry = y + top + (i - 1) * rh
    write(ch[3], x + 4, ry + rh / 2, 28, 1.5, tint(lcd, 0.5 + 0.5 * (glowing[i] or 0)), 0)
    for c = 1, 16 do
      local v = lit[i][c]
      local cx = x + left + (c - 1) * cw
      rect(cx + 1, ry + 1, cw - 3, rh - 3, { colour = tint(lcd, v > 0 and 0.25 + 0.75 * v or (c - 1) % 4 == 0 and 0.13 or 0.07), fill = true, glow = v > 0 and c == coming and 8 or 0 })
    end
  end
  local px707 = x + left + (column - 1) * cw
  rect(px707 + 1, y + h - 13, cw - 3, 5, { colour = tint(orange707, 1), fill = true, glow = 7 })
end

function onDraw(w, h)
  listen()
  local H = max(250, min(520, 1000 * h / w))   -- wide and low over the tracks, or a small screen's whole
  local W = max(1000, min(1600, H * w / h))
  begin(w, h, W, H)
  sky(w, h, heat, { orange707, pale, lcd })
  rect(6, 6, W - 12, H - 12, { colour = tint("#23252b", 0.86), fill = true })
  rect(6, 6, W - 12, H - 12, { colour = tint(slate, 0.9), thick = 2, glow = 5 })
  local long = 356 + (W - 1000) * 0.4   -- the LCD
  line(6, 62, 24 + long, 62, orange707, 3, 8)

  title("TR-707", 20, 32, 170, 5, heat)
  write("RHYTHM COMPOSER", 196, 26, 180, 2, tint(pale, 0.95), -1)
  write(string.format("%.0f BPM", core.tempo()), 196, 44, 180, 2, tint(orange707, 1), -1)
  display(20, 74, long, H - 94)

  -- the faders, the bass at the right as the LCD has it at the foot: here in the unit's own order, bass first
  local x0, each = 36 + long, (W - long - 78) / 11.1
  for i = 1, 10 do
    local ch = channels[11 - i]
    local x, g = x0 + (i - 1) * each, glowing[11 - i] or 0
    rect(x + 2, 16, each - 4, H - 32, { colour = tint(slate, 0.14 + 0.22 * g), fill = true })
    rect(x + each / 2 - 6, 24, 12, 7, { colour = tint(red, 0.18 + 0.82 * g), fill = true, glow = 12 * g })
    fader(ch[1] .. ".level", x + 3, 36, each - 6, H - 58, i % 2 == 1 and orange707 or pale, ch[2])
  end
  rect(x0 + 10 * each + 6, 16, each + 6, H - 32, { colour = tint(orange707, 0.12), fill = true })
  fader("trim", x0 + 10 * each + 9, 36, each, H - 58, lcd, "TRIM", true)
  scanlines(w, h)
end
