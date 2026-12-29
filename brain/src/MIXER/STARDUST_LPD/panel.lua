-- STARDUST's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip and its full view.

-- a compressor whose THRESH is at the top (0.00 dB) does nothing: its RATIO, ATTACK and RELEASE are grey then
local function idle(band) return param.get(band .. ".thresh") >= 0.999 end

-- stars; the two bells of the enhancers; and from the top the gain reduction of the eight bands and the wideband,
-- 24 dB at the foot, each held a moment so that a short duck can be seen
local reduced = {}
local bands = { "gr.1", "gr.2", "gr.3", "gr.4", "gr.5", "gr.6", "gr.7", "gr.8", "gr.wide" }
local function stars(x, y, w, h)
  frameOf(x, y, w, h, violet)
  local big = w > 800
  local lit = 0.3 + 0.7 * level("out.l")
  for k = 1, big and 90 or 34 do
    local a = 0.25 + 0.75 * abs(sin(frame * 0.05 + k * 1.7))
    local d = 1.5 + 2.5 * share(k + 5)
    rect(x + 4 + (w - 12) * share(k), y + 4 + (h - 12) * share(k * 1.9), d, d, { colour = tint(k % 5 == 0 and hot or white, a * lit), fill = true })
  end
  local p = {}
  for i = 0, 80 do
    local f = i / 80
    local function bell(id, middle) local d = (f - middle) * (4 + 10 * param.get(id .. ".q")) return param.get(id .. ".gain") * math.exp(-d * d) end
    p[#p + 1] = x + 4 + (w - 8) * f
    p[#p + 1] = y + h * 0.84 - h * 0.42 * (bell("bass", 0.10 + 0.28 * param.get("bass.freq")) + bell("treble", 0.62 + 0.30 * param.get("treble.freq")))
  end
  path(p, hot, big and 4 or 3, 7, y + h - 4, tint(hot, 0.16))
  local each = (w - 24) / 9
  for i, id in ipairs(bands) do
    local db = max(0, min(24, -20 * log(max(meter.get(id), 1e-6), 10)))
    reduced[id] = max(db, (reduced[id] or 0) - 0.4)
    if reduced[id] > 0.05 then rect(x + 14 + (i - 1) * each, y + 3, each - 5, (h - 22) * reduced[id] / 24, { colour = tint(i == 9 and hot or violet, 0.8), fill = true }) end
    write(i == 9 and "W" or tostring(i), x + 12 + (i - 1) * each, y + h - 11, each, 2, grey, 0)
  end
end

function onRack(w, h)
  front(w, h, violet, "slash", function()
    camo(37, 0, 0, 480, 250, violet, 1, 0.46)
    logo("STARDUST", 24, 36, 370, 80, "solid", hot)
    tag("ENHANCER / COMPRESSOR", 26, 126, 330, 16, white)
    lcd(30, 166, 330, 46, "ice", { touchedLine("BASS>WIDE>MB>WB") }, 3)
    stars(420, 34, 330, 180)
    row({ "bass.gain", "stereo.wide", "treble.gain" }, 822, 126, 102, 34, hot, { "BASS", "WIDE", "TREBLE" })
    bracket("MULTIBAND", 1080, 14, 204, violet)
    row({ "mb.input", "mb.thresh" }, 1132, 136, 104, 33, violet)
    bracket("WIDEBAND", 1296, 14, 310, cyan)
    kn("wb.thresh", 1348, 136, 33, cyan)
    kn("wb.ratio", 1452, 136, 33, cyan, nil, idle("wb"))
    kn("wb.output", 1556, 136, 33, cyan)
  end, "in.l", "out.l")
end

local view = { name = "STARDUST", line = "ENHANCER / COMPRESSOR", seed = 37, style = "solid", c = hot, lcd = "ice", a = "in.l", b = "out.l", picture = stars,
  chain = function() return "BASS>WIDE>MB>WB" end,
  groups = function()
    local function squash(band)
      local off = idle(band)
      return { { band .. ".input" }, { band .. ".thresh" }, { band .. ".ratio", idle = off }, { band .. ".attack", idle = off }, { band .. ".release", idle = off }, { band .. ".output" } }
    end
    return { { { "BASS ENHANCER", hot, { { "bass.phase" }, { "bass.freq" }, { "bass.q" }, { "bass.gain" } } },
        { "STEREO", green, { { "stereo.wide" }, { "stereo.delay" } } },
        { "TREBLE ENHANCER", orange, { { "treble.phase" }, { "treble.freq" }, { "treble.q" }, { "treble.gain" } } } },
      { { "MULTIBAND COMPRESSOR", violet, squash("mb") }, { "WIDEBAND COMPRESSOR", cyan, squash("wb") } } }
  end }
function onDraw(w, h) full(w, h, view) end
