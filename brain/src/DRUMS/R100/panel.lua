-- The R-100's front in the neon kit (src/CELLS/runtime/neon.lua; scripture/brain/cells/r100.md): its eight pads as
-- eight columns, each a voice of the unit with a socket of its own at the back, and the three sounds each pad
-- has under one another: the one that was hit glows. The sound picked is on the display, with its LEVEL, TUNE,
-- PAN and output; SENS is the unit's. A tap on a sound picks it and plays it. The steps are Twonk's, under it.

local amber, jade, steel, pearl = "#ffb02e", "#2effc3", "#7a8699", "#e2e6ea"
local groups = {
  { { "bd1", "BD 1", 38 }, { "sd1", "SD 1", 40 }, { "tomhi", "TOM HI", 45 }, { "tommid", "TOM MID", 48 }, { "tomlo", "TOM LO", 52 }, { "closed", "CLOSED", 44 }, { "ride1", "RIDE 1", 54 }, { "crash1", "CRASH 1", 49 } },
  { { "bd2", "BD 2", 36 }, { "sd2", "SD 2", 41 }, { "cowbell", "COWBELL", 65 }, { "claps", "CLAPS", 42 }, { "shaker", "SHAKER", 60 }, { "open", "OPEN", 46 }, { "ride2", "RIDE 2", 56 }, { "crash2", "CRASH 2", 51 } },
  { { "bd3", "BD 3", 37 }, { "sd3", "SD 3", 39 }, { "agogo", "AGOGO", 63 }, { "conga", "CONGA", 55 }, { "tamb", "TAMB", 72 }, { "timbale", "TIMBALE", 68 }, { "claves", "CLAVES", 84 }, { "china", "CHINA", 58 } },
}
local picked = groups[1][1]
local glowing = {}
local heat = 0

function onDraw(w, h)
  heat = heat * 0.9
  for c = 1, 8 do
    local m = meter.get("pad" .. c)
    if m > 0.001 then
      local row = groups[max(1, min(3, floor(meter.get("group" .. c) * 3 + 0.5)))]
      for g = 1, 3 do if groups[g] ~= row then glowing[groups[g][c][1]] = 0 end end   -- one voice: it cuts the others
      glowing[row[c][1]] = 0.4 + 0.6 * m
      heat = min(1, heat + 0.10)
    end
    for g = 1, 3 do local id = groups[g][c][1] glowing[id] = (glowing[id] or 0) * 0.88 end
  end
  local H = max(250, min(520, 1000 * h / w))
  local W = max(1000, min(1600, H * w / h))
  begin(w, h, W, H)
  sky(w, h, heat, { amber, jade, steel })
  rect(6, 6, W - 12, H - 12, { colour = tint("#171c22", 0.90), fill = true })
  rect(6, 6, W - 12, H - 12, { colour = tint(steel, 0.9), thick = 2, glow = 5 })

  -- the name and the display
  local long, id = 270 + (W - 1000) * 0.25, picked[1]
  title("R-100", 20, 32, 146, 5, heat)
  write("DIGITAL DRUMS", 176, 26, long - 156, 2, tint(pearl, 0.95), -1)
  write(string.format("%.0f BPM", core.tempo()), 176, 44, long - 156, 2, amber, -1)
  line(6, 62, 24 + long, 62, jade, 3, 8)
  local tall = max(64, (H - 250) * 0.5 + 64)
  rect(20, 76, long, tall, { colour = "#1c1204", fill = true })
  rect(20, 76, long, tall, { colour = tint(amber, 0.65), thick = 2, glow = 4 })
  write(picked[2], 32, 76 + tall * 0.3, long * 0.65, 3, amber, -1, 3)
  write("NOTE " .. picked[3], 32, 76 + tall * 0.3, long - 24, 2, tint(amber, 0.75), 1)
  write(string.format("L%s  T%s  P%s", param.text(id .. ".level"), param.text(id .. ".tune"), param.text(id .. ".pan")), 32, 76 + tall * 0.72, long - 24, 2.5, amber, -1, 3)
  local under = 76 + tall + 10
  choice(id .. ".out", 20, under, long, H - 20 - under, jade, { "INDIV", "STEREO", "BOTH" }, 0, "OUTPUT")

  -- the pads, a column each
  local x0, right = 34 + long, 370 + (W - 1000) * 0.2
  local pw, ph = (W - x0 - right - 8) / 8, (H - 66) / 3
  for c = 1, 8 do
    local x, g = x0 + (c - 1) * pw, 0
    for r = 1, 3 do g = max(g, glowing[groups[r][c][1]] or 0) end
    rect(x + pw / 2 - 11, 16, 22, 18, { colour = tint(amber, 0.12 + 0.88 * g), fill = true, glow = 10 * g })
    write(tostring(c), x + pw / 2 - 11, 25, 22, 2, g > 0.4 and night or tint(pearl, 0.95), 0)
    for r = 1, 3 do
      local p, y = groups[r][c], 40 + (r - 1) * (ph + 3)
      if tap(x, y, pw, ph) then
        picked = p
        core.play(p[3], 100)
      end
      local mine, lit = picked == p, glowing[p[1]] or 0
      rect(x + 2, y, pw - 4, ph, { colour = tint(steel, mine and 0.34 or 0.18), fill = true })
      if lit > 0.02 then rect(x + 2, y, pw - 4, ph, { colour = tint(jade, 0.75 * lit), fill = true, glow = 12 * lit }) end
      rect(x + 2, y, pw - 4, ph, { colour = tint(mine and amber or steel, mine and 1 or 0.7), thick = mine and 3 or 1.5, glow = mine and 6 or 0 })
      write(p[2], x + 5, y + ph * 0.36, pw - 10, 2, white, 0)
      local out = pick(p[1] .. ".out")
      if out > 0 then write(out == 1 and "ST" or "ST+" .. c, x + 5, y + ph * 0.36 + 15, pw - 10, 1.5, tint(jade, 0.95), 0) end
      rect(x + 8, y + ph - 10, (pw - 16) * shareOf(p[1] .. ".level"), 4, { colour = tint(mine and amber or pearl, 0.8), fill = true })
    end
  end

  -- the picked sound's own, and what is of them all
  local fx, fw = W - right + 2, (right - 24) / 5
  rect(fx - 2, 16, fw * 3, H - 32, { colour = tint(amber, 0.08), fill = true })
  fader(id .. ".tune", fx, 24, fw - 4, H - 44, jade, "TUNE", true)
  fader(id .. ".pan", fx + fw, 24, fw - 4, H - 44, steel, "PAN", true)
  fader(id .. ".level", fx + 2 * fw, 24, fw - 4, H - 44, amber, "LEVEL")
  fader("sens", fx + 3 * fw + 4, 24, fw - 6, H - 44, pearl, "SENS")
  fader("trim", fx + 4 * fw + 4, 24, fw - 6, H - 44, jade, "TRIM", true)
  scanlines(w, h)
end
