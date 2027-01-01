-- The PPG's panel, drawn whole with the neon kit (src/CELLS/runtime/neon.lua). The instrument had its analogue values
-- on knobs and the rest in a display of two lines; what it is about, the wavetable, it showed nowhere. Here the table
-- stands open on the left, its sixty-four waves behind each other, and every voice's two oscillators run through it.
--
-- A value nobody has touched is as the loaded program has it, and dim; turned, it is lit; two quick taps (or a tap on
-- a lit choice) give it back to the program. See scripture/brain/cells/ppg.md.

local W, H = 1640, 744
local BX, BY, BW, BH = 724, 148, 902, 460      -- the open page's room
local open, heat = "panel", 0
local function now(i) return max(0, at(i)) end   -- no less while the cell has not told yet

local function heading(text, x, y, w, c)
  rect(x, y, w, 20, { colour = tint(c, 0.5), fill = true })
  write(text, x + 8, y + 10, w - 16, 2, white, -1)
end
local function row(list, x, y, w, h, c)   -- dials beside each other, sharing the room: { id, name }
  local each = min(w / #list, 170)
  for i, d in ipairs(list) do dial(d[1], x + (i - 1) * each, y, each, h, c, d[2]) end
end

-- ---- the table

local TX, TY, TW, TH = 14, 98, 696, 388
local POINTS = 32
local pages4 = { {}, {}, {}, {} }
-- how a wave lies there: the first in front, at the foot; the further back the smaller
local function lie(wave)
  local back = wave / 63
  return TX + 40 + 90 * back, TY + TH - 52 - (TH - 122) * back, TW - 130 - 110 * back, 30 - 8 * back
end
local function ridge(wave, colour, thick, glow, shade)
  local t = pages4[wave // 16 + 1].now
  if not t then return end
  local x, y, w, tall = lie(wave)
  local from, points = wave % 16 * POINTS, {}
  if #t < from + POINTS then return end
  for i = 1, POINTS do points[2 * i - 1], points[2 * i] = x + w * (i - 1) / (POINTS - 1), y - t[from + i] * tall end
  path(points, colour, thick, glow, shade and y + tall or nil, shade)
end
-- a voice's place: 1..64 in the table, 65..128 in the upper waves, 0 when it is silent
local function placeOf(id, v) return floor(meter.get(id .. v) * 128 + 0.5) end
local function landscape()
  rect(TX, TY, TW, TH, { colour = "#05050f", fill = true })
  for i = 1, 4 do pages4[i].now = trace.get(i + 2, pages4[i].now or {}) end
  local set, sub = now("wave.osc"), now("wave.sub")
  seize("wave.osc", TX, TY, TW, TH)
  if held("wave.osc") then local _, dy = dragged() if dy then place("wave.osc", grab.value - dy / (TH - 122)) end end
  local lit = {}
  for v = 1, 8 do
    local loud = meter.get("voice" .. v)
    if loud > 0.01 then
      for _, which in ipairs({ { "wave", cyan }, { "sub", pink } }) do
        local p = placeOf(which[1], v)
        if p > 64 then p = p - 64 end
        if p > 0 and (not lit[p] or lit[p][2] < loud) then lit[p] = { which[2], loud } end
      end
    end
  end
  for wave = 63, 0, -1 do
    local l = lit[wave + 1]
    if l then ridge(wave, tint(l[1], 0.5 + 0.5 * l[2]), 3, 8, tint("#05050f", 1))
    elseif wave == set then ridge(wave, tint(white, 0.9), 2, 4, tint("#05050f", 1))
    elseif wave % 2 == 0 then ridge(wave, tint(wave >= 60 and orange or violet, 0.85 - 0.5 * wave / 63), 1.5, 0, tint("#05050f", 0.9)) end
  end
  for _, m in ipairs({ { set, "OSC", cyan, -1 }, { now("sw") == 1 and sub or -1, "SUB", pink, 1 } }) do   -- where the knobs are
    if m[1] >= 0 then
      local x, y, w = lie(m[1])
      local mx = m[4] < 0 and x - 30 or x + w + 8
      rect(mx, y - 7, 22, 14, { colour = tint(m[3], 0.9), fill = true, glow = 5 })
      write(m[2], mx, y, 22, 2, night, 0)
    end
  end
  rect(TX, TY, TW, TH, { colour = tint(violet, 0.6), thick = 2 })
  write("WAVETABLE", TX + 12, TY + 14, 150, 2, tint(violet, 1), -1)
  strip("table", TX + 132, TY + 4, 250, 34, violet)
  write(param.get("uw") > 0.5 and "PLAYS THE UPPER WAVES" or "", TX + 396, TY + 20, 290, 2, orange, -1)
  write("DRAG: THE OSCILLATORS' WAVE", TX + 380, TY + TH - 12, TW - 392, 2, tint(dim, 1), 1)
end
local seen = { {}, {} }
local function scope(which, name, x, c)
  screen(x, 494, 342, 114, c)
  local t = trace.get(which, seen[which])
  if t then
    seen[which] = t
    local points = {}
    for i = 1, #t, 2 do points[#points + 1], points[#points + 2] = x + 6 + 330 * (i - 1) / #t, 551 - t[i] * 44 end
    if #points >= 4 then path(points, c, 2.5, 6) end
  end
  write(name, x + 8, 504, 200, 2, c, -1)
end

-- ---- the pages

local pages = {}
local adsr = {}
for i, n in ipairs({ "env1", "env2" }) do adsr[i] = { { time = n .. ".a", full = true }, { time = n .. ".d", level = n .. ".s" }, { time = n .. ".r" } } end
local third = { { time = "env3.a", level = "env3.att" }, { time = "env3.d" } }

function pages.panel()
  local w = 292
  heading("ENV 1: WAVES, FILTER", BX + 8, BY + 6, w, cyan)
  envelope(adsr[1], 2, BX + 8, BY + 30, w, 138, cyan, {})
  heading("ENV 2: LOUDNESS", BX + 8 + 297, BY + 6, w, green)
  envelope(adsr[2], 2, BX + 8 + 297, BY + 30, w, 138, green, {})
  heading("ENV 3: PITCH, SUB", BX + 8 + 594, BY + 6, w, orange)
  envelope(third, 2, BX + 8 + 594, BY + 30, w, 138, orange, { middle = true })
  row({ { "wave.osc", "OSC WAVE" }, { "wave.sub", "SUB WAVE" }, { "env1.waves", "BY ENV 1" } }, BX + 8, BY + 176, 370, 136, pink)
  row({ { "cutoff", "CUTOFF" }, { "emphasis", "EMPHASIS" }, { "env1.vcf", "BY ENV 1" } }, BX + 388, BY + 176, 370, 136, violet)
  row({ { "env2.vca", "LOUDNESS" } }, BX + 768, BY + 176, 126, 136, green)
  row({ { "lfo.delay", "LFO WAIT" }, { "lfo.rate", "LFO RATE" }, { "wheel", "BY WHEEL" } }, BX + 8, BY + 318, 370, 136, yellow)
  choices({ { "lfo.shape", { "TRI", "SAW DN", "SAW UP", "SQUARE" }, yellow, 0, "LFO WAVESHAPE" } }, BX + 396, BY + 322, 490, 56)
  choice("sw", BX + 396, BY + 390, 380, 56, pink, { "OFFSET", "DIRECT", "ENV 3", "OFF" }, 0, "SUB WAVES")
  choice("uw", BX + 788, BY + 390, 104, 56, orange, { "OFF", "ON" }, 0, "UPPER")
end

local from = {
  { "LFO", yellow, { "mw", "mf", "ml", "mo", "ms" } },
  { "TOUCH", red, { "tw", "tf", "tl", nil, nil, "tm" } },
  { "VELOCITY", green, { nil, "vf", "vl" } },
  { "ENV 3", orange, { nil, nil, nil, "eo", "es" } },
}
function pages.digital()
  local x0, cw, rh = BX + 150, 122, 46
  for k, t in ipairs({ "WAVES", "FILTER", "LOUDNESS", "OSC", "SUB", "AMOUNT" }) do write(t, x0 + (k - 1) * cw, BY + 18, cw - 8, 2, tint(white, 0.9), 0) end
  for r, f in ipairs(from) do
    local y = BY + 32 + (r - 1) * rh
    write(f[1], BX + 12, y + rh / 2 - 3, 130, 2.5, f[2], -1)
    line(x0, y + rh / 2 - 3, x0 + 6 * cw - 8, y + rh / 2 - 3, tint(f[2], 0.25), 2)
    for k = 1, 6 do
      local v, x = f[3][k], x0 + (k - 1) * cw
      if v then
        local on, own = now(v) == 1, changed(v)
        if tap(x, y, cw - 8, rh - 6) then
          touched = v
          on = not on
          param.set(v, on and 1 or 0)
        end
        rect(x, y, cw - 8, rh - 6, { colour = on and tint(f[2], 0.8) or tint("#0c0a22", 1), fill = true, glow = on and 6 or 0 })
        rect(x, y, cw - 8, rh - 6, { colour = tint(f[2], own and 1 or 0.45), thick = own and 2.5 or 1.5 })
        write(on and "ON" or "-", x, y + rh / 2 - 3, cw - 8, 2.5, on and night or tint(white, 0.5), 0)
      end
    end
  end
  heading("HOW FAR THE KEY GOES", BX + 8, BY + 222, 380, blue)
  row({ { "kw", "WAVES" }, { "kf", "FILTER" }, { "kl", "LOUDNESS" } }, BX + 8, BY + 248, 380, 130, blue)
  heading("BENDER", BX + 400, BY + 222, 494, violet)
  choices({ { "bd", { "OFF", "PIT", "VCF", "WAV", "SUB", "P+F", "P+W", "F+W" }, violet, 0, "GOES TO" } }, BX + 400, BY + 250, 494, 56)
  choices({ { "bi", { "0", "1", "2", "3" }, violet, 0, "INTERVAL" } }, BX + 400, BY + 318, 300, 56)
  choices({ { "sw", { "OFFSET", "DIRECT", "ENV 3", "OFF" }, pink, 0, "SUB WAVES" }, { "uw", { "OFF", "ON" }, orange, 0, "UPPER WAVES" } }, BX + 8, BY + 392, 700, 56)
end

function pages.tuning()
  choices({ { "keys", { "POLY 8X1", "QUAD 4X2", "DUO 2X4", "MONO 1X8" }, cyan, 0, "KEYB MODE: HOW MANY VOICES A KEY HAS" } }, BX + 8, BY + 8, 600, 58)
  choices({ { "detu", { "0", "3", "6", "9", "12", "FIFTH", "OCTAVE", "2 OCT" }, pink, 0, "DETUNE: THE SUB OSCILLATORS AND VOICES" } }, BX + 8, BY + 78, 886, 58)
  heading("SEMITONES OF EACH VOICE A KEY HAS: 12 IS 16', 24 IS 8'", BX + 8, BY + 148, 886, orange)
  local used = ({ 1, 2, 4, 8 })[now("keys") + 1] or 1
  for k = 1, 8 do fader("semi" .. k, BX + 8 + (k - 1) * 78, BY + 174, 74, 280, k <= used and orange or dim, tostring(k)) end
  row({ { "octave", "OCTAVE" }, { "tune", "TUNE" } }, BX + 646, BY + 176, 248, 130, green)
  row({ { "spread", "STEREO" } }, BX + 646, BY + 318, 124, 130, blue)
  choices({ { "speed", { "1.5", "3", "6" }, yellow, 0, "MHZ" } }, BX + 756, BY + 350, 140, 60)
end

local function choose(p)   -- another program: every value its own again
  for _, i in ipairs(param.list()) do if infoOf(i).follows and param.get(i) >= 0 then param.set(i, infoOf(i).default) end end
  param.set("program", p % 100)
end
function pages.programs()   -- T and a +: more than one voice a key
  local is, cw, ch = pick("program"), (BW - 16) / 5, (BH - 12) / 20
  for i = 0, 99 do
    local x, y, own = BX + 8 + (i // 20) * cw, BY + 6 + (i % 20) * ch, programs[i + 1]
    if tap(x, y, cw - 6, ch) then choose(i) end
    local on, none = i == is, own[2] == "EMPTY"
    if on then rect(x, y + 1, cw - 6, ch - 3, { colour = tint(cyan, 0.85), fill = true, glow = 6 }) end
    write(string.format("%02d", i), x + 6, y + ch / 2, 26, 2.5, on and night or tint(pink, none and 0.35 or 1), -1)
    write(own[2], x + 38, y + ch / 2, 66, 2, on and night or tint(white, none and 0.3 or 0.95), -1)
    if not none then write("T" .. own[1] .. (own[3] > 0 and "+" or " "), x + 104, y + ch / 2, cw - 116, 2, on and night or tint(own[3] > 0 and orange or violet, 1), 1) end
  end
end

function pages.play()
  row({ { "bend", "BENDER" }, { "mod", "MOD WHEEL" }, { "touch", "TOUCH" }, { "velocity", "VELOCITY" } }, BX + 8, BY + 8, 560, 160, red)
  write("MIDI CHANNEL", BX + 590, BY + 20, 300, 2, tint(blue, 1), -1)
  strip("channel", BX + 590, BY + 32, 300, 46, blue)
  write("THE LOWEST KEY", BX + 590, BY + 98, 300, 2, tint(orange, 1), -1)
  strip("note", BX + 590, BY + 110, 300, 46, orange)
  keyboard(BX + 8, BY + 184, BW - 16, BH - 196)
end

-- ---- the whole

local tabs = { { "panel", cyan }, { "digital", yellow }, { "tuning", orange }, { "programs", pink }, { "play", blue } }
function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  begin(w, h, W, H)
  heat = max(min(1, meter.get("out") * 1.5), heat * 0.9)
  sky(w, h, heat, { cyan, blue, violet, pink })
  title("PPG WAVE", 18, 34, 330, 7, heat)
  write("2.3, ITS OWN SOFTWARE INSIDE", 18, 72, 330, 2, tint(dim, 1), -1)

  local p, loading, own = pick("program"), meter.get("busy") > 0.5, 0
  for _, i in ipairs(param.list()) do if changed(i) then own = own + 1 end end
  if button("<", 366, 10, 56, 76, cyan) then choose(p + 99) end
  if button(">", 852, 10, 56, 76, cyan) then choose(p + 1) end
  box(428, 10, 418, 76, cyan, open == "programs")
  write(string.format("%02d", p), 440, 48, 92, 8, pink, -1, 6)
  write(loading and "MAKING ITS WAVES" or programs[p + 1][2] .. "  TABLE " .. programs[p + 1][1], 542, 38, 296, 3.5, loading and tint(white, 0.5) or white, -1, 4)
  write(own > 0 and own .. " CHANGED, TAP TO PICK A PROGRAM" or "TAP TO PICK A PROGRAM", 542, 70, 296, 2, tint(own > 0 and yellow or dim, 1), -1)
  if tap(428, 10, 418, 76) then open = open == "programs" and "panel" or "programs" end
  if own > 0 and button("RESET", 918, 10, 150, 36, yellow) then choose(p) end
  -- the eight voices: how loud each is, and how far its filter is open
  box(1080, 10, 546, 76, green, false)
  write("VOICES", 1092, 24, 90, 2, green, -1)
  for v = 1, 8 do
    local x, loud, corner = 1180 + (v - 1) * 55, meter.get("voice" .. v), meter.get("corner" .. v)
    write(tostring(v), x, 24, 46, 2, tint(white, loud > 0.01 and 1 or 0.4), 0)
    rect(x, 36, 46, 18, { colour = tint(green, 0.12), fill = true })
    rect(x, 36, 46 * loud, 18, { colour = tint(green, 0.95), fill = true, glow = loud > 0.01 and 4 or 0 })
    rect(x, 60, 46, 14, { colour = tint(violet, 0.12), fill = true })
    rect(x, 60, loud > 0.01 and 46 * corner or 0, 14, { colour = tint(violet, 0.95), fill = true })
  end
  write("LOUD", 1092, 45, 80, 2, tint(dim, 1), -1)
  write("FILTER", 1092, 67, 80, 2, tint(dim, 1), -1)

  landscape()
  scope(1, "OSC", TX, cyan)
  scope(2, "SUB", TX + 354, pink)
  local each = BW / #tabs
  for i, t in ipairs(tabs) do
    local x = BX + (i - 1) * each
    if tap(x, 98, each - 6, 42) then open = t[1] end
    box(x, 98, each - 6, 42, t[2], open == t[1])
    write(t[1], x + 4, 120, each - 14, 3, open == t[1] and white or t[2], 0, open == t[1] and 5 or 0)
    if open == t[1] then box(BX, BY, BW, BH, t[2], false) end
  end
  pages[open]()

  local y = 618
  box(14, y, 420, 114, violet, false)
  bar("level", 28, y + 10, 392, 94, green)
  box(444, y, 620, 114, orange, false)
  bar(touched and infoOf(touched).kind ~= "option" and touched or "cutoff", 458, y + 10, 592, 94, orange)
  readout(1074, y, 300, 114, cyan, "TURN SOMETHING")
  box(1384, y, 242, 114, green, false)
  ladder("out", "OUT", 1396, y + 24, 220, pink)
  write(loading and "ITS PROCESSOR RUNS FASTER NOW" or "6809 AT " .. ({ "1.5", "3", "6" })[pick("speed") + 1] .. " MHZ", 1396, y + 76, 220, 2, tint(loading and yellow or dim, 1), -1)
  scanlines(w, h)
end
