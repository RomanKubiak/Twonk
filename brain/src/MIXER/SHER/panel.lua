
-- SHER's panel: a Sherman-like filterbank's face, drawn whole (no panel.json; `presets` comes from
-- presets.lua, put in front of this; see scripture/brain/cells.md, "Panels" and cells/sher.md).
--
-- On the rack kit (src/CELLS/runtime/rack.lua): its strip, and its full view. From the top there: the edge with the
-- preset and the levels; the face, in the hardware's order; the foot, where the rest stands in sections. Two
-- quick taps put a knob back where a fresh cell has it. A switch goes the way it is tapped, a three-way one
-- back to the middle at a second tap.

local W, H = 1660, 740                -- what it is drawn in, scaled to fit
local open = false                    -- the list of presets
local chosen = 1                      -- the preset loaded last
local slate = "#5d5a68"

-- text centred on x, or from it (align "left"), or up to it ("right"); y its middle
local function text(t, x, y, size, c, align)
  local x0 = align == "left" and x or align == "right" and x - 300 or x - 150
  say(t, x0, y - size * 0.65, 300, size, c, align)
end
local function led(x, y, c, lit) rect(x - 6, y - 6, 12, 12, { colour = tint(c, 0.2 + 0.8 * lit), fill = true, glow = 9 * lit }) end
local function triangle(x, y, r, way, c)   -- way -1 up, 1 down
  for i = 0, 3 do rect(x - r * (1 - i / 4), y + way * r * i / 4 - r / 8, 2 * r * (1 - i / 4), r / 4 + 0.5, { colour = c, fill = true }) end
end
-- a toggle of two or three: its names over and under it, the way it stands lit. It goes the way it is tapped, a
-- three-way one back to the middle at a second tap
local function lever(id, x, y, names, c)
  local count = names[3] and 3 or 2
  local v = at(id)
  if tap(x - 44, y - 38, 88, 76) then
    local way = py < oy + y * s and 0 or count - 1
    if count == 3 and v == way then way = 1 elseif count == 2 and v == way then way = 1 - way end
    param.set(id, way)
    v, touched = way, id
  end
  rect(x - 13, y - 22, 26, 44, { colour = "#000000", fill = true, round = 13 })
  rect(x - 13, y - 22, 26, 44, { colour = slate, thick = 2, round = 13 })
  local ty = y + (v == 0 and -11 or v == count - 1 and 11 or 0)
  rect(x - 9, ty - 9, 18, 18, { colour = (count == 2 or v ~= 1) and c or white, fill = true, round = 5, glow = (count == 2 or v ~= 1) and 8 or 0 })
  text(names[1], x, y - 32, 12, v == 0 and white or grey)
  text(names[count], x, y + 32, 12, v == count - 1 and white or grey)
end
-- a key that goes on to its next choice, its name over it
local function key(id, name, x, y, w, h, c)
  local info, v = infoOf(id), at(id)
  if tap(x, y, w, h) then v = (v + 1) % (floor(info.max + 0.5) + 1) param.set(id, v) touched = id end
  text(name, x + w / 2, y + 7, 11.5, white)
  local shown = info.options and info.options[v + 1] or v > 0 and "ON" or "OFF"
  local lit = shown ~= "OFF"
  local ky, kh = y + 16, h - 20
  rect(x + 2, ky, w - 4, kh, { colour = lit and tint(c, 0.30) or "#15121d", fill = true, round = 3, glow = lit and 5 or 0 })
  rect(x + 2, ky, w - 4, kh, { colour = tint(c, lit and 1 or 0.45), thick = 1.5, round = 3 })
  if #shown * 12 > (w - 8) * s then text(shown, x + w / 2, ky + kh / 2, min(13, (w - 8) / max(3, #shown) * 1.5), lit and white or grey)
  else write(shown, x + 4, ky + kh / 2, w - 8, 2, lit and white or grey, 0) end
end

-- presets
local settings = nil
local skip = { gate = true, quality = true, power = true }   -- the machine's, not the sound's
local function load_(i)
  settings = settings or param.list()
  local p = presets[i][2]
  for _, id in ipairs(settings) do
    if not skip[id] then
      local v = p[id] or param.info(id).default
      if abs(param.get(id) - v) > 1e-5 then param.set(id, v) end
    end
  end
  chosen = i
