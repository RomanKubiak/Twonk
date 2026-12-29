-- The HR-16:B's front in the neon kit (src/CELLS/runtime/neon.lua; scripture/brain/cells/hr16b.md): the unit's
-- black box and its lit display, its sixteen pads in two rows - each glows as it is hit - and, for the pad
-- picked, what the unit keeps of it: the sound, TUNE, PAN, LEVEL and its output. A tap on a pad picks it and
-- plays it. The steps are Twonk's, under it.

local crimson, ice, paper, glass = "#ff2f4d", "#5cc8ff", "#d8dcec", "#9dff7a"
local rows = {
  { { "tom1", "TOM 1" }, { "tom2", "TOM 2" }, { "tom3", "TOM 3" }, { "tom4", "TOM 4" }, { "ride", "RIDE" }, { "crash", "CRASH" }, { "perc1", "PERC 1" }, { "perc2", "PERC 2" } },
  { { "kick", "KICK" }, { "snare", "SNARE" }, { "closed", "CLOSED" }, { "mid", "MID" }, { "open", "OPEN" }, { "claps", "CLAPS" }, { "perc3", "PERC 3" }, { "perc4", "PERC 4" } },
}
local notes = { tom1 = 48, tom2 = 45, tom3 = 41, tom4 = 63, ride = 51, crash = 49, perc1 = 65, perc2 = 62,
                kick = 35, snare = 38, closed = 42, mid = 44, open = 46, claps = 39, perc3 = 67, perc4 = 68 }
local picked, called = "kick", "KICK"
local glowing = {}
local heat = 0

function onDraw(w, h)
  heat = heat * 0.9
  for _, row in ipairs(rows) do
    for _, p in ipairs(row) do
      local m = meter.get(p[1])
      if m > 0.001 then
        glowing[p[1]] = max(glowing[p[1]] or 0, 0.4 + 0.6 * m)
        heat = min(1, heat + 0.10)
      end
      glowing[p[1]] = (glowing[p[1]] or 0) * 0.88
    end
  end
  local H = max(250, min(520, 1000 * h / w))
  local W = max(1000, min(1600, H * w / h))
  begin(w, h, W, H)
  sky(w, h, heat, { crimson, ice, violet })
  rect(6, 6, W - 12, H - 12, { colour = tint("#0a0a10", 0.93), fill = true })
  rect(6, 6, W - 12, H - 12, { colour = tint(crimson, 0.75), thick = 2 })

  -- the name and the display
  local long = 300 + (W - 1000) * 0.25
  title("HR-16:B", 20, 32, 190, 5, heat)
  write("DRUM MACHINE", 216, 26, long - 196, 2, tint(paper, 0.95), -1)
  write(string.format("%.0f BPM", core.tempo()), 216, 44, long - 196, 2, tint(crimson, 1), -1)
  line(6, 62, 24 + long, 62, crimson, 3, 8)
  local tall = max(64, (H - 250) * 0.5 + 64)
  rect(20, 76, long, tall, { colour = "#0c1a0a", fill = true })
  rect(20, 76, long, tall, { colour = tint(glass, 0.65), thick = 2, glow = 4 })
  write("PAD " .. called, 32, 76 + tall * 0.3, long * 0.6, 3, glass, -1, 3)
  write("NOTE " .. notes[picked], 32, 76 + tall * 0.3, long - 24, 2, tint(glass, 0.75), 1)
  write(param.text(picked .. ".sound"), 32, 76 + tall * 0.72, long - 24, 3, glass, -1, 3)
  local under = 76 + tall + 10
  local each = (H - 22 - under) / 2 - 4
  strip(picked .. ".sound", 20, under, long, each, ice)
  -- the output, as its two sockets
  for n = 1, 2 do
    local x, y, half = 20 + (n - 1) * (long / 2 + 4), under + each + 8, long / 2 - 4
    if tap(x, y, half, each) then param.set(picked .. ".out", n) end
    box(x, y, half, each, ice, pick(picked .. ".out") == n)
    write("OUT " .. n, x, y + each / 2, half, 2.5, white, 0)
  end

  -- the pads
  local x0, right = 36 + long, 330 + (W - 1000) * 0.2
  local pw, ph = (W - x0 - right - 8) / 8, (H - 44) / 2
  for r, row in ipairs(rows) do
    for c, p in ipairs(row) do
      local x, y, g = x0 + (c - 1) * pw, 18 + (r - 1) * (ph + 8), glowing[p[1]] or 0
      if tap(x, y, pw, ph) then
        picked, called = p[1], p[2]
        core.play(notes[p[1]], 100)
      end
      local mine = picked == p[1]
      rect(x + 2, y, pw - 4, ph, { colour = tint(paper, 0.10 + 0.10 * (mine and 1 or 0)), fill = true })
      if g > 0.02 then rect(x + 2, y, pw - 4, ph, { colour = tint(crimson, 0.75 * g), fill = true, glow = 14 * g }) end
      rect(x + 2, y, pw - 4, ph, { colour = tint(mine and ice or paper, mine and 1 or 0.45), thick = mine and 3 or 1.5, glow = mine and 6 or 0 })
      write(p[2], x + 5, y + 16, pw - 10, 2, white, 0)
      local name = param.text(p[1] .. ".sound")   -- a word or two a line
      local first, rest = name:match("^(.-) ([^ ]+)$")
      write(first or name, x + 5, y + 35, pw - 10, 1.5, tint(ice, 0.95), 0)
      if rest then write(rest, x + 5, y + 48, pw - 10, 1.5, tint(ice, 0.95), 0) end
      write("OUT " .. pick(p[1] .. ".out"), x + 5, y + ph - 24, pw - 10, 1.5, tint(paper, 0.45), 0)
      rect(x + 8, y + ph - 12, (pw - 16) * shareOf(p[1] .. ".level"), 5, { colour = tint(mine and ice or paper, 0.8), fill = true })
    end
  end

  -- the picked pad's own, and the trim of it all
  local fx, fw = W - right + 2, (right - 22) / 4
  rect(fx - 2, 16, fw * 3, H - 32, { colour = tint(ice, 0.09), fill = true })
  fader(picked .. ".tune", fx, 24, fw - 4, H - 44, ice, "TUNE", true)
  fader(picked .. ".pan", fx + fw, 24, fw - 4, H - 44, violet, "PAN", true)
  fader(picked .. ".level", fx + 2 * fw, 24, fw - 4, H - 44, crimson, "LEVEL")
  fader("trim", fx + 3 * fw + 4, 24, fw - 6, H - 44, glass, "TRIM", true)
  scanlines(w, h)
end
