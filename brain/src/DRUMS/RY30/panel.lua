-- The RY30's front in the neon kit (src/CELLS/runtime/neon.lua; scripture/brain/cells/ry30.md): its display, its
-- twelve pads A to L, twice - two of the unit's pad banks at once - and, for the pad picked, its voice and what
-- the unit's wheel moves: pitch, pan, decay, filter and the balance of the voice's two waves. KIT puts one of
-- the factory's twelve pad banks on the picked pad's half. A tap on a pad picks it and plays it.

local lilac, mint, graphite, paper, blue30 = "#b48cff", "#5dffd0", "#8b8fa0", "#e8e6f0", "#6fa8ff"
local pads = {
  { "tom1", "TOM 1", 47 }, { "tom2", "TOM 2", 45 }, { "tom3", "TOM 3", 43 }, { "open", "HAT OPEN", 46 }, { "cup", "RIDE CUP", 53 }, { "side", "SIDE", 37 },
  { "kick", "KICK", 36 }, { "snare", "SNARE", 38 }, { "tom4", "TOM 4", 41 }, { "closed", "HAT CLS", 42 }, { "crash", "CRASH", 49 }, { "shaker", "SHAKER", 82 },
  { "heel", "CGA HEEL", 71 }, { "slap", "CGA SLAP", 72 }, { "clave", "CLAVE", 75 }, { "bongohi", "BONGO HI", 60 }, { "bongolo", "BONGO LO", 61 }, { "agogolo", "AGOGO LO", 68 },
  { "mute", "CGA MUTE", 62 }, { "congahi", "CONGA HI", 63 }, { "congalo", "CONGA LO", 64 }, { "timblo", "TIMBL LO", 66 }, { "timbhi", "TIMBL HI", 65 }, { "agogohi", "AGOGO HI", 67 }
}
local kits = {
  { "DRY KIT", { 34, 35, 36, 56, 61, 30, 1, 15, 37, 55, 60, 80 } },
  { "ROOM KIT", { 42, 43, 44, 53, 62, 51, 10, 26, 45, 50, 63, 28 } },
  { "POWER KIT", { 38, 39, 40, 53, 62, 64, 3, 24, 41, 52, 60, 59 } },
  { "PROCESS 1", { 42, 43, 44, 56, 61, 94, 5, 20, 45, 55, 59, 95 } },
  { "PROCESS 2", { 34, 35, 36, 53, 62, 86, 12, 19, 37, 54, 60, 88 } },
  { "ANALOG KIT", { 13, 32, 46, 58, 81, 67, 14, 33, 47, 57, 70, 78 } },
  { "PERC 1", { 76, 75, 71, 68, 69, 66, 74, 72, 73, 83, 82, 65 } },
  { "PERC 2", { 77, 84, 85, 86, 90, 92, 87, 88, 79, 48, 49, 91 } },
  { "OTHER BD", { 0, 1, 2, 3, 4, 7, 5, 6, 8, 9, 11, 12 } },
  { "OTHER SD", { 16, 17, 18, 19, 20, 21, 22, 23, 25, 27, 31, 29 } },
  { "ALL CYMBAL", { 60, 62, 63, 61, 59, 56, 50, 51, 52, 53, 54, 55 } },
  { "SFX", { 93, 95, 91, 86, 88, 90, 94, 31, 89, 87, 64, 92 } }
}
local picked, kit = 7, { 1, 7 }        -- which bank was put on each half last
local glowing = {}
local heat = 0
for i = 1, 24 do glowing[i] = 0 end

local function put(half, n)
  kit[half] = (n - 1) % #kits + 1
  for i, voice in ipairs(kits[kit[half]][2]) do param.set(pads[(half - 1) * 12 + i][1] .. ".voice", voice) end
end
-- whether a half still has what its bank put there
local function whole(half)
  for i, voice in ipairs(kits[kit[half]][2]) do if pick(pads[(half - 1) * 12 + i][1] .. ".voice") ~= voice then return false end end
  return true
end