end
local function changed(i)
  settings = settings or param.list()
  local p = presets[i or chosen][2]
  for _, id in ipairs(settings) do
    if not skip[id] and abs(param.get(id) - (p[id] or param.info(id).default)) > 0.002 * max(1, abs(param.get(id))) then return true end
  end
  return false
end
local edited, checked = true, false

-- a throw of the dice over the face, its output kept in hand
local function dice()
  local function any(id, a, b) param.set(id, a + (b - a) * math.random()) end
  any("input", 5, 9.5)
  for _, f in ipairs({ "f1", "f2" }) do
    any(f .. "_freq", 2, 8); any(f .. "_env", -0.8, 0.8); any(f .. "_reso", 2, 8.8)
    param.set(f .. "_lbh", ({ 0, 2.5, 5, 7.5, 10 })[math.random(5)]); any(f .. "_corr", 2, 8)
  end
  param.set("harm", math.random() < 0.6 and 0 or math.random(11))
  any("par_ser", 0, 10)
  param.set("fm", math.random() < 0.6 and 0 or 6 * math.random())
  param.set("am", math.random() < 0.7 and 0 or 6 * math.random())
  any("lfo_speed", 1, 8); param.set("lfo_depth", math.random() < 0.4 and 0 or -6 + 12 * math.random())
  for _, id in ipairs({ "adsr_a", "adsr_d", "adsr_r", "fol_a", "fol_r" }) do param.set(id, 6 * math.random() ^ 2) end
  any("adsr_s", -3, 4); any("fol_sens", -2, 4)
  param.set("mod_src", math.random(0, 1)); param.set("lfo_sync", math.random(0, 1)); param.set("fm_src_sh", math.random(0, 2))
  if pick("safety") == 0 then param.set("safety", 2) end
end

local function plain(label, x, y, w, h, c)   -- a key on the top edge
  local hit = tap(x, y, w, h)
  rect(x, y, w, h, { colour = hit and c or "#15121d", fill = true, round = 3 })
  rect(x, y, w, h, { colour = c, thick = 1.5, round = 3 })
  write(label, x + 2, y + h / 2, w - 4, 2.5, hit and coal or white, 0)
  return hit
end
local function check()
  if frame % 10 ~= 0 and checked then return end
  edited = changed()
  if edited and (frame % 30 == 0 or not checked) then   -- another of them put in from outside: the selector on the ear, a session
    for i = 1, #presets do if not changed(i) then chosen, edited = i, false break end end
  end
  checked = true
