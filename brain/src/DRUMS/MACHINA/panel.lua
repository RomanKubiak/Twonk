-- MACHINA's front in the neon kit (src/CELLS/runtime/neon.lua; scripture/brain/cells/machina.md): sixteen pads on the
-- left, a track each, named after the drum on it and lit by its sound; a tap picks and plays it. On the right the
-- picked track: its drum, and three pages of eight knobs, as many of them at once as there is room for: the drum's
-- own, the effects, the way out. A tap on the drum's name opens the list of drums; KIT sets all sixteen tracks.

-- the drums, in the cell's order (Describe.hpp): name, knobs, and where they start
local drums = {
  { "GND SN", "PTCH DEC RAMP RDEC", { 64, 64, 0, 0 } }, { "GND NS", "DEC", { 48 } }, { "GND IM", "UP UVAL DOWN DVAL", { 32, 127, 32, 32 } },
  { "TRX BD", "PTCH DEC RAMP RDEC STRT NOIS HARM CLIP", { 58, 72, 20, 40, 32, 0, 0, 0 } },
  { "TRX SD", "PTCH DEC BUMP BENV SNAP TONE TUNE CLIP", { 64, 60, 24, 48, 24, 64, 64, 0 } },
  { "TRX XT", "PTCH DEC RAMP RDEC DAMP DIST DTYP", { 52, 60, 12, 48, 20, 0, 0 } },
  { "TRX CP", "CLPY TONE HARD RICH RATE ROOM RSIZ RTUN", { 64, 64, 0, 64, 64, 32, 64, 64 } },
  { "TRX RS", "PTCH DEC DIST", { 80, 40, 0 } },
  { "TRX CB", "PTCH DEC ENH DAMP TONE BUMP", { 64, 40, 20, 0, 64, 0 } },
  { "TRX CH", "GAP DEC HPF LPF MTAL", { 40, 24, 32, 100, 24 } },
  { "TRX OH", "GAP DEC HPF LPF MTAL", { 64, 40, 32, 100, 24 } },
  { "TRX CY", "RICH DEC TOP TTUN SIZE PEAK", { 64, 64, 64, 64, 64, 64 } },
  { "TRX MA", "ATT SUS REV DAMP RATL RTYP TONE HARD", { 0, 40, 32, 64, 0, 0, 64, 0 } },
  { "TRX CL", "PTCH DEC DUAL ENH TUNE CLIC", { 64, 40, 0, 32, 64, 0 } },
  { "TRX XC", "PTCH DEC RAMP RDEC DAMP DIST DTYP", { 64, 56, 8, 40, 16, 0, 0 } },
  { "TRX B2", "PTCH DEC RAMP HOLD TICK NOIS DIRT DIST", { 40, 72, 32, 32, 32, 0, 0, 0 } },
  { "EFM BD", "PTCH DEC RAMP RDEC MOD MFRQ MDEC MFB", { 36, 72, 32, 32, 40, 32, 48, 0 } },
  { "EFM SD", "PTCH DEC NOIS NDEC MOD MFRQ MDEC HPF", { 64, 56, 90, 52, 32, 64, 40, 20 } },
  { "EFM XT", "PTCH DEC RAMP RDEC MOD MFRQ MDEC CLIC", { 64, 64, 24, 40, 32, 48, 40, 0 } },
  { "EFM CP", "PTCH DEC CLPS CDEC MOD MFRQ MDEC HPF", { 90, 52, 32, 32, 110, 90, 90, 40 } },
  { "EFM RS", "PTCH DEC MOD HPF SNAR SPTC SDEC SMOD", { 80, 32, 40, 20, 40, 64, 40, 32 } },
  { "EFM CB", "PTCH DEC SNAP FB MOD MFRQ MDEC", { 72, 48, 32, 16, 40, 48, 48 } },
  { "EFM HH", "PTCH DEC TREM TFRQ MOD MFRQ MDEC FB", { 90, 24, 0, 0, 64, 64, 64, 0 } },
  { "EFM CY", "PTCH DEC FB HPF MOD MFRQ MDEC", { 80, 90, 32, 40, 64, 72, 90 } },
}
for _, d in ipairs(drums) do
  local names = {}
  for word in d[2]:gmatch("%S+") do names[#names + 1] = word end
  d.knobs = names
end
local numberOf = { OFF = 0 }
for i, d in ipairs(drums) do numberOf[d[1]] = i end

local effects = { "amd", "amf", "eqf", "eqg", "fltf", "fltw", "fltq", "srr" }
local routing = { "dist", "vol", "pan" }
local plain = { amd = 0, amf = 0, eqf = 64, eqg = 64, fltf = 0, fltw = 127, fltq = 0, srr = 0, dist = 0, vol = 127, pan = 0 }

-- the kits: a track is a drum, its knobs where they are not as they start, and its effects where they are not plain.
-- The first is the one the cell comes with.
local kits = {
  { "TRX ROOM" },
  { "FM GARAGE",
    { "EFM BD", { 30, 80, 48, 28, 24, 24, 40, 0 } }, { "EFM SD", { 60, 52, 100, 48, 40, 80, 32, 24 } }, { "EFM CP" }, { "EFM RS" },
    { "EFM HH", { 96, 16, 0, 0, 90, 70, 60, 0 }, { pan = 10 } }, { "EFM HH", { 96, 56, 0, 0, 90, 70, 80, 0 }, { pan = 10 } }, { "EFM CY", nil, { pan = -14 } }, { "EFM CB", nil, { pan = 18 } },
    { "EFM XT", { 40, 64, 24, 40, 24, 32, 40, 0 }, { pan = 20 } }, { "EFM XT", { 64, 60, 24, 40, 24, 32, 40, 0 } }, { "EFM XT", { 84, 56, 24, 40, 24, 32, 40, 0 }, { pan = -20 } }, { "EFM RS", { 100, 24, 90, 40, 0, 64, 32, 0 }, { pan = -24 } },
    { "TRX MA", nil, { pan = 24 } }, { "EFM BD", { 50, 60, 90, 20, 100, 40, 40, 60 }, { dist = 40 } }, { "EFM CB", { 40, 70, 0, 60, 90, 20, 70 }, { amd = 60, amf = 30 } }, { "EFM HH", { 60, 70, 80, 60, 110, 30, 90, 40 }, { fltf = 60 } } },
  { "BROKEN DAC",
    { "TRX BD", { 50, 76, 32, 36, 64, 0, 0, 40 }, { dist = 80 } }, { "TRX SD", { 58, 60, 40, 48, 40, 64, 64, 40 }, { srr = 40, eqf = 80, eqg = 90 } }, { "TRX CP", nil, { srr = 60 } }, { "GND IM", { 20, 127, 40, 60 }, { fltf = 70, fltq = 100 } },
    { "TRX CH", nil, { srr = 50, pan = 12 } }, { "TRX OH", nil, { srr = 50, pan = 12 } }, { "TRX CY", nil, { srr = 80, pan = -12 } }, { "TRX CB", nil, { srr = 90, amd = 60, amf = 50, pan = 20 } },
    { "TRX XT", { 20, 70, 30, 48, 20, 40, 60 }, { dist = 70, pan = 18 } }, { "TRX XT", { 48, 66, 30, 48, 20, 40, 60 }, { dist = 70 } }, { "TRX XT", { 74, 60, 30, 48, 20, 40, 60 }, { dist = 70, pan = -18 } }, { "GND SN", { 80, 52, 40, 32 }, { srr = 70 } },
    { "GND NS", { 36 }, { fltf = 90, srr = 30 } }, { "GND SN", { 20, 72, 24, 40 }, { dist = 96 } }, { "GND NS", { 60 }, { srr = 110, amd = 90, amf = 4 } }, { "EFM CY", nil, { srr = 100, pan = -20 } } },
  { "DEEP FILTER",
    { "TRX B2", { 32, 84, 32, 40, 24, 0, 0, 0 }, { fltw = 90 } }, { "EFM SD", nil, { fltw = 100, fltq = 40 } }, { "TRX CP", nil, { fltf = 60, fltw = 40, fltq = 40 } }, { "TRX RS", nil, { fltw = 96, fltq = 70 } },
    { "TRX CH", nil, { fltf = 90, pan = 10 } }, { "TRX OH", nil, { fltf = 88, fltq = 30, pan = 10 } }, { "TRX CY", nil, { fltf = 70, fltw = 46, pan = -14 } }, { "EFM CB", nil, { fltw = 84, fltq = 70, pan = 16 } },
    { "TRX XC", { 40, 60, 8, 40, 16, 0, 0 }, { pan = 20 } }, { "TRX XC", nil, {} }, { "TRX XC", { 88, 50, 8, 40, 16, 0, 0 }, { pan = -20 } }, { "TRX CL", nil, { pan = -24 } },
    { "TRX MA", nil, { fltf = 80, pan = 24 } }, { "GND SN", { 8, 80, 12, 40 }, {} }, { "GND NS", { 70 }, { fltf = 56, fltw = 20, fltq = 110 } }, { "EFM HH", nil, { fltf = 94, pan = 12 } } },
}

local picked, page, list, kitNow = 1, 1, false, nil
local glowing, heat = {}, 0
for t = 1, 16 do glowing[t] = 0 end

local function put(id, v) if param.get(id) ~= v then param.set(id, v) end end
local function load(t, name, knobs, fx)
  local d = drums[numberOf[name]]
  put("t" .. t .. ".model", numberOf[name])
  for k = 1, 8 do put("t" .. t .. ".s" .. k, knobs and knobs[k] or d[3][k] or 0) end
  if fx then for id, v in pairs(plain) do put("t" .. t .. "." .. id, fx[id] or v) end end
end
local function loadKit(n)
  kitNow = n
  if n == 1 then
    for t = 1, 16 do
      letGo("t" .. t .. ".model")
      for k = 1, 8 do letGo("t" .. t .. ".s" .. k) end
      for id in pairs(plain) do letGo("t" .. t .. "." .. id) end
    end
    return
  end
  for t = 1, 16 do local k = kits[n][t + 1] load(t, k[1], k[2], k[3] or {}) end
end
local function colourOf(model) return model == 0 and dim or model <= 3 and yellow or model <= 16 and cyan or pink end

function onDraw(w, h)
  heat = heat * 0.9
  for t = 1, 16 do
    local m = meter.get("t" .. t)
    if m > glowing[t] then glowing[t] = min(1, 0.3 + m * 1.4) heat = min(1, heat + 0.05) end
    if m <= 0.001 then glowing[t] = glowing[t] * 0.86 end
  end
  local H = max(250, min(560, 1100 * h / w))
  local W = max(1100, min(1700, H * w / h))
  begin(w, h, W, H)
  sky(w, h, heat, { cyan, pink, violet })

  -- the name and the kit
  local left = 400 + (W - 1100) * 0.25
  title("MACHINA", 16, 26, 180, 4, heat)
  box(204, 8, left - 204, 36, violet, kitNow ~= nil)
  write("KIT", 212, 17, 60, 2, tint(violet, 0.95), -1)
  write(kitNow and kits[kitNow][1] or "YOURS", 250, 27, left - 300, 2.5, white, 0)
  if tap(204, 8, (left - 204) / 2, 36) then loadKit(kitNow and (kitNow - 2) % #kits + 1 or #kits)
  elseif tap(204 + (left - 204) / 2, 8, (left - 204) / 2, 36) then loadKit(kitNow and kitNow % #kits + 1 or 1) end
  write("<", 206, 32, 20, 3, violet, 0)
  write(">", left - 24, 27, 20, 3, violet, 0)

  -- the pads
  local pw, ph = (left - 12) / 4, (H - 58) / 4
  for t = 1, 16 do
    local x, y = 12 + ((t - 1) % 4) * pw, 52 + ((t - 1) // 4) * ph
    local model, mine, g = pick("t" .. t .. ".model"), picked == t, glowing[t]
    local c = colourOf(model)
    if tap(x, y, pw, ph) then
      picked, list = t, false
      core.play(35 + t, 100)
    end
    rect(x + 2, y + 2, pw - 5, ph - 5, { colour = tint("#0c0a22", 0.85), fill = true })
    if g > 0.02 then rect(x + 2, y + 2, pw - 5, ph - 5, { colour = tint(c, 0.7 * g), fill = true, glow = 12 * g }) end
    rect(x + 2, y + 2, pw - 5, ph - 5, { colour = tint(mine and white or c, mine and 1 or 0.6), thick = mine and 3 or 1.5, glow = mine and 6 or 0 })
    write(tostring(t), x + 8, y + 13, 30, 2, tint(white, 0.7), -1)
    write(model == 0 and "OFF" or drums[model][1], x + 24, y + ph * 0.52, pw - 32, 3, model == 0 and dim or white, 0)
    rect(x + 8, y + ph - 10, (pw - 18) * shareOf("t" .. t .. ".vol"), 3, { colour = tint(c, 0.8), fill = true })
  end

  -- the picked track: its drum, over its pages
  local p, x0 = "t" .. picked .. ".", left + 14
  local room, model = W - x0 - 12, pick(p .. "model")
  local c = colourOf(model)
  local long = min(300, room * 0.34)
  box(x0, 8, long, 36, c, list)
  write("TRACK " .. picked, x0 + 8, 17, 90, 2, tint(c, 0.95), -1)
  write(model == 0 and "OFF" or drums[model][1], x0 + 90, 27, long - 130, 3, white, 0, 4)
  write(list and "X" or "#", x0 + long - 32, 26, 24, 3, c, 0)
  if tap(x0, 8, long, 36) then list = not list
  elseif list then
    -- the list of drums, over the knobs
    local across, bw, bh = 8, room / 8, (H - 62) / 4
    for i = 0, #drums do
      local col, row = i % across, i // across
      if i > 3 then col, row = (i - 4) % 8, i <= 16 and 1 + (i - 4) // 8 or 0 end
      if i > 16 then col, row = (i - 17) % 8, 3 end
      if i == 16 then col, row = 4, 2 end
      local bx, by, k = x0 + col * bw, 52 + row * bh, colourOf(i)
      local lit = i == model
      box(bx, by, bw - 4, bh - 5, k, lit)
      write(i == 0 and "OFF" or drums[i][1], bx + 4, by + bh / 2, bw - 12, 3, i == 0 and dim or white, 0)
      if tap(bx, by, bw - 4, bh - 5) then
        if i == 0 then put(p .. "model", 0) else load(picked, drums[i][1]) end
        list, kitNow = false, nil
        core.play(35 + picked, 100)
      end
    end
  end
  local pages = H >= 430 and 3 or 1
  if pages == 1 then
    for i, name in ipairs({ "DRUM", "EFFECTS", "OUT" }) do
      local bw = min(110, (room - long - 20) / 3)
      box(x0 + long + 10 + (i - 1) * bw, 8, bw - 5, 36, i == 1 and c or i == 2 and green or orange, page == i)
      write(name, x0 + long + 14 + (i - 1) * bw, 26, bw - 13, 2.5, white, 0)
      if tap(x0 + long + 10 + (i - 1) * bw, 8, bw - 5, 36) then page, list = i, false end
    end
  else
    readout(x0 + long + 10, 8, room - long - 10, 36, violet, "PICK A PAD, TURN A KNOB, TWO TAPS LET IT GO")
  end
  if not list then
    local tall, each = (H - 58) / pages, room / 8
    for i = 1, 3 do
      if pages == 3 or page == i then
        local y = 52 + (pages == 3 and (i - 1) * tall or 0)
        if i == 1 and model > 0 then
          for k, name in ipairs(drums[model].knobs) do dial(p .. "s" .. k, x0 + (k - 1) * each, y, each, tall - 6, c, name) end
        elseif i == 1 then write("NO DRUM ON THIS TRACK", x0, y + tall / 2, room, 3, dim, 0)
        elseif i == 2 then
          for k, id in ipairs(effects) do dial(p .. id, x0 + (k - 1) * each, y, each, tall - 6, k <= 2 and violet or k <= 4 and blue or k <= 7 and green or red) end
        else
          for k, id in ipairs(routing) do dial(p .. id, x0 + (k - 1) * each, y, each, tall - 6, k == 1 and red or orange) end
          choice(p .. "out", x0 + 3 * each + 6, y, each * 4 - 16, min(72, tall - 6), orange, { "MAIN", "C", "D", "E", "F" }, 0, "OUTPUT")
          dial("trim", x0 + 7 * each, y, each, tall - 6, yellow, "TRIM")
        end
      end
    end
  end
  if grab and grab.moved and grab.id ~= "trim" then kitNow = nil end
  scanlines(w, h)
end