function onDraw(w, h)
  heat = heat * 0.9
  for c = 1, 12 do
    local m = meter.get("pad" .. string.char(96 + c))
    if m > 0.001 then
      local second = m > 0.5
      glowing[second and c + 12 or c] = 0.4 + 0.6 * min(1, (second and m - 0.5 or m) * 2)
      heat = min(1, heat + 0.10)
    end
  end
  for i = 1, 24 do glowing[i] = glowing[i] * 0.88 end
  local H = max(250, min(520, 1000 * h / w))
  local W = max(1000, min(1600, H * w / h))
  begin(w, h, W, H)
  sky(w, h, heat, { lilac, mint, blue30 })
  rect(6, 6, W - 12, H - 12, { colour = tint("#15151c", 0.92), fill = true })
  rect(6, 6, W - 12, H - 12, { colour = tint(graphite, 0.9), thick = 2 })

  -- the name and the display
  local long, pad = 270 + (W - 1000) * 0.25, pads[picked]
  local id, half = pad[1], picked > 12 and 2 or 1
  title("RY30", 20, 32, 120, 5, heat)
  write("RHYTHM PROGRAMMER", 150, 26, long - 130, 2, tint(paper, 0.95), -1)
  write(string.format("%.0f BPM", core.tempo()), 150, 44, long - 130, 2, lilac, -1)
  line(6, 62, 24 + long, 62, lilac, 3, 8)
  local tall = max(46, (H - 250) * 0.4 + 46)
  rect(20, 72, long, tall, { colour = "#04211c", fill = true })
  rect(20, 72, long, tall, { colour = tint(mint, 0.65), thick = 2, glow = 4 })
  write("PAD " .. string.char(64 + (picked - 1) % 12 + 1) .. half .. " " .. pad[2], 30, 72 + tall * 0.3, long * 0.68, 2.5, mint, -1, 3)
  write("NOTE " .. pad[3], 30, 72 + tall * 0.3, long - 20, 2, tint(mint, 0.75), 1)
  write(param.text(id .. ".voice"), 30, 72 + tall * 0.74, long - 20, 2.5, mint, -1, 3)
  local under = 72 + tall + 8
  local each = (H - 18 - under) / 3 - 5
  strip(id .. ".voice", 20, under, long, each, blue30)
  local y2 = under + each + 6
  rect(20, y2, long, each, { colour = tint("#0c0a22", 0.85), fill = true })
  rect(20, y2, long, each, { colour = tint(lilac, 0.8), thick = 1.5 })
  write("<", 20, y2 + each / 2, 40, 3, lilac, 0) write(">", 20 + long - 40, y2 + each / 2, 40, 3, lilac, 0)
  write("KIT " .. half .. ": " .. kits[kit[half]][1] .. (whole(half) and "" or " *"), 62, y2 + each / 2, long - 84, 2, white, 0)
  if tap(20, y2, long / 3, each) then put(half, kit[half] - 1)
  elseif tap(20 + long * 2 / 3, y2, long / 3, each) then put(half, kit[half] + 1)
  elseif tap(20 + long / 3, y2, long / 3, each) then put(half, kit[half]) end   -- the bank as it was
  local y3 = y2 + each + 6
  for n, name in ipairs({ "STEREO", "INDIV 1", "INDIV 2" }) do
    local bw = long / 3
    local x = 20 + (n - 1) * bw
    if tap(x, y3, bw, each) then param.set(id .. ".out", n - 1) end
    box(x, y3, bw - 4, each, mint, pick(id .. ".out") == n - 1)
    write(name, x + 3, y3 + each / 2, bw - 10, 2, white, 0)
  end

  -- the pads: A to F over G to L, bank over bank
  local x0, right = 34 + long, 420 + (W - 1000) * 0.2
  local pw, ph = (W - x0 - right - 8) / 6, (H - 46) / 4
  for i, p in ipairs(pads) do
    local r, c = (i - 1) // 6, (i - 1) % 6
    local x, y, g = x0 + c * pw, 16 + r * (ph + 3) + (r > 1 and 6 or 0), glowing[i]
    if tap(x, y, pw, ph) then
      picked = i
      core.play(p[3], 100)
    end
    local mine, c30 = picked == i, r > 1 and blue30 or lilac
    rect(x + 2, y, pw - 4, ph, { colour = tint(graphite, mine and 0.34 or 0.16), fill = true })
    if g > 0.02 then rect(x + 2, y, pw - 4, ph, { colour = tint(c30, 0.75 * g), fill = true, glow = 12 * g }) end
    rect(x + 2, y, pw - 4, ph, { colour = tint(mine and mint or c30, mine and 1 or 0.5), thick = mine and 3 or 1.5, glow = mine and 6 or 0 })
    local out = pick(p[1] .. ".out")
    write(string.char(65 + (i - 1) % 12) .. (out > 0 and " >" .. out or ""), x + 6, y + 11, pw - 12, 1.5, tint(c30, 1), -1)
    local name = param.text(p[1] .. ".voice")   -- a word a line
    local first, rest = name:match("^(%S+) (.+)$")
    write(first or name, x + 5, y + ph * (rest and 0.46 or 0.56), pw - 10, 2, white, 0)
    if rest then write(rest, x + 5, y + ph * 0.46 + 14, pw - 10, 2, white, 0) end
    rect(x + 8, y + ph - 7, (pw - 16) * shareOf(p[1] .. ".level"), 3, { colour = tint(mine and mint or paper, 0.8), fill = true })
  end

  -- the picked pad's own, and the trim of it all
  local fx, fw = W - right + 2, (right - 24) / 7
  rect(fx - 2, 16, fw * 6, H - 32, { colour = tint(lilac, 0.08), fill = true })
  for n, f in ipairs({ { "tune", "PITCH", lilac }, { "pan", "PAN", blue30 }, { "decay", "DECAY", mint }, { "filter", "FILTER", orange }, { "balance", "BAL", paper } }) do
    fader(id .. "." .. f[1], fx + (n - 1) * fw, 24, fw - 4, H - 44, f[3], f[2], true)
  end
  fader(id .. ".level", fx + 5 * fw, 24, fw - 4, H - 44, lilac, "LEVEL")
  fader("trim", fx + 6 * fw + 4, 24, fw - 6, H - 44, mint, "TRIM", true)
  scanlines(w, h)
end