end
local function go(i) load_((i - 1) % #presets + 1) edited = false end
local function hertz() local hz = meter.get("hertz") return hz <= 0 and "-" or hz >= 1000 and string.format("%.2f KHZ", hz / 1000) or string.format("%.0f HZ", hz) end

local function top()
  logo("SHER", 20, 12, 190, 40, "split", hot, cyan)
  if plain("<", 236, 9, 50, 40, hot) then go(chosen - 1) end
  -- the window: the preset, a tap opens the list
  if tap(294, 9, 372, 40) then open = not open end
  check()
  lcd(300, 14, 360, 30, "ice", { string.format("%02d %s%s", chosen, presets[chosen][1]:upper(), edited and " *" or "") }, 3)
  triangle(644, open and 32 or 26, 7, open and -1 or 1, "#04243a")
  if plain(">", 674, 9, 50, 40, hot) then go(chosen + 1) end
  if plain("INIT", 736, 9, 76, 40, cyan) then go(1) end
  if plain("DICE", 820, 9, 76, 40, yellow) then dice() end
  -- where filter 1 stands, and what is being turned
  lcd(918, 14, 180, 30, "amber", { "F1 " .. hertz() }, 2.5)
  lcd(1124, 14, 316, 30, "amber", { touchedLine("TURN A KNOB") }, 2.5)
  ladder("in", "IN", 1462, 10, 190, cyan)
  ladder("out", "OUT", 1462, 33, 190, hot)
end

local function group(x1, x2, mid, n, c)   -- a filter's line, its number on it
  line(x1, 466, x2, 466, c, 2)
  rect(mid - 18, 454, 36, 24, { colour = c, fill = true, round = 12 })
  write(n, mid - 18, 466, 36, 3, coal, 0)
end
-- the filter shapes' little pictures: a low pass (1), a band pass (0), a high pass (-1)
local function slope(x, y, way)
  if way == 0 then path({ x - 8, y + 5, x, y - 5, x + 8, y + 5 }, grey, 2) return end
  path({ x - way * 8, y - 5, x, y - 5, x + way * 7, y + 5 }, grey, 2)
end

local function face()
  camo(233, 0, 58, 230, 420, hot, 1, 0.42)
  rect(56, 192, 122, 100, { colour = coal, fill = true, round = 10 })
  rect(56, 192, 122, 100, { colour = hot, thick = 3, round = 10 })
  write(tostring(chosen), 56, 242, 122, 11, hot, 0, 6)
  tag("DUAL FILTERBANK", 40, 312, 180, 14, white)
  lever("hi_eq", 268, 118, { "HI BOOST", "", "HI CUT" }, cyan)
  lever("sens_lim", 268, 212, { "SENSITRIG", "", "LIMIT" }, cyan)
  lever("transpose", 268, 306, { "+ OCTAVE", "", "+ QUINT" }, cyan)
  lever("track", 268, 400, { "TRACK", "", "TRACK LOW" }, yellow)

  local follower = at("mod_src") == 1
  local y1, r = 144, 25
  kn("input", 392, y1, 30, cyan, "INPUT")
  led(444, 88, red, meter.get("in") > 0.9 and 1 or 0)
  kn("fm", 392, 264, 22, cyan, "FM")
  -- the envelope, or the follower
  bracket(follower and "FOLLOWER" or "ADSR", 470, 64, 390, yellow)
  led(486, 100, orange, meter.get("gate"))
  led(846, 100, yellow, min(1, abs(meter.get("adsr"))))
  if follower then
    row({ "fol_a", "fol_sens", "fol_r" }, 560, 158, 104, 30, yellow, { "ATTACK", "SENS", "RELEASE" })
  else
    row({ "adsr_a", "adsr_d", "adsr_s", "adsr_r" }, 520, 158, 97, 30, yellow, { "A", "D", "S", "R" })
  end
  lever("mod_src", 550, 268, { "ADSR", "FOLLOW" }, yellow)
  text("MODULATES THE FILTERS", 606, 268, 12, grey, "left")
  -- the LFO
  bracket("LFO", 900, 64, 230, violet)
  led(1015, 100, violet, 1 - 2 * abs(meter.get("lfo") - 0.5))
  row({ "lfo_speed", "lfo_depth" }, 956, 158, 118, 30, violet)
  lever("ar_trig", 956, 268, { "LFO FREE", "AR TRIG" }, violet)
  kn("am", 1074, 264, 22, cyan, "AM")
  -- the second envelope and the way out
  local ar = at("ar_on") == 1
  bracket("AR", 1170, 64, 210, green)
  led(1275, 100, green, ar and meter.get("ar") or 0)
  row({ "ar_a", "ar_r" }, 1222, 158, 106, 30, green, { "A", "R" })
  if not ar then text("OFF", 1275, 124, 12, grey) end
  kn("par_ser", 1466, 150, 34, orange, "PAR <> SER")
  kn("byp_eff", 1586, 150, 34, white, "BYP <> EFF")
  flip("power", 1494, 246, 130, 44, green, "", { "OFF", "EFFECT ON" })

  local y = 384
  for i, f in ipairs({ { "f1", 396, 510, 616, 722, 828, cyan }, { "f2", 1094, 1208, 1314, 1420, 1526, hot } }) do
    local id, c = f[1], f[7]
    local locked = i == 2 and at("harm") > 0
    kn(id .. "_freq", f[2], y, 38, c, "FREQ " .. i)
    kn(id .. "_env", f[3], y, r, yellow, "ENV", locked and at("track") == 1)
    kn(id .. "_reso", f[4], y, r, orange, "RESO")
    kn(id .. "_lbh", f[5], y, r, white, "SHAPE")
    slope(f[5] - 42, y + 38, 1) slope(f[5], y - 74, 0) slope(f[5] + 42, y + 38, -1)
    kn(id .. "_corr", f[6], y, r, red, "-B / +LH")
  end
  kn("harm", 970, y, 38, green, "HARMONICS")
  group(352, 872, 616, "1", cyan)
  group(1040, 1572, 1314, "2", hot)
end

-- the foot's sections: title, colour, x, width
local function section(name, c, x, w)
  rect(x, 486, w, 248, { colour = "#120f1a", fill = true, round = 4 })
  rect(x, 486, w, 248, { colour = tint(c, 0.55), thick = 2, round = 4 })
  rect(x, 486, w, 19, { colour = c, fill = true, round = 4 })
  write(name, x, 496, w, 2, coal, 0)
end
local function small(x, w, list, c, off)
  local pitch = w / #list
  for i, k in ipairs(list) do kn(k[1], x + pitch * (i - 0.5), 554, 16, k[3] or c, k[2], off, pitch - 6) end
end
local function choicesOf(x, w, y, list, c)
  local pitch = w / #list
  for i, k in ipairs(list) do key(k[1], k[2], x + pitch * (i - 1) + 3, y, pitch - 6, 64, c) end
end
local function eqCurve(x, y, w, h)
  screen(x, y, w, h, green)
  local lo, mid, hi = param.get("eq_low"), param.get("eq_mid"), param.get("eq_hi")
  local fl, fh = log(param.get("eq_lof"), 2), log(param.get("eq_hif"), 2)
  local p = {}
  for i = 0, 30 do
    local f = 4.3 + i / 30 * 10
    local a, b = 1 / (1 + math.exp((f - fl) * 2.2)), 1 / (1 + math.exp((fh - f) * 2.2))
    p[#p + 1] = x + 4 + (w - 8) * i / 30
    p[#p + 1] = max(y + 3, min(y + h - 3, y + h * 0.36 - (lo * a + hi * b + mid * max(0, 1 - a - b)) / 36 * h * 0.86))
  end
  path(p, at("pre_eq") == 1 and green or grey, 2.5, at("pre_eq") == 1 and 6 or 0)
end
local function bar3(name, x, y, w, v, c)
  write(name, x, y + 6, 40, 2, white, -1)
  rect(x + 44, y, w - 44, 11, { colour = tint(c, 0.16), fill = true })
  v = min(1, abs(v))
  if v > 0.01 then rect(x + 44, y, (w - 44) * v, 11, { colour = c, fill = true, glow = 5 }) end
end

local function foot()
  local c = yellow
  section("TRIGGER", c, 8, 232)
  kn("trig", 52, 554, 16, c, "TRIG", false, 70)
  pad("gate", 100, 516, 130, 66, orange, "HIT")   -- both envelopes by hand, as long as it is held
  choicesOf(10, 228, 594, { { "audio_adsr", "AUDIO ADSR" }, { "audio_ar", "AUDIO AR" }, { "trig_src", "FROM" } }, c)
  choicesOf(10, 228, 664, { { "ar_on", "AR" }, { "adsr_fast", "ADSR FAST" }, { "ar_fast", "AR FAST" } }, c)
  c = cyan
  section("MOTION", c, 248, 222)
  small(250, 218, { { "a2spd", "A>SPEED" }, { "a2dep", "A>DEPTH" }, { "fol_focus", "FOCUS", yellow } }, c)
  choicesOf(250, 218, 594, { { "lfo_sync", "LFO SYNC" }, { "fol_src", "FOLLOWS" } }, c)
  bar3("ENV", 260, 674, 200, meter.get("adsr"), yellow)
  bar3("AR", 260, 693, 200, meter.get("ar"), green)
  bar3("LFO", 260, 712, 200, 1 - 2 * abs(meter.get("lfo") - 0.5), violet)
  c = violet
  section("FM + AM", c, 478, 168)
  small(480, 164, { { "fm_sc", "FM SC" }, { "am_sc", "AM SC" } }, c)
  choicesOf(480, 164, 594, { { "fm_src", "FM FROM" }, { "am_src", "AM FROM" } }, c)
  choicesOf(480, 164, 664, { { "fm_src_sh", "FM WAVE" } }, c)
  c = orange
  section("CHARACTER", c, 654, 306)
  small(656, 302, { { "noise", "NOISE" }, { "hum", "HUM" }, { "fm_bleed", "FM BLEED" }, { "asym", "ASYM" } }, c, at("character") ~= 3)
  keys("character", 660, 616, 102, 54, c, { "CLEAN", "MEASURED", "AGED", "CUSTOM" }, "", 2)
  kn("lfo_bleed", 910, 662, 18, c, "LFO BLEED")
  c = green
  section("PRE EQ", c, 968, 306)
  small(970, 302, { { "eq_low", "LOW" }, { "eq_mid", "MID" }, { "eq_hi", "HIGH" }, { "eq_lof", "LO FREQ" }, { "eq_hif", "HI FREQ" } }, c, at("pre_eq") == 0)
  key("pre_eq", "EQ", 972, 594, 76, 134, c)
  eqCurve(1054, 610, 212, 114)
  c = hot
  section("OUT", c, 1282, 370)
  small(1284, 366, { { "trim", "TRIM" }, { "out1_main", "1>MAIN" }, { "wet", "WET" }, { "output", "OUTPUT" }, { "width", "WIDTH" }, { "ceiling", "CEILING" } }, white)
  choicesOf(1284, 366, 594, { { "source", "SOURCE" }, { "outputs", "OUTPUTS" }, { "safety", "SAFETY" } }, c)
  choicesOf(1284, 366, 664, { { "curve", "BYP EFF CURVE" }, { "quality", "QUALITY" } }, c)
end

local function list()
  local columns, rows = 8, 12
  local tw, th = (W - 24) / columns, 672 / rows
  for i, p in ipairs(presets) do
    local x, y = 12 + floor((i - 1) / rows) * tw, 64 + (i - 1) % rows * th
    if tap(x, y, tw, th) then go(i) open = false end
    local lit = i == chosen
    rect(x + 3, y + 3, tw - 6, th - 6, { colour = lit and hot or "#15121d", fill = true, round = 3, glow = lit and 8 or 0 })
    rect(x + 3, y + 3, tw - 6, th - 6, { colour = lit and white or tint(violet, 0.6), thick = 1.5, round = 3 })
    text(string.format("%02d", i), x + 14, y + th * 0.5, 13, lit and coal or cyan, "left")
    text(p[1], x + 40, y + th * 0.5, 14.5, lit and coal or white, "left")
  end
end

function onDraw(w, h)
  begin(w, h, W, H)
  plate(H, hot, "none")
  local was = open
  top()
  if was then list() else face() foot() end
end

function onRack(w, h)
  front(w, h, hot, "foot", function()
    camo(233, 0, 0, 440, 226, hot, 1, 0.44)
    logo("SHER", 24, 26, 290, 76, "split", hot, cyan)
    check()
    lcd(32, 122, 330, 44, "ice", { string.format("%02d %s%s", chosen, presets[chosen][1]:upper(), edited and " *" or "") }, 3)
    if plain("<", 25, 182, 76, 40, hot) then go(chosen - 1) end
    if plain(">", 109, 182, 76, 40, hot) then go(chosen + 1) end
    if plain("DICE", 193, 182, 84, 40, yellow) then dice() end
    flip("power", 285, 182, 84, 40, green, "")
    pad("gate", 398, 34, 116, 84, orange, "HIT")
    led(456, 142, orange, meter.get("gate"))
    lcd(405, 168, 102, 44, "amber", { "F1", hertz() }, 2)
    row({ "f1_freq", "f1_reso" }, 580, 126, 98, 35, cyan)
    kn("harm", 780, 126, 35, green)
    row({ "f2_freq", "f2_reso" }, 880, 126, 98, 35, hot)
    row({ "fm", "lfo_speed", "lfo_depth" }, 1082, 126, 98, 33, violet)
    row({ "input", "output", "byp_eff" }, 1384, 126, 98, 33, white)
  end)
end
