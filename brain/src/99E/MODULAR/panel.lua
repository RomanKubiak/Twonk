-- The 99€ page, drawn whole with the neon kit (src/CELLS/runtime/neon.lua): modules side by side, cables over them. A
-- module draws itself in its own coordinates, HP wide and MH high. Up to four rows of them; one is as high as the page
-- (ZOOM 1X), the rest is reached by the bars, or by pushing an empty part of a panel. See scripture/brain/cells/modular.md.

hands.one = true   -- cables, modules and the page itself are dragged here
local H, MH, HP, HEAD, BAR = 1000, 880, 34.8, 62, 34
local W = 2000
local pi, exp = math.pi, math.exp
local colourOf = { audio = pink, cv = cyan, gate = yellow, trigger = orange, clock = green }

-- the modules, in the order of the cell's list (Rack.hpp): an output's number is its module's place here and its own
local list = { "co1", "co2", "mc1", "mc2", "mu1", "mu2", "mu3", "mu4", "io1", "cm1", "bx1", "bx2",
  "vf1", "vo1", "lf1", "va1", "ad1", "mx1", "vo2", "vo3", "vf2", "ad2", "ad3", "lf2", "va2", "va3", "mx2", "fl1", "fl2", "sc1", "sc2", "dc1", "dc2", "bd1", "bd2", "fv1", "fv2", "ba1",
  "en1", "bo1", "mi1", "wo1", "en2", "bo2", "mi2", "wo2", "ow1", "ow2", "ow3", "ow4", "ow5", "ow6", "ow7", "ow8",
  "sq1", "jg1", "cl1", "wc1", "om1", "sq2", "jg2", "cl2", "wc2", "om2" }
local EACH = 16
local function px2(x) return (x - 193) * 1.94 end   -- COLLIDE 4 as measured in its manual's drawing
local function py2(y) return (y - 323) * 1.94 end
-- a jack: { id, name, x, y, kind }; `outs` in the cell's order
local kinds = {
  co = { name = "COLLIDE 4", hp = 20, colour = pink, about = "QUADRATURE SPECTRAL COMPUTER",
    ins = { { "ping", "PING", px2(214), py2(671), "trigger" }, { "cvgain", "GAIN", px2(249), py2(671), "cv" }, { "cvcentre", "CNTR", px2(285), py2(671), "cv" }, { "cvwidth", "WIDTH", px2(320), py2(671), "cv" },
      { "voct", "V/OCT", px2(355), py2(671), "cv" }, { "cvefm", "EFM", px2(391), py2(671), "cv" }, { "cvofm", "0FM", px2(426), py2(671), "audio" }, { "cvtc", "TC", px2(461), py2(671), "cv" },
      { "minus", "IN-", px2(214), py2(718), "audio" }, { "plus", "IN+", px2(249), py2(718), "audio" }, { "cvres", "RES", px2(285), py2(718), "cv" },
      { "x", "X", px2(355), py2(718), "audio" }, { "y", "Y", px2(391), py2(718), "audio" }, { "i", "I", px2(426), py2(718), "audio" }, { "q", "Q", px2(461), py2(718), "audio" } },
    outs = { { "mon", "MON", px2(320), py2(718), "audio" }, { "oi", "I", px2(496), py2(503), "audio" }, { "oq", "Q", px2(531), py2(503), "audio" }, { "ox", "X'", px2(496), py2(575), "audio" }, { "oy", "Y'", px2(531), py2(575), "audio" },
      { "diff", "X'-Y'", px2(496), py2(647), "audio" }, { "sum", "X'+Y'", px2(531), py2(647), "audio" }, { "mag", "MAG", px2(496), py2(718), "cv" }, { "phase", "PHASE", px2(531), py2(718), "cv" } } },
  mc = { name = "MIDI > CV", hp = 8, colour = cyan, ins = {}, outs = {} },
  mu = { name = "MULT", hp = 4, colour = violet, ins = { { "a", "IN A", 70, 110, "cv" }, { "b", "IN B", 70, 500, "cv" } }, outs = {} },
  io = { name = "AUDIO I/O", hp = 10, colour = green, ins = {}, outs = {} },
  cm = { name = "CV > MIDI", hp = 8, colour = orange, ins = {}, outs = {} },
  ba = { name = "BABY 10", hp = 14, colour = green,
    ins = { { "clock", "CLOCK", 14 * HP * 0.25, 652, "clock" }, { "reset", "RESET", 14 * HP * 0.75, 652, "trigger" } },
    outs = { { "cv", "CV", 14 * HP * 0.2, 758, "cv" }, { "gate", "GATE", 14 * HP * 0.45, 758, "gate" }, { "trig", "TRIG", 14 * HP * 0.68, 758, "trigger" }, { "eoc", "EOC", 14 * HP * 0.88, 758, "trigger" } } },
}
for row, r in ipairs({ { "cv", "CV", "cv" }, { "gate", "GATE", "gate" }, { "vel", "VEL", "cv" } }) do
  for i = 1, 4 do
    kinds.mc.outs[#kinds.mc.outs + 1] = { r[1] .. i, r[2] .. i, 35 + (i - 1) * 69, 506 + (row - 1) * 88, r[3] }
    kinds.cm.ins[#kinds.cm.ins + 1] = { r[1] .. i, r[2] .. i, 35 + (i - 1) * 69, 590 + (row - 1) * 92, r[3] }
  end
end
for i, o in ipairs({ { "mod", "MOD", "cv" }, { "clock", "CLOCK", "clock" }, { "reset", "RESET", "trigger" }, { "run", "RUN", "gate" } }) do
  kinds.mc.outs[#kinds.mc.outs + 1] = { o[1], o[2], 35 + (i - 1) * 69, 770, o[3] }
end
for i = 1, 6 do
  local a = i < 4
  kinds.mu.outs[i] = { (a and "a" or "b") .. (a and i or i - 3), (a and "A" or "B") .. (a and i or i - 3), 70, a and 110 + i * 92 or 500 + (i - 3) * 92, "cv" }
end
local ioRow = function(i) return i <= 4 and 104 + (i - 1) * 92 or 498 + (i - 5) * 92 end
for i, l in ipairs({ "a", "b", "c", "d" }) do
  kinds.io.outs[i] = { l, l:upper(), 312, ioRow(i), "audio" }
  kinds.io.ins[i * 2 - 1] = { "o" .. i .. "l", "L", 232, ioRow(i + 4), "audio" }
  kinds.io.ins[i * 2] = { "o" .. i .. "r", "R", 312, ioRow(i + 4), "audio" }
end
-- BXR, as measured on its maker's photograph of the panel
local function px3(x) return (x - 507) * 0.536 end
local function py3(y) return (y - 143) * 0.539 end
kinds.bx = { name = "BXR", hp = 14, colour = yellow,
  ins = { { "cvpitch", "PITCH", px3(807), py3(1165), "cv" }, { "cvshape", "SHAPE", px3(962), py3(1165), "cv" }, { "cvblend", "BLEND", px3(1115), py3(1165), "cv" },
    { "cvarg", "ARG", px3(655), py3(1375), "cv" }, { "cvfunc", "FUNC", px3(808), py3(1375), "cv" }, { "cvdist", "DIST", px3(963), py3(1375), "cv" },
    { "in1", "IN 1", px3(655), py3(1585), "audio" }, { "in2", "IN 2", px3(963), py3(1585), "audio" } },
  outs = { { "g1", "1", px3(1117), py3(1375), "trigger" }, { "g2", "2", px3(1270), py3(1375), "trigger" }, { "osc", "OSC", px3(1117), py3(1585), "audio" }, { "out", "OUT", px3(1270), py3(1585), "audio" } } }
-- the Faust modules (src/99E/MODULAR/faust): inputs on one line, outputs under them
local function lineOf(w, y, all)
  for i, j in ipairs(all) do all[i] = { j[1], j[2], w * (i - 0.5) / #all, y, j[3] } end
  return all
end
local function faust(name, hp, colour, ins, outs)
  return { name = name, hp = hp, colour = colour, written = "faust", ins = lineOf(hp * HP, 634, ins), outs = lineOf(hp * HP, 760, outs) }
end
kinds.vo = faust("VCO", 10, cyan, { { "voct", "V/OCT", "cv" }, { "fmin", "FM", "cv" }, { "pwmin", "PWM", "cv" }, { "sync", "SYNC", "audio" } },
  { { "saw", "SAW", "audio" }, { "pulse", "PULSE", "audio" }, { "tri", "TRI", "audio" }, { "sine", "SINE", "audio" }, { "sub", "SUB", "audio" } })
kinds.vf = faust("VCF", 10, yellow, { { "in", "IN", "audio" }, { "voct", "V/OCT", "cv" }, { "fm1in", "FM 1", "cv" }, { "fm2in", "FM 2", "cv" }, { "resin", "RES", "cv" } },
  { { "lp24", "LP 24", "audio" }, { "lp12", "LP 12", "audio" }, { "bp", "BP", "audio" }, { "hp", "HP", "audio" } })
kinds.fl = faust("FILTERS", 10, blue, { { "in", "IN", "audio" }, { "voct", "V/OCT", "cv" }, { "fm1in", "FM 1", "cv" }, { "fm2in", "FM 2", "cv" }, { "resin", "RES", "cv" } },
  { { "out", "OUT", "audio" }, { "bp", "BP", "audio" }, { "hp", "HP", "audio" }, { "notch", "NOTCH", "audio" } })
kinds.sc = { name = "SCOPE", hp = 22, colour = cyan, ins = lineOf(22 * HP * 0.36, 780, { { "in1", "CH 1", "audio" }, { "in2", "CH 2", "audio" }, { "ext", "EXT", "trigger" } }), outs = {} }
kinds.dc = { name = "DECAY", hp = 14, colour = green, ins = lineOf(14 * HP, 652, { { "closer", "CLOSER", "cv" }, { "refill", "REFILL", "trigger" }, { "clicks", "CLICKS", "audio" } }), outs = {} }
for i, o in ipairs({ { "click", "CLICK", "trigger" }, { "cv", "CV", "cv" }, { "p1", "LSM", "gate" }, { "p2", "LMS", "gate" }, { "p3", "MLS", "gate" }, { "p4", "MSL", "gate" }, { "p5", "SLM", "gate" }, { "p6", "SML", "gate" },
  { "d1", "1ST", "trigger" }, { "d2", "2ND", "trigger" }, { "d3", "3RD", "trigger" }, { "left", "LEFT", "cv" } }) do
  local six = i > 2 and i < 9   -- the patterns below, the rest above
  local n = six and i - 2 or i > 8 and i - 6 or i
  kinds.dc.outs[i] = { o[1], o[2], 14 * HP * (n - 0.5) / 6, six and 816 or 734, o[3] }
end
kinds.ad = faust("ADSR", 8, green, { { "gate", "GATE", "gate" }, { "retrig", "RETRIG", "trigger" } }, { { "env", "ENV", "cv" }, { "inv", "-ENV", "cv" } })
kinds.lf = faust("LFO", 8, violet, { { "ratein", "RATE", "cv" }, { "reset", "RESET", "trigger" } }, {})
for i, o in ipairs({ { "sine", "SINE", "cv" }, { "tri", "TRI", "cv" }, { "saw", "SAW", "cv" }, { "square", "SQUARE", "gate" }, { "sh", "S&H", "cv" }, { "noise", "NOISE", "audio" } }) do
  kinds.lf.outs[i] = { o[1], o[2], 8 * HP * ((i - 1) % 3 + 0.5) / 3, i < 4 and 682 or 772, o[3] }
end
for _, j in ipairs(kinds.lf.ins) do j[4] = 590 end
kinds.va = faust("VCA", 8, pink, { { "in", "IN", "audio" }, { "cv", "CV", "cv" }, { "vel", "VEL", "cv" } }, { { "out", "OUT", "audio" } })
kinds.mx = faust("MIXER", 8, orange, { { "in1", "IN 1", "audio" }, { "in2", "IN 2", "audio" }, { "in3", "IN 3", "audio" }, { "in4", "IN 4", "audio" } }, { { "out", "OUT", "audio" }, { "inv", "-OUT", "audio" } })
kinds.bd = faust("BBD", 14, blue, { { "cv1", "CV 1", "cv" }, { "cv2in", "CV 2", "cv" }, { "in1", "IN", "audio" }, { "in2", "IN", "audio" }, { "clkin", "CLK IN", "clock" }, { "fbin", "FB IN", "audio" } },
  { { "clk", "CLK", "clock" }, { "cv", "CV", "cv" }, { "bbd", "BBD", "audio" }, { "out", "MIX", "audio" } })
kinds.fv = { name = "FV-1", hp = 14, colour = green, ins = {}, outs = {} }
for i = 1, 4 do kinds.fv.ins[i] = { "cv" .. i, "CV " .. i, 14 * HP * (i - 0.5) / 4, 604, "cv" } end
for i = 1, 2 do
  kinds.fv.ins[4 + i] = { "in" .. i, "IN " .. i, 14 * HP * (i - 0.5) / 4, 790, "audio" }
  kinds.fv.outs[i] = { "out" .. i, "OUT " .. i, 14 * HP * (i + 1.5) / 4, 790, "audio" }
end
kinds.ow = { name = "FROM A FOLDER", hp = 10, colour = white, ins = {}, outs = {} }
own = {}                               -- the modules that are folders (Own.hpp): each slot a kind of its own, filled in further down
for n = 1, 8 do
  own["ow" .. n] = { name = "MODULE", hp = 10, colour = cyan, written = "own", ins = {}, outs = {} }
  for i = 1, 8 do own["ow" .. n].ins[i], own["ow" .. n].outs[i] = { "i" .. i, "IN " .. i, 0, 0, "audio" }, { "o" .. i, "OUT " .. i, 0, 0, "audio" } end
end
local function kindOf(id) return own[id] or kinds[id:sub(1, 2)] end

-- after the Wiard 300 series: blue, and with a face of their own (further down)
do
  local X, blue300 = { 55, 148, 243, 336 }, "#2f8cff"
  local function wiard(name, model, top, each, rows)   -- rows of up to four: { "i" or "o", id, label, kind, dy }
    local k = { name = name, hp = 12, colour = blue300, wiard = model, top = top, ins = {}, outs = {} }
    local at = {}
    for r, row in ipairs(rows) do for c = 1, 4 do local j = row[c] if j then at[j[2]] = { j[2], j[3], X[c], top + (r - 1) * each + (j[5] or 0), j[4], row.joined } end end end
    return k, at
  end
  local function take(k, at, ins, outs)
    for id in ins:gmatch("%S+") do k.ins[#k.ins + 1] = at[id] end
    for id in outs:gmatch("%S+") do k.outs[#k.outs + 1] = at[id] end
    return k
  end
  local k, at = wiard("ENVELATOR", "GR-331", 556, 62, {
    { { "i", "amod1", "AMOD", "cv" }, { "o", "pos1", "OUT+", "cv", 31 }, { "i", "amod2", "AMOD", "cv" }, { "o", "pos2", "OUT+", "cv", 31 } },
    { { "i", "dmod1", "DMOD", "cv" }, false, { "i", "dmod2", "DMOD", "cv" } },
    { { "o", "sqr1", "SQR", "gate" }, { "o", "neg1", "OUT-", "cv" }, { "o", "sqr2", "SQR", "gate" }, { "o", "neg2", "OUT-", "cv" } },
    { { "i", "gate1", "GATE", "gate" }, { "o", "end1", "END", "trigger" }, { "i", "gate2", "GATE", "gate" }, { "o", "end2", "END", "trigger" } },
    { { "i", "mix1", "MIX 1", "cv" }, { "i", "mix2", "MIX 2", "cv" }, { "i", "mixmodin", "MIXMOD", "cv" }, { "o", "mixout", "ADSR", "cv" } } })
  kinds.en = take(k, at, "amod1 dmod1 gate1 amod2 dmod2 gate2 mix1 mix2 mixmodin", "pos1 neg1 sqr1 end1 pos2 neg2 sqr2 end2 mixout")
  local function both(rows)   -- two columns, twice, and the multiple under them
    local all = {}
    for i, r in ipairs(rows) do all[i] = {} for n = 1, 2 do for c = 1, 2 do local j = r[c] all[i][2 * n - 2 + c] = { j[1], j[2] .. n, j[3], j[4] } end end end
    all[#all + 1] = { { "i", "mult", "IN", "cv" }, { "o", "mu1", "OUT", "cv" }, { "o", "mu2", "OUT", "cv" }, { "o", "mu3", "OUT", "cv" }, joined = true }
    return all
  end
  k, at = wiard("BORG FILTERS", "GR-352", 556, 62, both({ { { "i", "fc", "FC", "cv" }, { "o", "tri", "TRI", "audio" } }, { { "i", "key", "KEY", "cv" }, { "o", "saw", "SAW", "audio" } },
    { { "i", "mod", "MOD", "cv" }, { "o", "sqr", "SQR", "audio" } }, { { "i", "in", "IN", "audio" }, { "o", "out", "OUT", "audio" } } }))
  kinds.bo = take(k, at, "fc1 key1 mod1 in1 fc2 key2 mod2 in2 mult", "tri1 saw1 sqr1 out1 tri2 saw2 sqr2 out2 mu1 mu2 mu3")
  k, at = wiard("MIXOLATOR", "GR-361", 556, 62, both({ { { "i", "ix1", "X1", "audio" }, { "o", "xp", "X+", "audio" } }, { { "i", "ix2", "X2", "audio" }, { "o", "xn", "X-", "audio" } },
    { { "i", "iy", "Y", "audio" }, { "o", "yp", "Y+", "audio" } }, { { "i", "iz", "ZMOD", "cv" }, { "o", "yn", "Y-", "audio" } } }))
  kinds.mi = take(k, at, "ix11 ix21 iy1 iz1 ix12 ix22 iy2 iz2 mult", "xp1 xn1 yp1 yn1 xp2 xn2 yp2 yn2 mu1 mu2 mu3")
  local all = {}
  for i, r in ipairs({ { { "i", "rate", "RATE", "cv" }, { "o", "out", "OUT", "audio" } }, { { "i", "clock", "CLOCK", "clock" }, { "o", "lfo", "LFO", "clock" } }, { { "i", "dist", "DIST", "cv" }, { "o", "step", "STEP", "cv" } },
    { { "o", "smcv", "SMOOTH", "cv" }, { "o", "smt", "S.TONE", "audio" } }, { { "o", "wocv", "WOGGLE", "cv" }, { "o", "wot", "W.TONE", "audio" } } }) do
    all[i] = {}
    for n = 1, 2 do for c = 1, 2 do all[i][2 * n - 2 + c] = { r[c][1], r[c][2] .. n, r[c][3], r[c][4] } end end
  end
  all[6] = { false, { "o", "ch3", "CHILD 3", "audio" }, { "o", "ch4", "CHILD 4", "audio" } }
  k, at = wiard("WOGGLE BUG", "GR-371", 506, 60, all)
  kinds.wo = take(k, at, "rate1 clock1 rate2 clock2 dist1 dist2", "out1 lfo1 step1 smcv1 smt1 wocv1 wot1 out2 lfo2 step2 smcv2 smt2 wocv2 wot2 ch3 ch4")
  local multiple = { { "i", "mult", "IN", "cv" }, { "o", "mu1", "OUT", "cv" }, { "o", "mu2", "OUT", "cv" }, { "o", "mu3", "OUT", "cv" }, joined = true }
  k, at = wiard("SEQUANTIZER", "GR-321", 506, 60, { { false, false, false, { "o", "raw", "10V", "cv" } },
    { { "i", "step", "STEP", "clock" }, { "o", "g1", "GATE1", "gate" }, { "o", "g5", "GATE5", "gate" }, { "o", "quant", "QUANT", "cv" } },
    { { "i", "rst", "RST", "trigger" }, { "o", "g2", "GATE2", "gate" }, { "o", "g6", "GATE6", "gate" }, { "i", "up", "OCT+", "gate" } },
    { { "i", "sld", "SLD", "gate" }, { "o", "g3", "GATE3", "gate" }, { "o", "g7", "GATE7", "gate" }, { "i", "down", "OCT-", "gate" } },
    { { "i", "sel", "SEL", "cv" }, { "o", "g4", "GATE4", "gate" }, { "o", "g8", "GATE8", "gate" }, { "i", "trans", "TRANS", "cv" } }, multiple })
  kinds.sq = take(k, at, "step rst sld sel up down trans mult", "raw quant g1 g2 g3 g4 g5 g6 g7 g8 mu1 mu2 mu3")
  k, at = wiard("JAG", "311C", 556, 62, {
    { { "i", "gatein", "GATE", "gate" }, { "o", "gate", "GATE", "gate" }, { "o", "sine", "SINE", "cv" }, { "o", "cosine", "COSINE", "cv" } },
    { { "o", "xo", "X", "cv" }, { "i", "jx", "JAG X", "cv" }, { "o", "yo", "Y", "cv" }, { "i", "jy", "JAG Y", "cv" } },
    { { "o", "j1", "1", "cv" }, { "o", "j2", "2", "cv" }, { "o", "j3", "3", "cv" }, { "o", "j4", "4", "cv" } },
    { { "o", "j5", "5", "cv" }, { "o", "j6", "6", "cv" }, { "o", "j7", "7", "cv" }, { "o", "j8", "8", "cv" } },
    { false, { "o", "dome", "DOME", "cv" }, { "o", "edge", "EDGE", "cv" } } })
  kinds.jg = take(k, at, "gatein jx jy", "gate sine cosine xo yo j1 j2 j3 j4 j5 j6 j7 j8 dome edge")
  k, at = wiard("CLASSIC VCO", "GR-341", 506, 60, { { false, false, false, { "o", "rand", "RAND", "cv" } },
    { { "i", "oct", "1V/OCT", "cv" }, { "o", "sine", "SINE", "audio" }, { "o", "pul", "PULSE", "audio" }, { "i", "vca1", "VCA1", "audio" } },
    { { "i", "fc", "FC", "cv" }, { "o", "tri", "TRI", "audio" }, { "i", "ipwm", "PWM", "cv" }, { "i", "vca2", "VCA2", "audio" } },
    { { "i", "ifc1", "FC1", "cv" }, { "o", "saw", "SAW", "audio" }, { "o", "ar", "AR ENV", "cv" }, { "i", "vcaenv", "VCA ENV", "cv" } },
    { { "i", "ilin", "LIN", "audio" }, { "i", "isync", "SYNCH", "audio" }, { "i", "gate", "GATE", "gate" }, { "o", "out", "VCA OUT", "audio" } }, multiple })
  kinds.cl = take(k, at, "oct fc ifc1 ilin isync ipwm gate vca1 vca2 vcaenv mult", "sine tri saw pul rand ar out mu1 mu2 mu3")
  k, at = wiard("WAVEFORM CITY", "GR-342", 556, 62, {
    { { "i", "oct", "1V/OCT", "cv" }, { "o", "sine", "SINE", "audio" }, { "i", "wsin", "WS IN", "audio" }, { "o", "ws", "WS OUT", "audio" } },
    { { "i", "fc", "FC", "cv" }, { "o", "tri", "TRI", "audio" }, { "i", "wavenv", "WAV ENV", "cv" }, { "i", "vca", "VCA", "audio" } },
    { { "i", "ifc1", "FC1", "cv" }, { "o", "saw", "SAW", "audio" }, { "o", "ar", "AR ENV", "cv" }, { "i", "vcaenv", "VCA ENV", "cv" } },
    { { "i", "ilin", "LIN", "audio" }, { "i", "isync", "SYNCH", "audio" }, { "i", "gate", "GATE", "gate" }, { "o", "out", "VCA OUT", "audio" } }, multiple })
  kinds.wc = take(k, at, "oct fc ifc1 ilin isync wsin wavenv vca vcaenv gate mult", "sine tri saw ws ar out mu1 mu2 mu3")
  k, at = wiard("OMNI FILTER", "GR-351", 556, 62, {
    { { "i", "in1", "IN 1", "audio" }, { "i", "oct", "1V/OCT", "cv" }, { "i", "iqm", "Q MOD", "cv" }, { "i", "imode", "MODE", "cv" } },
    { { "i", "in2", "IN 2", "audio" }, { "i", "fc1", "FC 1", "cv" }, false, { "o", "out", "OUT", "audio" } },
    { { "i", "in3", "IN 3", "audio" }, { "i", "fc2", "FC 2", "cv" }, false, { "o", "out2", "OUT 2", "audio" } },
    { { "i", "in4", "IN 4", "audio" }, { "i", "ilin", "LINEAR", "audio" }, false, { "o", "db12", "12 DB", "audio" } }, multiple })
  kinds.om = take(k, at, "in1 in2 in3 in4 oct fc1 fc2 ilin iqm imode mult", "out out2 db12 mu1 mu2 mu3")
end
-- every jack by its name, every output by its number
local jacks, outputs, codeOf = {}, {}, {}
for m, id in ipairs(list) do
  local k = kindOf(id)
  k.places = (k.places or 0) + 1
  for _, j in ipairs(k.ins) do jacks[id .. "." .. j[1]] = { id = id .. "." .. j[1], module = id, def = j, param = id .. "." .. j[1] .. ".from" } end
  for o, j in ipairs(k.outs) do
    local jack = { id = id .. "." .. j[1], module = id, def = j, out = true, code = 1 + (m - 1) * EACH + o - 1, bright = 0 }
    jacks[jack.id], outputs[jack.code], codeOf[jack.id] = jack, jack, jack.code
  end
end
local function short(id) local k, n = kindOf(id), id:sub(3) return k.places == 1 and k.name or k.name .. " " .. n end
local function nameJack(j) return short(j.module) .. "  " .. (j.out and "" or "TO ") .. j.def[2] end
function nameOf(id)
  local slot, n = id:match("^(ow%d)%.k(%d+)$")
  local mine = slot and own[slot].info and own[slot].info.knobs[tonumber(n)]
  if mine then return own[slot].name .. "  " .. mine.id end
  local info = infoOf(id)
  return (info.group or "") .. "  " .. info.label
end

local scroll, cables, keysOpen = 0, 1, false
local rise, zoom, rail, listAt = 0, 1, nil, 0   -- how far down; how large; the scroll bar held; how far down a list is
local RAIL = 40                        -- a scroll bar's width: for a finger
local pull, sel, shift, poke, pan = nil, nil, nil, nil, nil   -- a plug in hand; a jack tapped; a module dragged; a field tapped; the row pushed
local menu, sure, sureAt = nil, nil, -1000   -- what lies over the page; what wants a second tap
local said, saidAt = "", -1000
local placed, spots = {}, {}
local lastX, lastY = 0, 0
local function say(text) said, saidAt = text, frame end
local function twice(what)
  if sure == what and frame - sureAt < 150 then sure = nil return true end
  sure, sureAt = what, frame
  return false
end
local function asking(what) return sure == what and frame - sureAt < 150 end

local function here(id) return param.get(id .. ".at") > 0.5 end
local function from(jack) return outputs[floor(param.get(jack.param) + 0.5)] end
-- the rows: a module's place is 25 * (its row - 1) + its number in the row, from 1
local ROWS, EACHROW, GAP = 4, 25, 14
local HALF = MH / (2 * MH + GAP)       -- the zoom that has two rows in sight
local rows, seek = {}, nil             -- rows of { id, w, x, y, r, i }; a module to bring into sight
local function look()                  -- as the values have them, rows with nothing in them left out
  local by = {}
  for i, id in ipairs(list) do
    local at = param.get(id .. ".at")
    if at > 0.5 then
      local r = max(1, min(ROWS, floor((at - 1) / EACHROW) + 1))
      by[r] = by[r] or {}
      table.insert(by[r], { id = id, at = at + i * 0.001, w = kindOf(id).hp * HP })
    end
  end
  rows = {}
  for r = 1, ROWS do
    if by[r] then
      table.sort(by[r], function(a, b) return a.at < b.at end)
      rows[#rows + 1] = by[r]
      local x = 0
      for i, m in ipairs(by[r]) do m.r, m.i, m.x, m.y = #rows, i, x, (#rows - 1) * (MH + GAP) x = x + m.w + 4 end
      by[r].long = x
    end
  end
end
local function arrange()               -- the rows as they are now, into the values
  local r = 0
  for _, row in ipairs(rows) do
    if #row > 0 then
      for i, m in ipairs(row) do
        local at = r * EACHROW + i
        if param.get(m.id .. ".at") ~= at then param.set(m.id .. ".at", at) end
      end
      r = r + 1
    end
  end
end
local function find(id) for _, row in ipairs(rows) do for i, m in ipairs(row) do if m.id == id then return row, i, m end end end end
local function put(id, r, i)           -- module `id` before what is the i-th of row r now, or in a new row after the last
  local row, was, m = find(id)
  if not row then return end
  if rows[r] and rows[r] ~= row and #rows[r] >= EACHROW then say("NO MORE THAN " .. EACHROW .. " IN A ROW") return end
  if rows[r] == row and was < i then i = i - 1 end
  table.remove(row, was)
  if not rows[r] then rows[r] = {} end
  table.insert(rows[r], max(1, min(#rows[r] + 1, i)), m)
  arrange()
  seek = id
end
local function step(id, by)            -- one to the left or right, and from the end of a row into the next
  local row, i, m = find(id)
  if not row then return end
  local r = m.r
  if i + by >= 1 and i + by <= #row then put(id, r, by > 0 and i + 2 or i - 1)
  elseif by < 0 and rows[r - 1] then put(id, r - 1, #rows[r - 1] + 1)
  elseif by > 0 and rows[r + 1] then put(id, r + 1, 1) end
end
local function plug(out, into)
  if not into or not out then return end
  param.set(into.param, out.code)
  say(short(out.module) .. " " .. out.def[2] .. " > " .. short(into.module) .. " " .. into.def[2])
end
local function unplug(into) param.set(into.param, 0) end
local function add(id)                -- at the end of the last row, or in a new one when that is full
  local last, m = rows[#rows], { id = id, w = kindOf(id).hp * HP }
  if last and #rows < ROWS and (last.long + m.w) * (H - HEAD - 8) / MH > W - 16 then last = nil end
  if not last then last = {} rows[#rows + 1] = last end
  if #last >= EACHROW then for _, row in ipairs(rows) do if #row < EACHROW then last = row break end end end
  last[#last + 1] = m
  arrange()
  seek = id
end
local function remove(id)
  for _, p in ipairs(param.list()) do if p:sub(1, #id + 1) == id .. "." then letGo(p) end end
  for _, j in pairs(jacks) do
    if not j.out then local o = from(j) if o and o.module == id then unplug(j) end end
  end
  sel, touched = nil, nil
end

-- patches: the factory's and the user's
local mineList, mineVersion = {}, -1
local naming = nil
for _, p in ipairs(factory) do
  p.values = {}
  for id, v in p[3]:gmatch("([%w%.]+)=(%S+)") do
    if v:match("^%a") then p.values[id .. ".from"] = codeOf[v] else p.values[id] = tonumber(v) end
  end
end
local function refresh()
  if mine.version() ~= mineVersion then mineVersion, mineList = mine.version(), mine.list() end
end
local aside = { note = true, velocity = true }
for _, id in ipairs(param.list()) do if id:sub(1, 6) == "faust." then aside[id] = true end end
local function load(values, name)
  for _, id in ipairs(param.list()) do
    if not aside[id] then
      local info = infoOf(id)
      local v = max(info.min, min(info.max, values[id] or info.default))
      if param.get(id) ~= v then param.set(id, v) end
    end
  end
  sel, touched, scroll, rise = nil, nil, 0, 0
  say(name)
end
local function save(name)
  local values = {}
  for _, id in ipairs(param.list()) do
    local v = param.get(id)
    if not aside[id] and abs(v - infoOf(id).default) > 1e-6 then values[id] = v end
  end
  say(mine.save(name, values) and "SAVED: " .. name or "IT COULD NOT BE SAVED")
end

-- what a value of the core's can be, looked up twice a second
local lists = {}
local function options(id)
  local l = lists[id]
  if not l or frame - l.at > 30 then l = { at = frame, all = core.choices(id) } lists[id] = l end
  return l.all
end
local function coreName(id)
  local v = floor((core.get(id) or 0) + 0.5)
  for _, o in ipairs(options(id)) do if o[1] == v then return o[2] end end
  return v == 0 and "-" or "GONE"
end

-- ---- what the modules are made of -------------------------------------------------------------------
local disc = "  XXXXX  \n XXXXXXX \nXXXXXXXXX\nXXXXXXXXX\nXXXXXXXXX\nXXXXXXXXX\nXXXXXXXXX\n XXXXXXX \n  XXXXX  "
local ring = "  XXXXX  \n X     X \nX       X\nX       X\nX       X\nX       X\nX       X\n X     X \n  XXXXX  "
local hole = " XXX \nXXXXX\nXXXXX\nXXXXX\n XXX "
local cap = "    XXXXXXX    \n  XXXXXXXXXXX  \n XXXXXXXXXXXXX \n XXXXXXXXXXXXX \nXXXXXXXXXXXXXXX\nXXXXXXXXXXXXXXX\nXXXXXXXXXXXXXXX\nXXXXXXXXXXXXXXX\nXXXXXXXXXXXXXXX\nXXXXXXXXXXXXXXX\nXXXXXXXXXXXXXXX\n XXXXXXXXXXXXX \n XXXXXXXXXXXXX \n  XXXXXXXXXXX  \n    XXXXXXX    "
local rim = "    XXXXXXX    \n  XX       XX  \n X           X \n X           X \nX             X\nX             X\nX             X\nX             X\nX             X\nX             X\nX             X\n X           X \n X           X \n  XX       XX  \n    XXXXXXX    "
local function pixels(rows, n, x, y, r, colour, glow)   -- n by n of them round x, y
  draw.pixels(rows, ox + (x - r) * s, oy + (y - r) * s, 2 * r * s / n, { colour = colour, glow = (glow or 0) * s })
end
-- a knob on a panel: its name over it, its value under it
local function turn(id, x, y, r, c, name, middle)
  seize(id, x - r * 1.3, y - r * 1.3, r * 2.6, r * 2.6)
  local own = held(id)
  if own then local dx, dy = dragged() if dx then place(id, grab.value + (dx - dy) / 320) end end
  local info, t = infoOf(id), shareOf(id)
  local zero = middle or not ranges[id] and info.min < 0 and -info.min / (info.max - info.min) or 0
  pixels(cap, 15, x, y, r, "#15122e")
  pixels(rim, 15, x, y, r, tint(c, own and 1 or 0.8), own and 5 or 0)
  local p = r / 7
  for i = 0, 14 do
    local where = i / 14
    local angle, lit = rad(-150 + 300 * where), where >= min(zero, t) - 0.036 and where <= max(zero, t) + 0.036
    rect(x + sin(angle) * r * 1.32 - p / 2, y - cos(angle) * r * 1.32 - p / 2, p, p, { colour = tint(lit and c or dim, lit and 1 or 0.35), fill = true })
  end
  local angle = rad(-150 + 300 * t)
  for i = 2, 6, 2 do rect(x + sin(angle) * i * p - p * 0.7, y - cos(angle) * i * p - p * 0.7, p * 1.4, p * 1.4, { colour = white, fill = true }) end
  if name then
    write(name, x - 66, y - r * 1.32 - 14, 132, 2, tint(white, 0.85), 0)
    write(param.text(id), x - 66, y + r * 1.32 + 12, 132, 2, own and white or c, 0)
  end
end
-- a value in a box: dragged, or a tap on its right half for one up, its left for one down
local function field(id, x, y, w, h, c, name, alpha)
  local a, mineNow = alpha or 1, held(id)
  if tap(x, y, w, h) then
    touched = id
    grab = { id = id, x = px, y = py, value = shareOf(id), moved = false }
    poke = { id = id, by = over(x, y, w / 2, h) and -1 or 1 }
    mineNow = true
  end
  if mineNow then
    local dx, dy = dragged()
    if dx then poke = nil place(id, grab.value + (dx - dy) / 260) end
  end
  rect(x, y, w, h, { colour = tint("#0c0a22", 0.85), fill = true })
  rect(x, y, w, h, { colour = tint(c, (mineNow and 1 or 0.45) * a), thick = 1.5 })
  write(name, x + 4, y + 12, w - 8, 2, tint(c, 0.9 * a), 0)
  write(param.text(id), x + 4, y + h - 14, w - 8, 2, tint(white, a), 0)
end
local function poked()   -- let go without a drag
  if down or not poke then return end
  local info = infoOf(poke.id)
  local v, wrap = param.get(poke.id) + poke.by, info.kind == "option"
  if v > info.max then v = wrap and info.min or info.max elseif v < info.min then v = wrap and info.max or info.min end
  if info.max - info.min > 1.5 or wrap then param.set(poke.id, floor(v + 0.5)) end
  poke = nil
end
-- a value of the core's, picked from a list over the page
local function picker(id, title, x, y, w, h, c)
  if tap(x, y, w, h) then touched = false listAt = 0 menu = { kind = "pick", id = id, title = title, c = c } end
  local set = (core.get(id) or 0) > 0.5
  rect(x, y, w, h, { colour = tint(set and c or "#0c0a22", set and 0.22 or 0.85), fill = true })
  rect(x, y, w, h, { colour = tint(c, set and 1 or 0.5), thick = 1.5 })
  write(title, x + 4, y + 12, w - 8, 2, tint(c, 0.9), 0)
  write(set and coreName(id) or "TAP TO PICK", x + 4, y + h - 14, w - 8, 2, tint(white, set and 1 or 0.6), 0)
end
local function lamp(v) return v >= 0 and red or blue, min(1, abs(v) / 5) end
local function jackAt(j)   -- in its module's coordinates
  local d, x, y = j.def, j.def[3], j.def[4]
  local c = colourOf[d[5]]
  local wanted = pull and (pull.from and not j.out or pull.into and j.out) or sel and sel.out ~= j.out
  local blink = wanted and frame % 30 < 18
  if j.out then rect(x - 31, y - 41, 62, 66, { colour = tint(c, 0.16), fill = true }) end   -- outputs on a plate, as on the panel
  write(d[2], x - 33, y - 31, 66, 2, tint(white, 0.9), 0)
  pixels(disc, 9, x, y, 19, "#1c1938")
  pixels(ring, 9, x, y, 19, tint((blink or sel == j) and white or c, (blink or sel == j) and 1 or 0.85), (blink or sel == j) and 6 or 0)
  local v = j.out and meter.get(j.id) or 0
  local hue, much = lamp(v)
  pixels(hole, 5, x, y, 9, "#04040a")
  if much > 0.02 then pixels(hole, 5, x, y, 9, tint(hue, much), 5 * much) end
end

local bodies = {}
function bodies.co(id, w)
  local function k(name) return id .. "." .. name end
  write("QUADRATURE SPECTRAL COMPUTER", 20, 54, w - 40, 2, tint(white, 0.7), 0)
  -- the signal's way through it, from left to right
  line(px2(231), py2(456), px2(302), py2(456), tint(pink, 0.35), 2) line(px2(373), py2(456), px2(502), py2(456), tint(cyan, 0.30), 2)
  local level, hot = min(1, meter.get(k("level")) / 5), meter.get(k("over")) > 0.5
  rect(px2(231) - 15, py2(384) - 9, 30, 30, { colour = hot and red or tint(white, 0.08 + 0.9 * sqrt(level)), fill = true, glow = hot and 14 or 10 * level })
  write("LEVEL", px2(231) - 40, py2(384) - 26, 80, 2, tint(white, 0.85), 0)
  for i, t in ipairs({ { "track", "FILTER", "FREE", "TRACK", yellow }, { "osc", "OSC", "LOW", "AUDIO", cyan }, { "tcr", "TIME", "LOW", "AUDIO", green }, { "hilbert", "X / Y", "X = Y", "90 DEG", violet } }) do
    switch(k(t[1]), t[2], px2(231 + 71 * i) - 60, py2(384) - 28, 120, 54, t[5], t[3], t[4])
  end
  local r1, r2, r3 = py2(456), py2(527), py2(599)
  turn(k("pre"), px2(231), r1, 31, pink, "PREAMP") turn(k("centre"), px2(302), r1, 31, yellow, "CENTRE") turn(k("coarse"), px2(373), r1, 31, cyan, "COARSE") turn(k("tc"), px2(443), r1, 31, green, "TIME CONST.")
  turn(k("gain"), px2(231), r2, 31, pink, "FILTER GAIN") turn(k("width"), px2(302), r2, 31, yellow, "WIDTH") turn(k("fine"), px2(373), r2, 31, cyan, "FINE") turn(k("symm"), px2(443), r2, 31, cyan, "SYMM.")
  turn(k("gainmod"), px2(231), r3, 31, pink, "GAIN MOD.") turn(k("res"), px2(302), r3, 31, yellow, "RESONANCE") turn(k("efm"), px2(373), r3, 31, cyan, "EXP. FM") turn(k("ofm"), px2(443), r3, 31, cyan, "0FM")
  -- where X' and Y' point
  local x, y, h = px2(513) - 58, py2(425), 104
  rect(x, y, 116, h, { colour = "#05050f", fill = true })
  line(x, y + h / 2, x + 116, y + h / 2, tint(violet, 0.35), 1) line(x + 58, y, x + 58, y + h, tint(violet, 0.35), 1)
  local a, b = max(-1, min(1, meter.get(k("ox")) / 6)), max(-1, min(1, meter.get(k("oy")) / 6))
  line(x + 58, y + h / 2, x + 58 + a * 54, y + h / 2 - b * 48, violet, 2, 5)
  rect(x + 54 + a * 54, y + h / 2 - 4 - b * 48, 8, 8, { colour = white, fill = true, glow = 6 })
  rect(x, y, 116, h, { colour = tint(violet, 0.7), thick = 1.5 })
  write("JORANALOGUE X HAINBACH", 20, 842, w - 40, 2, tint(white, 0.55), 0)
end
function bodies.mc(id, w)
  local function k(name) return id .. "." .. name end
  local mode = pick(k("mode"))
  local picks = mode >= 4 and 1 or 0.35
  field(k("mode"), 8, 44, w - 16, 52, cyan, "MODE")
  local a, b, each = 8, w / 2 + 3, w / 2 - 11
  field(k("channel"), a, 102, each, 52, cyan, "CHANNEL") field(k("division"), b, 102, each, 52, green, "CLOCK")
  field(k("ref"), a, 160, each, 52, cyan, "0 V IS") field(k("bend"), b, 160, each, 52, cyan, "BEND")
  field(k("volts"), a, 218, each, 52, yellow, "GATE") field(k("retrig"), b, 218, each, 52, yellow, "RETRIG")
  field(k("cc"), a, 276, each, 52, cyan, "MOD IS") field(k("glide"), b, 276, each, 52, cyan, "GLIDE")
  for i = 1, 4 do field(k("n" .. i), i % 2 == 1 and a or b, i < 3 and 334 or 392, each, 52, violet, mode == 5 and "CV " .. i .. " IS" or "DRUM " .. i, picks) end
end
function bodies.mu(id, w)
  for _, y in ipairs({ 110, 500 }) do line(w / 2, y + 20, w / 2, y + 276, tint(violet, 0.5), 2) end
  local own = from(jacks[id .. ".b"])
  line(118, 110, 118, 500, tint(violet, own and 0.12 or 0.6), 2) line(w / 2 + 19, 110, 118, 110, tint(violet, own and 0.12 or 0.6), 2) line(w / 2 + 19, 500, 118, 500, tint(violet, own and 0.12 or 0.6), 2)
end
function bodies.io(id, w)
  write("FROM THE MIXER", 10, 52, 200, 2, tint(green, 0.9), -1)
  for i, l in ipairs({ "a", "b", "c", "d" }) do
    local y = ioRow(i)
    picker("e99.in." .. l .. ".sc.track", "IN " .. l:upper(), 10, y - 28, 190, 54, green)
    turn(id .. ".g" .. l, 244, y, 23, green)
    write(param.text(id .. ".g" .. l), 206, y + 40, 76, 2, green, 0)
  end
  rect(8, 440, w - 16, 2, { colour = tint(green, 0.4), fill = true })
  write("TO THE MIXER", 10, 452, 200, 2, tint(green, 0.9), -1)
  for i = 1, 4 do
    local y = ioRow(i + 4)
    turn(id .. ".g" .. i, 42, y, 23, pink)
    write(param.text(id .. ".g" .. i), 6, y + 40, 74, 2, pink, 0)
    switch(id .. ".dc" .. i, "OUT " .. i, 82, y - 28, 104, 46, pink, "AC", "DC")
    local t = max(0, min(1, 1 + log(max(meter.get(id .. ".p" .. i), 1e-5), 10) / 3))
    for n = 0, 9 do rect(82 + n * 10.4, y + 24, 8, 8, { colour = tint(n > 8 and red or n > 6 and yellow or green, (n + 0.5) / 10 <= t and 1 or 0.15), fill = true }) end
  end
end
function bodies.ba(id, w)
  local function k(name) return id .. "." .. name end
  turn(k("clock"), w * 0.5, 126, 29, cyan, "CLOCK")

  write("STEPS", 8, 212, w - 16, 2, tint(green, 0.9), 0)
  local stepW, playing = (w - 16) / 5, floor(meter.get(k("step")) + 0.5)
  for i = 1, 10 do
    local column, row = (i - 1) % 5, (i - 1) // 5
    local x, y = 8 + column * stepW, 240 + row * 164
    rect(x + 3, y - 8, stepW - 10, 130, { colour = tint(green, i == playing and 0.4 or 0.12), fill = true })
    if i == playing then rect(x + 3, y - 8, stepW - 10, 130, { colour = green, thick = 2, glow = 8 }) end
    turn(k("step" .. i), x + stepW * 0.5 - 2, y + 48, 24, green, tostring(i))
  end
  write("OWN CLOCK WITHOUT A CABLE", 8, 556, w - 16, 2, tint(white, 0.55), 0)
end
function bodies.cm(id, w)
  local function k(name) return id .. "." .. name end
  picker("e99.midi.dest", "PLAYS", 8, 44, w - 16, 54, orange)
  local a, b, each, control = 8, w / 2 + 3, w / 2 - 11, pick(k("mode")) == 1
  field(k("mode"), a, 106, each, 54, orange, "SENDS") field(k("spread"), b, 106, each, 54, orange, "CHANNELS")
  local ch = floor((core.get("e99.midi.channel") or 1) + 0.5)
  if tap(a, 168, w - 16, 54) then touched = false core.set("e99.midi.channel", max(1, min(16, ch + (over(a, 168, w / 2, 54) and -1 or 1)))) end
  rect(a, 168, w - 16, 54, { colour = tint("#0c0a22", 0.85), fill = true }) rect(a, 168, w - 16, 54, { colour = tint(orange, 0.5), thick = 1.5 })
  write("FIRST CHANNEL", a, 180, w - 16, 2, tint(orange, 0.9), 0) write("-   " .. ch .. "   +", a, 206, w - 16, 2, white, 0)
  field(k("ref"), a, 230, each, 54, orange, "0 V IS", control and 0.35 or 1) field(k("velocity"), b, 230, each, 54, orange, "VELOCITY", control and 0.35 or 1)
  for i = 1, 4 do field(k("c" .. i), i % 2 == 1 and a or b, i < 3 and 292 or 354, each, 54, violet, "CV " .. i .. " IS", control and 1 or 0.35) end
  write(control and "GATES ARE NOT NEEDED" or "A GATE PLAYS THE CV BESIDE IT", 8, 440, w - 16, 2, tint(white, 0.6), 0)
end

do
-- a selector: its names round it, the one it stands on lit; tapped, or turned
local function selector(id, x, y, names, title)
  local n = #names
  local at = min(n, floor(shareOf(id) * n) + 1)
  write(title, x - 70, 48, 140, 2.5, white, 0)
  for i, t in ipairs(names) do
    local tx, ty = x + t[2], y + t[3]
    if tap(tx - 32, ty - 11, 64, 22) then param.set(id, (i - 0.5) / n) touched = id at = i end
    write(t[1], tx - 46, ty, 92, 2, i == at and yellow or tint(white, 0.65), 0, i == at and 5 or 0)
  end
  turn(id, x, y, 40, yellow)
end
local arguments = { { "A", -40, 78 }, { "B", -76, 42 }, { "A+B", -88, -6 }, { "A-B", -66, -56 }, { "B-A", 0, -76 }, { "A*B/10", 70, -60 }, { "√(A²+B²)", 99, -16 }, { "A/|B|", 88, 40 }, { "10A/|B|", 54, 78 } }
local functions = { { "LN(|X|)", -48, 78 }, { "√|X|", -80, 6 }, { "X", -50, -64 }, { "X²", 50, -64 }, { "/100", 88, 6 }, { "-DX/DT", 54, 78 } }
function bodies.bx(id, w)
  local function k(name) return id .. "." .. name end
  selector(k("arg"), px3(735), py3(430), arguments, "ARGUMENT")
  selector(k("func"), px3(1190), py3(430), functions, "FUNCTION")
  write("-DX/DT", px3(1190) + 82 - 34, py3(430) - 10, 68, 2, min(6, floor(shareOf(k("func")) * 6) + 1) == 5 and yellow or tint(white, 0.65), 0)
  local own = pick(k("src")) == 1
  local l, m, r = px3(625), px3(962), px3(1297)
  turn(k("lvl1"), l, py3(735), 29, pink, "IN 1 LVL") turn(k("shape"), m, py3(735), 29, cyan, "OSC SHAPE") turn(k("dist"), r, py3(735), 29, red, "DISTORTION")
  if own then turn(k("pitch"), l, py3(1050), 29, cyan, "OSC PITCH") else turn(k("lvl2"), l, py3(1050), 29, pink, "IN 2 LVL") end
  turn(k("blend"), r, py3(1050), 29, green, "DRY / WET")
  switch(k("src"), "B IS", px3(807) - 34, 428, 78, 52, cyan, "IN 2", "OSC")
  switch(k("rate"), "OSC", px3(1115) - 46, 428, 78, 52, cyan, "LFO", "AUDIO")
  switch(k("swap"), "SWAP", px3(808) - 39, py3(1585) - 28, 78, 54, violet, "1 IS A", "1 IS B")
  line(px3(655) + 20, py3(1585), px3(808) - 39, py3(1585), tint(violet, 0.6), 2) line(px3(808) + 39, py3(1585), px3(963) - 20, py3(1585), tint(violet, 0.6), 2)
  write("GEIGER GATES", px3(1117) - 34, py3(1375) - 58, 150, 2, tint(orange, 0.9), 0)
  for i = 1, 2 do   -- their lamps
    local hot = meter.get(k("l" .. i)) > 0.5
    rect(px3(1117 + 153 * (i - 1)) + 18, py3(1375) - 37, 11, 11, { colour = tint(red, hot and 1 or 0.18), fill = true, glow = hot and 12 or 0 })
  end
  write("AI SYNTHESIS  AI250", 20, 842, w - 40, 2, tint(white, 0.55), 0)
end
end

-- the subtractive synth's: what each does is drawn in a window between its knobs and its jacks
local function window(x, y, w, h, c, f)   -- f(0 to 1) is -1 to 1
  rect(x, y, w, h, { colour = "#05050f", fill = true })
  line(x, y + h / 2, x + w, y + h / 2, tint(c, 0.25), 1)
  local to = {}
  for i = 0, 72 do
    to[2 * i + 1] = ox + (x + 4 + (w - 8) * i / 72) * s
    to[2 * i + 2] = oy + (y + h / 2 - max(-1, min(1, f(i / 72))) * (h / 2 - 8)) * s
  end
  draw.path(to, { colour = c, thick = 2 * s, glow = 3 * s })
  rect(x, y, w, h, { colour = tint(c, 0.6), thick = 1.5 })
end
local models = { "moog24", "moog12", "diode", "korglp", "korghp", "oberheim" }   -- of FILTERS, each a program of its own
local function program(id) return "faust." .. (id:sub(1, 2) == "fl" and models[pick(id .. ".model") + 1] or id:sub(1, 2)) end
local function whose(id, w)   -- whose program plays: the one built in, or a file of the user's
  local v, c = program(id), kindOf(id).colour
  local said = param.text(v)
  local yours = said ~= "FAUST"
  if yours and tap(8, 822, w - 16, 50) then touched = false param.set(v, param.get(v) > 0.5 and 0 or 1) end
  if yours then rect(8, 826, w - 16, 42, { colour = tint(c, 0.5), thick = 1.5 }) end
  if yours then write(said, 12, 847, w - 24, 2, white, 0) end
end
function bodies.vo(id, w)
  local function k(name) return id .. "." .. name end
  field(k("range"), 8, 62, w / 2 - 11, 50, cyan, "RANGE") field(k("fmmode"), w / 2 + 3, 62, w / 2 - 11, 50, cyan, "FM IS")
  turn(k("tune"), w * 0.32, 200, 42, cyan, "TUNE") turn(k("fine"), w * 0.77, 200, 31, cyan, "FINE")
  turn(k("pw"), w / 6, 352, 29, violet, "WIDTH") turn(k("pwm"), w / 2, 352, 29, violet, "PWM") turn(k("fm"), w * 5 / 6, 352, 29, pink, "FM")
  local pw = param.get(k("pw"))
  window(14, 440, w - 28, 116, cyan, function(t)
    local n = min(3, floor(t * 4)) local x = t * 4 - n
    if n == 0 then return (2 * x - 1) * 0.9 elseif n == 1 then return x < max(0.02, min(0.98, pw)) and 0.9 or -0.9 elseif n == 2 then return (1 - 4 * abs(x - 0.5)) * 0.9 end
    return -cos(2 * pi * x) * 0.9
  end)
  whose(id, w)
end
function bodies.vf(id, w)
  local function k(name) return id .. "." .. name end
  turn(k("cutoff"), w * 0.32, 142, 46, yellow, "CUTOFF") turn(k("res"), w * 0.77, 142, 34, yellow, "RESONANCE")
  turn(k("fm1"), w / 6, 312, 29, green, "FM 1") turn(k("fm2"), w / 2, 312, 29, green, "FM 2") turn(k("drive"), w * 5 / 6, 312, 29, red, "DRIVE")
  local cut, fb = 10 * param.get(k("cutoff")), 5 * param.get(k("res"))
  window(14, 412, w - 28, 144, yellow, function(t)   -- LP 24, 16 Hz to 16 kHz, +24 to -48 dB
    local f = 2 ^ (10 * t - cut)
    -- (1 + jf)^4 + k
    local a, b = 1 - f * f, 2 * f
    local re, im = a * a - b * b + fb, 2 * a * b
    return (20 * log(max(1e-6, (1 + 0.3 * fb) / max(1e-3, sqrt(re * re + im * im))), 10) + 12) / 36
  end)
  whose(id, w)
end
do   -- (a block each: a Lua file has room for 200 locals)
-- what each model of FILTERS lets through at f times its cutoff, r its resonance: the linear part of its equations
local function over1(re, im) local d = re * re + im * im return re / d, -im / d end
local function times(a, b, c, d) return a * c - b * d, a * d + b * c end
local responses = {
  function(f, r) local a, b = 1 - f * f, 2 * f a, b = a * a - b * b + 3.98 * r, 2 * a * b return over1(a, b) end,
  function(f, r)   -- two poles and an all-pass, all in the loop
    local a, b = times(1 - f * f, 2 * f, 1, f)
    local re, im = over1(times(a, b, over1(1, -f)))
    local x, y = over1(1 + 1.99 * r * re, 1.99 * r * im)
    return times(re, im, x, y)
  end,
  function(f, r, hz)   -- each pole leans on the next
    local y3, i3 = 2, 2 * f
    local a, b = times(2, 2 * f, y3, i3) local y2, i2 = a - 1, b
    a, b = times(2, 2 * f, y2, i2) local y1, i1 = a - y3, b - i3
    a, b = times(1, f, y1, i1)
    return over1(a - y2 + (17 - 9.7 * (log(max(20, hz) / 20, 10) / 3) ^ 10) * 0.995 * r, b - i2)
  end,
  function(f, r) return over1(1 - f * f, (2 - 1.98 * r) * f) end,
  function(f, r) return times(-f * f, f, over1(1 - f * f, (2 - 1.98 * r) * f)) end,
  function(f, r) return over1(1 - f * f, f / (0.5 * 20 ^ r)) end,
}
function bodies.fl(id, w)
  local function k(name) return id .. "." .. name end
  field(k("model"), 8, 62, w - 16, 50, blue, "MODEL")
  turn(k("cutoff"), w * 0.32, 200, 42, yellow, "CUTOFF") turn(k("res"), w * 0.77, 200, 33, yellow, "RESONANCE")
  turn(k("fm1"), w / 6, 352, 29, green, "FM 1") turn(k("fm2"), w / 2, 352, 29, green, "FM 2") turn(k("drive"), w * 5 / 6, 352, 29, red, "DRIVE")
  local model, cut, r = responses[pick(k("model")) + 1], 10 * param.get(k("cutoff")), param.get(k("res"))
  window(14, 440, w - 28, 116, blue, function(t)   -- 16 Hz to 16 kHz, +24 to -48 dB
    local re, im = model(2 ^ (10 * t - cut), r, 16 * 2 ^ cut)
    return (10 * log(max(1e-9, re * re + im * im), 10) + 12) / 36
  end)
  if pick(k("model")) ~= 5 then rect(w / 4 + 6, 696, w * 0.75 - 14, 106, { colour = "#0a0918c0", fill = true }) end   -- the Oberheim's only
  whose(id, w)
end
end
do
-- SCOPE: the sweeps are the cell's (Scope.hpp), a least and a most for each column
local divisions, sweeps = { 0.1, 0.2, 0.5, 1, 2, 5, 10 }, {}
function bodies.sc(id, w)
  local function k(name) return id .. "." .. name end
  local x, y, dw, dh = 16, 48, (w - 32) / 10, 53
  local sw, sh, colours = dw * 10, dh * 8, { yellow, cyan }
  rect(x, y, sw, sh, { colour = "#04060c", fill = true })
  for i = 1, 9 do rect(x + i * dw - 0.5, y, 1, sh, { colour = tint(cyan, i == 5 and 0.4 or 0.14), fill = true }) end
  for i = 1, 7 do rect(x, y + i * dh - 0.5, sw, 1, { colour = tint(cyan, i == 4 and 0.4 or 0.14), fill = true }) end
  local first = id == "sc1" and 0 or 2
  local on, screen, per, place = {}, {}, {}, {}
  for c = 1, 2 do
    on[c] = from(jacks[k("in" .. c)]) ~= nil
    sweeps[first + c] = trace.get(first + c, sweeps[first + c])
    screen[c], per[c], place[c] = sweeps[first + c], divisions[pick(k("volts" .. c)) + 1], param.get(k("pos" .. c))
  end
  local function up(c, v) return oy + (y + max(0, min(sh, (4 - place[c] - v / per[c]) * dh))) * s end
  local across = pick(k("view")) == 1
  if across then   -- one against the other
    local a, b = screen[1], screen[2]
    if a and b and on[1] and on[2] then
      local to = {}
      for i = 1, #a - 1, 2 do
        to[i] = ox + (x + max(0, min(sw, (5 + place[1] + (a[i] + a[i + 1]) / 2 / per[1]) * dw))) * s
        to[i + 1] = up(2, (b[i] + b[i + 1]) / 2)
      end
      draw.path(to, { colour = green, thick = 2 * s, glow = 5 * s })
    elseif not on[1] or not on[2] then write("X-Y WANTS A CABLE IN BOTH", x, y + sh / 2 - 30, sw, 3, tint(white, 0.5), 0) end
  else
    for c = 2, 1, -1 do
      local a = on[c] and screen[c]
      if a then
        local to, n, half = {}, 0, #a // 2
        for i = 0, half - 1 do   -- down the column, or up it, whichever is nearer to where the line is
          local low, high, px = a[2 * i + 1], a[2 * i + 2], ox + (x + sw * i / (half - 1)) * s
          local rising = i == 0 or a[2 * i - 1] + a[2 * i] < low + high
          to[n + 1], to[n + 2], n = px, up(c, rising and low or high), n + 2
          if high > low then to[n + 1], to[n + 2], n = px, up(c, rising and high or low), n + 2 end
        end
        draw.path(to, { colour = colours[c], thick = 2 * s, glow = 5 * s })
      end
    end
    local source = pick(k("source"))   -- where it triggers
    if source < 2 and on[source + 1] then
      local ly = (up(source + 1, param.get(k("level"))) - oy) / s
      for i = 0, 3 do rect(x + i * 3, ly - 8 + i * 2, 3, 16 - i * 4, { colour = colours[source + 1], fill = true }) end
    end
    for c = 1, 2 do if on[c] then rect(x + sw - 10, (up(c, 0) - oy) / s - 1.5, 10, 3, { colour = colours[c], fill = true }) end end   -- its 0 V
  end
  if not across and not on[1] and not on[2] then write("NO SIGNAL", x, y + sh / 2 - 30, sw, 5, tint(white, 0.35), 0) end
  rect(x, y, sw, sh, { colour = tint(cyan, 0.6), thick = 1.5 })
  for c = 1, 2 do   -- what is on the screen, in figures
    local text = "CH " .. c .. "  -"
    if on[c] and screen[c] then
      local least, most = math.huge, -math.huge
      for _, v in ipairs(screen[c]) do if v < least then least = v end if v > most then most = v end end
      local hz = meter.get(k("hz" .. c))
      text = string.format("CH %d  %.2f VPP  %s", c, most - least, hz <= 0 and "" or hz < 1000 and string.format(hz < 10 and "%.2f HZ" or "%.1f HZ", hz) or string.format("%.3f KHZ", hz / 1000))
    end
    write(text, x + (c - 1) * sw / 2, y + sh + 18, sw / 2 - 8, 2.5, on[c] and colours[c] or tint(white, 0.35), -1)
  end
  local fw, fy = (w - 16) / 4, 506
  field(k("time"), 8, fy, fw - 6, 52, white, "TIME / DIV") field(k("volts1"), 8 + fw, fy, fw - 6, 52, yellow, "CH 1 / DIV")
  field(k("volts2"), 8 + 2 * fw, fy, fw - 6, 52, cyan, "CH 2 / DIV") field(k("hold"), 8 + 3 * fw, fy, fw - 6, 52, pick(k("hold")) == 1 and red or green, "SWEEP")
  field(k("source"), 8, fy + 58, fw - 6, 52, orange, "TRIGGER") field(k("slope"), 8 + fw, fy + 58, fw - 6, 52, orange, "SLOPE") field(k("view"), 8 + 2 * fw, fy + 58, fw - 6, 52, white, "VIEW")
  turn(k("pos1"), w * 0.47, 752, 34, yellow, "POSITION 1") turn(k("pos2"), w * 0.67, 752, 34, cyan, "POSITION 2") turn(k("level"), w * 0.87, 752, 34, orange, "LEVEL")
end
end
do
-- DECAY: the jar and the tube, the clicks as they come, and the CV they make
local halfLives, names = { false, 153.1, 6586, 21624, 55.6, 1624 }, { "NOTHING HERE FADES", "", "", "", "RN-220 > PO-216 > PB-212", "PB-214 > BI-214 > PO-214" }
local seenOf = {}
local function span(t) return t < 1 and string.format("%.0f MS", t * 1000) or t < 120 and string.format("%.1f S", t) or t < 7200 and string.format("%.1f MIN", t / 60) or string.format("%.1f H", t / 3600) end
function bodies.dc(id, w)
  local function k(name) return id .. "." .. name end
  local of = seenOf[id] or { last = meter.get(k("count")), at = 0, ticks = {}, cv = {}, flash = 0 }
  seenOf[id] = of
  local source = pick(k("source")) + 1
  field(k("source"), 8, 48, w * 0.64 - 12, 50, green, "SOURCE")
  if tap(w * 0.64, 48, w * 0.36 - 8, 50) then touched = false param.set(k("fill"), 1 - pick(k("fill"))) end
  rect(w * 0.64, 48, w * 0.36 - 8, 50, { colour = tint(orange, source > 1 and 0.8 or 0.25), thick = 1.5 })
  write("REFILL", w * 0.64, 74, w * 0.36 - 8, 3, source > 1 and white or tint(white, 0.3), 0)
  -- the scene
  local x, y, sw, sh = 12, 108, w - 24, 104
  rect(x, y, sw, sh, { colour = "#05050f", fill = true })
  local count = meter.get(k("count"))
  local new = (count - of.last) % 65536
  if new > 30000 then new = 0 end
  of.last = count
  of.flash = new > 0 and 1 or of.flash * 0.8
  local nearer = from(jacks[k("closer")])
  local away = max(0, min(1, param.get(k("dist")) - (nearer and meter.get(nearer.id) * 0.1 or 0)))
  local jx, left = x + 92 + (sw - 320) * away, meter.get(k("left")) / 10
  rect(x + 14, y + 38, 58, 26, { colour = tint(cyan, 0.9), thick = 2, glow = 3 + 14 * of.flash }) line(x + 22, y + 51, x + 64, y + 51, tint(white, 0.35 + 0.65 * of.flash), 3)
  if of.flash > 0.25 then line(x + 76, y + 51, jx - 4, y + 34 + (count * 7) % 34, tint(yellow, of.flash), 2) end
  for i = 0, 11 do   -- the lumps in it, as bright as there is left
    rect(jx + 6 + (i * 13 + i // 4 * 5) % 44, y + 74 - i // 4 * 14, 13, 11, { colour = tint(green, 0.15 + 0.85 * left), fill = true, glow = 8 * left * (i == count % 12 and of.flash or 0.2) })
  end
  rect(jx, y + 24, 64, 66, { colour = tint(white, 0.8), thick = 2 }) rect(jx + 6, y + 14, 52, 9, { colour = tint(white, 0.6), fill = true })
  rect(x, y, sw, sh, { colour = tint(green, 0.6), thick = 1.5 })
  local each = meter.get(k("each"))
  write(string.format(each < 9.95 and "%.1f CLICKS/S" or "%.0f CLICKS/S", each), x + sw - 156, y + 14, 150, 2, tint(white, 0.8), 1)
  -- the last few seconds
  local ty, th, most = 220, 74, 110
  of.at = of.at % most + 1
  of.ticks[of.at], of.cv[of.at] = new, meter.get(k("cv"))
  rect(x, ty, sw, th, { colour = "#05050f", fill = true })
  local to, n = {}, 0
  for i = 1, #of.ticks do
    local at = (of.at - #of.ticks + i - 1) % most + 1
    local px = x + 4 + (sw - 8) * (most - #of.ticks + i - 1) / (most - 1)
    if of.ticks[at] > 0 then local high = min(th - 26, 14 + 6 * of.ticks[at]) rect(px - 1, ty + th - 4 - high, 2.5, high, { colour = yellow, fill = true }) end
    to[n + 1], to[n + 2], n = ox + px * s, oy + (ty + 6 + (10 - of.cv[at]) / 15 * (th - 12)) * s, n + 2
  end
  if n > 2 then draw.path(to, { colour = blue, thick = 2 * s, glow = 3 * s }) end
  rect(x, ty, sw, th, { colour = tint(green, 0.6), thick = 1.5 })
  local half = halfLives[source]
  write(half and "HALF-LIFE " .. span(half / 10 ^ (4 * param.get(k("speed")) - 1)) or names[1], x, ty + th + 12, sw / 2, 2, tint(green, 0.9), -1)
  if half then write(names[source], x + sw / 2, ty + th + 12, sw / 2, 2, tint(white, 0.6), 1) end
  turn(k("amount"), w / 6, 369, 27, green, "SAMPLE") turn(k("dist"), w / 2, 369, 27, green, "DISTANCE") turn(k("speed"), w * 5 / 6, 369, 27, orange, "TIME")
  turn(k("range"), w / 6, 485, 27, blue, "RANGE") turn(k("offset"), w / 2, 485, 27, blue, "OFFSET") turn(k("glide"), w * 5 / 6, 485, 27, blue, "GLIDE")
  local fw = (w - 16) / 3
  field(k("room"), 8, 552, fw - 6, 46, white, "BACKGROUND") field(k("hold"), 8 + fw, 552, fw - 6, 46, yellow, "PATTERNS") field(k("auto"), 8 + 2 * fw, 552, fw - 6, 46, orange, "WHEN SPENT")
end
end
function bodies.ad(id, w)
  local function k(name) return id .. "." .. name end
  turn(k("a"), w * 0.27, 138, 34, green, "ATTACK") turn(k("d"), w * 0.73, 138, 34, green, "DECAY")
  turn(k("s"), w * 0.27, 302, 34, green, "SUSTAIN") turn(k("r"), w * 0.73, 302, 34, green, "RELEASE")
  local a, d, s, r = 0.02 + 0.26 * param.get(k("a")), 0.02 + 0.26 * param.get(k("d")), param.get(k("s")), 0.02 + 0.26 * param.get(k("r"))
  window(14, 412, w - 28, 144, green, function(t)
    local e
    if t < a then e = 1.3 * (1 - exp(-1.466 * t / a)) elseif t < 0.66 then e = s + (1 - s) * exp(-3 * (t - a) / d) else e = s * exp(-3 * (t - 0.66) / r) end
    return 2 * e - 1
  end)
  local e = max(0, min(1, meter.get(k("env")) / 10))
  rect(16, 554 - 140 * e, 7, 140 * e, { colour = white, fill = true, glow = 6 * e })
  whose(id, w)
end
function bodies.lf(id, w)
  local function k(name) return id .. "." .. name end
  field(k("range"), 8, 62, w - 16, 50, violet, "RANGE")
  turn(k("rate"), w * 0.3, 200, 40, violet, "RATE") turn(k("warp"), w * 0.75, 200, 31, violet, "WARP")
  local top = 0.02 + 0.96 * param.get(k("warp"))
  local function tri(x) return x < top and 2 * x / top - 1 or 1 - 2 * (x - top) / (1 - top) end
  window(14, 300, w - 28, 90, violet, function(t) return sin(pi / 2 * tri(2 * t % 1)) * 0.9 end)
  window(14, 400, w - 28, 90, violet, function(t) return t < 0.5 and tri(2 * t) * 0.9 or 2 * t - 1 < top and 0.9 or -0.9 end)
  local v = max(-1, min(1, meter.get(k("sine")) / 5))
  rect(w / 2 - 5 + v * (w / 2 - 24), 504, 10, 10, { colour = white, fill = true, glow = 8 })
  whose(id, w)
end
function bodies.va(id, w)
  local function k(name) return id .. "." .. name end
  field(k("resp"), 8, 62, w - 16, 50, pink, "CURVE")
  turn(k("gain"), w / 2, 200, 40, pink, "GAIN") turn(k("amount"), w / 2, 352, 34, green, "CV")
  local curved = pick(k("resp")) == 1
  window(14, 440, w - 28, 116, pink, function(t) return 2 * (curved and t * t * t or t) - 1 end)
  whose(id, w)
end
function bodies.mx(id, w)
  local function k(name) return id .. "." .. name end
  for i = 1, 4 do turn(k("l" .. i), w * (i % 2 == 1 and 0.27 or 0.73), i < 3 and 138 or 296, 33, orange, tostring(i)) end
  turn(k("master"), w / 2, 466, 42, pink, "LEVEL")
  whose(id, w)
end

do
-- BBD: a switch of three, and its buckets, handed on as fast as an eye can still follow
local function three(id, name, x, y, w, c)
  local at = pick(id)
  write(name, x, y - 12, w, 2, tint(c, 0.95), 0)
  for i = 0, 2 do
    local bx = x + i * w / 3
    if tap(bx, y - 4, w / 3, 52) then param.set(id, i) touched = id at = i end
    rect(bx, y, w / 3 - 3, 44, { colour = i == at and tint(c, 0.32) or tint("#0c0a22", 0.85), fill = true, glow = i == at and i ~= 1 and 8 or 0 })
    rect(bx, y, w / 3 - 3, 44, { colour = tint(c, i == at and 1 or 0.4), thick = 1.5 })
    write(({ "-", "OFF", "+" })[i + 1], bx, y + 22, w / 3 - 3, i == 1 and 2 or 3, tint(white, i == at and 1 or 0.5), 0)
  end
end
local rows = {}   -- a module's buckets as drawn: what is in them, -1 to 1
function bodies.bd(id, w)
  local function k(name) return id .. "." .. name end
  field(k("stages"), 8, 62, w / 2 - 11, 50, blue, "STAGES") field(k("track"), w / 2 + 3, 62, w / 2 - 11, 50, blue, "CLOCK")
  turn(k("delay"), w * 0.2, 196, 46, blue, "DELAY CLOCK") turn(k("cv2"), w * 0.53, 196, 32, cyan, "CV 2") turn(k("level"), w * 0.83, 196, 32, pink, "LEVEL")
  turn(k("fb"), w * 0.53, 326, 32, orange, "FEEDBACK") turn(k("mix"), w * 0.83, 326, 32, green, "MIX")
  -- the clock and the time as they are now, CV and all: the CV jack has the sum
  local chip, outside, volts = pick(k("stages")), from(jacks[k("clkin")]) ~= nil, meter.get(k("cv"))
  if volts == 0 then volts = 9 * param.get(k("delay")) end
  local under = max(0, min(11, 9 - volts))
  local hz = (chip > 3 and 250000 or 450000) * 2 ^ -(pick(k("track")) == 1 and under * (0.753 + 0.0533 * under) or under)
  local ms = 128000 * 2 ^ chip / hz
  local tx, tw = 12, w * 0.38
  write(outside and "CLOCK FROM" or ms < 100 and ("%.1f MS"):format(ms) or ms < 1000 and ("%.0f MS"):format(ms) or ("%.1f S"):format(ms / 1000), tx, 310, tw, 3, white, 0, 4)
  write(outside and "CLK IN" or hz < 10000 and ("%.2f KHZ"):format(hz / 1000) or ("%.0f KHZ"):format(hz / 1000), tx, 338, tw, outside and 3 or 2.5, tint(blue, 1), 0)
  if not outside and hz < 40000 then write("IT WHINES", tx, 362, tw, 2, tint(orange, 0.9), 0) end
  local q = (w - 16) / 4
  three(k("pol1"), "CV 1", 10, 418, q - 8, cyan) three(k("pol2"), "CV 2", 10 + q, 418, q - 8, cyan)
  three(k("polfb"), "FEEDBACK", 10 + 2 * q, 418, q - 8, orange) three(k("polmix"), "MIX", 10 + 3 * q, 418, q - 8, green)
  -- the brigade
  local n = 7 + chip
  local r = rows[id] or { on = 0 }
  rows[id] = r
  r.on = r.on + max(0.03, min(0.5, log(hz / 200, 10) / 7))
  if r.on >= 1 then r.on = r.on - 1 table.insert(r, 1, max(-1, min(1, meter.get(k("out")) / 5))) r[17] = nil end
  local x, y, bw, bh = 12, 486, (w - 24) / n, 84
  for i = 1, n do
    local bx, v = x + (i - 1) * bw, r[i] or 0
    local high = (bh - 10) * (0.5 + 0.5 * v)
    local c = tint(v < 0 and violet or cyan, 0.35 + 0.65 * abs(v))
    rect(bx + 5, y + bh - 3 - high, bw - 10, high, { colour = c, fill = true, glow = 7 * abs(v) })
    rect(bx + 1, y, 3, bh, { colour = tint(blue, 0.8), fill = true }) rect(bx + bw - 4, y, 3, bh, { colour = tint(blue, 0.8), fill = true })
    rect(bx + 1, y + bh, bw - 2, 3, { colour = tint(blue, 0.8), fill = true })
    if i < n then rect(bx + bw - 4 + min(1, r.on) * 6, y - 7, 4, 4, { colour = tint(white, 0.7), fill = true }) end
  end
  whose(id, w)
end
end

local BUILT, OWN = 16, 40   -- the FV-1's programs: as many are built in, there the user's begin (fv1/Programs.hpp)
local function key(name, x, y, w, h, c, lit) box(x, y, w, h, c, lit) write(name, x, y + h / 2, w, 3, white, 0) return tap(x, y, w, h) end
do
-- FV-1: laid out as Doepfer's A-187-1, a display over four columns
local names = { "p1", "p2", "p3", "clock" }
function bodies.fv(id, w)
  local function k(name) return id .. "." .. name end
  local at, name, wrong = pick(k("prog")), param.text(k("prog")), param.text(k("bypass"))
  local off, col = pick(k("bypass")) == 1, w / 4
  -- the display
  rect(10, 46, w - 20, 124, { colour = "#04140a", fill = true })
  rect(10, 46, w - 20, 124, { colour = tint(green, 0.7), thick = 2 })
  if tap(10, 46, w - 20, 124) then touched = false param.set("fv.page", at // 8) menu = { kind = "effects", id = k("prog") } end
  write(off and frame % 90 < 45 and "BYPASS" or name, 20, 70, w - 40, 3, green, 0, 5)
  if wrong ~= "RUNS" then write(wrong, 20, 122, w - 40, 2, orange, 0, 4)
  else
    for i, n in ipairs(names) do
      local said = i < 4 and param.text(k(n)):match("%% (.*)") or "CLOCK"
      local cv = from(jacks[k("cv" .. i)])
      local t = i < 4 and shareOf(k(n)) + (cv and param.get(k("a" .. i)) * meter.get(cv.id) / 5 or 0) or (param.get(k(n)) / 12 + (cv and param.get(k("a4")) * meter.get(cv.id) or 0) + 2) / 3
      local first, second = said:match("^(%S+) (.+)$")
      local x = (i - 1) * col
      write(first or said, x, second and 100 or 107, col, 2, tint(green, 0.95), 0)
      if second then write(second, x, 116, col, 2, tint(green, 0.95), 0) end
      for c = 0, 9 do rect(x + col / 2 - 45 + c * 9, 132, 7, 24, { colour = tint(green, (c + 0.5) / 10 <= t and 0.95 or 0.15), fill = true }) end
    end
  end
  -- the buttons
  local third = (w - 20) / 3
  if key("< EFFECT", 10, 180, third - 6, 48, cyan) then touched = false param.set(k("prog"), at == 0 and BUILT - 1 or at == OWN and BUILT - 1 or at - 1) end
  if key("BYPASS", 13 + third, 180, third - 6, 48, orange, off) then touched = false param.set(k("bypass"), off and 0 or 1) end
  if key("EFFECT >", 16 + 2 * third, 180, third - 6, 48, cyan) then touched = false param.set(k("prog"), name == "NOT HERE" and 0 or at == BUILT - 1 and OWN or at + 1) end
  -- by hand, and how much of the CV
  for i, n in ipairs(names) do
    local x, c = (i - 0.5) * col, i < 4 and green or blue
    turn(k(n), x, 298, 35, c)
    write(i < 4 and param.text(k(n)):match("^(%d+ %%)") or param.text(k(n)), x - col / 2, 356, col, 2, c, 0)
    turn(k("a" .. i), x, 452, 27, cyan, "AMOUNT")
    line(x, 516, x, 566, tint(cyan, 0.4), 2)
  end
  turn(k("mix"), w / 2, 692, 24, pink, "MIX")
  write("SPIN FV-1", 14, 700, 130, 2, tint(white, 0.5), -1) write("DRY < > WET", w - 144, 700, 130, 2, tint(white, 0.5), 1)
end
end

-- a module written in Faust, which can be another program while it plays, has Faust's name at its top right (their logo, in
-- pixels). Dim: the program built in; lit: the user's; it blinks while that is compiled, and is red if it cannot be
local faustLogo = table.concat({
  "XXXXXXXX       XXX         XX     XXX       XXXXXX      XXXXXXXXXX",
  "XXXXXXXX       XXXX        XXX    XXX      XXXXXXXX    XXXXXXXXXXX",
  "XXXXXXXX      XXXXX        XXX    XXX      XXX XXX      XXXXXXXXXX",
  "XXX           XXXXX        XXX    XXX     XXX              XXX    ",
  "XXX          XXX XXX       XXX    XXX     XXXX             XXX    ",
  "XXXXXX       XXX XXX       XXX    XXX      XXXXXX          XXX    ",
  "XXXXXXX      XX  XXX       XXX    XXX       XXXXXX         XXX    ",
  "XXXXXXX     XXX   XXX      XXX    XXX         XXXXX        XXX    ",
  "XXX                        XXX    XXX           XXX        XXX    ",
  "XXX                        XXX    XXX      X    XXX        XXX    ",
  "XXX        XXX     XXX     XXXXXXXXX      XXXXXXXXX        XXX    ",
  "XXX        XXX     XXX      XXXXXXXX      XXXXXXXX         XXX    ",
  "XXX         XX     XX        XXXXX          XXXXX           XX    " }, "\n")
local function logo(id, w)
  local said, c, glow = param.text(own[id] and id .. ".run" or program(id)), tint(white, 0.6), 0
  if own[id] then said = said == "PLAYS" and "FAUST: YOURS" or said == "-" and "" or said end
  if said == "COMPILING..." then c = frame % 30 < 15 and yellow or tint(yellow, 0.3)
  elseif said == "FAUST: YOURS" then c, glow = white, 5
  elseif said ~= "FAUST" and said ~= "FAUST: BUILT IN" and said ~= "" then c, glow = red, 5 end
  draw.pixels(faustLogo, ox + (w - 10 - 66 * 1.3) * s, oy + 39 * s, 1.3 * s, { colour = c, glow = glow * s })
end

-- ---- the Wiard 300s: their blue panel, white print, serpent and birds, as a bad signal shows them ------------
local wiardJack;
(function()   -- a function: it has room for 200 locals of its own
  local titles = {
    en = table.concat({
      "      X",
      "     XX",
      "     XXX",
      "      XXX                                   XXX                                                            XXX",
      "       XXXX                                  XX                                                             XX",
      "      XXXXXX                                 XX            XXX  XXX                                         XX",
      "    XX   XXXX                                XX           XX      X                                         XX",
      "  XXX     XXXX                               XX          XX                                                 XX                 X",
      " XXX       XXX   XXXX   XXXXX    XXX XX  X   XX         XXX          XXXX    XXXX XXXXX    XXX   XXX XXX    XX     XXX XX  X   XXXXXXXXXXX   XXX XXX    XXXXXXXX",
      " XXX       XXXX  XXX     XXX    XXX   XXXX   XX        XXX            XXX    XXX   XXX      X   XX    XXX   XX    XXX   XXXX     XX     X   XXX    XX    XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XXX   XX        XXX            XXX    XXX    XXX    XX  XXX     XX   XX   XXX     XXX    XXX        XXX     XXX   XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XXX   XX        XXXX    XXX    XXX    XXX    XXX    XX  XXX    XXXX  XX   XXX     XXX   XXX         XXX     XXX   XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XX    XX        XXX       X    XXX    XXX    XXX    X   XXX          XX   XXX     XX    XXX         XXX     XXX   XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XX    XX        XXX            XXXX   XXX     XXX  XX   XXX          XX   XXX     XX    XXX         XXX     XXX   XXX  XX",
      "XXXX       XXX   XXX     XXX   XXX     XX    XX        XXXX           XXXX   XXX     XXX  X    XXX          XX   XXX     XX    XXX         XXX     XXX   XXXXXX",
      " XXX       XXX    XX     XXX   XXX    XXX    XX         XXX           XXX X  XXX     XXX  X    XXX     X    XX   XXX    XXX     XX     X   XXX     XXX   XXX XXX",
      "  XXX     XXX     XXX   XXXX    XXX   XXXX   XX          XXX      X   XXX  XXXXX      XXXX      XXX   XXX   XX    XXX   XXXX    XXX   XXX   XX    XXX    XXX  XXX",
      "   XXXX XXX        XXXXX XXXX    XXXXX  XX  XXXX          XXXXX XX   XXXX   XXXXX     XXXX       XXX XXX   XXXX    XXXXX  XX     XXX XXX     XXX XXX    XXXX   XXX",
      "                                                              X" }, "\n"),
    bo = table.concat({
      "                                                                          XXX",
      "                                                                     XX    XX",
      "XXXX  XXXX                                              XXX     XX   XXX   XX",
      "XXX    XXX                                              XXX      X   XX    XX",
      "XXX    XXXX                            X                XXX                XX    X",
      "XXX    XXX      XXX XXX    XXXXXXXX    XXXXXXXXXX       XXX         XXXX   XX    XXXXXXXXXXX  XXX XXX    XXXXXXXX      XXXXXX",
      "XXX    XXX     XXX    XX    XXX   XXX   XX      X       XXX          XXX   XX      XX     X  XX    XXX    XXX   XXX  XXX    X",
      "XXX   XX      XXX     XXX   XXX   XXX  XXX              XXX          XXX   XX     XXX       XXX     XX    XXX   XXX  XXX",
      "XXX  XXXXXX   XXX     XXX   XXX   XXX  XXX              XXX          XXX   XX    XXX        XXX    XXXX   XXX   XXX  XXX",
      "XXX     XXXX  XXX     XXX   XXX   XXX  XXX              XXXXXXXXX    XXX   XX    XXX        XXX           XXX   XXX  XXXXXXX",
      "XXX      XXX  XXX     XXX   XXX  XX    XXXX             XXX     X    XXX   XX    XXX        XXX           XXX  XX      XXXXXXX",
      "XXX      XXX  XXX     XXX   XXXXXX      XXXXX           XXX          XXX   XX    XXX        XXX           XXXXXX           XXX",
      "XXX      XXX  XXX     XXX   XXX XXX      XXXXXX         XXX          XXX   XX     XX     X  XXX     X     XXX XXX          XXX",
      "XXX     XXX    XX    XXX    XXX  XXX       XXXXX        XXX          XXX   XX     XXX   XXX  XXX   XXX    XXX  XXX   X     XX",
      "XXXX   XXX      XXX XXX    XXXX   XXX       XXXXX       XXX         XXXX  XXXX     XXX XXX    XXX XXX    XXXX   XXX  XXXXXXX",
      "                                       XXX    XXX       XXX",
      "                                       XXX    XXX       XXX",
      "                                        XXX   XX        XX",
      "                                          XXXXX         X" }, "\n"),
    mi = table.concat({
      "      X",
      "     XX",
      "     XXX",
      "      XXX                                   XXX                                                               XXX",
      "       XXXX                                  XX             XXX      XXXX       XX                             XX",
      "      XXXXXX                                 XX          XXX   XX  XX   XXX     XXX                            XX",
      "    XX   XXXX                                XX         XXX     XXXX     XXX    XX                             XX",
      "  XXX     XXXX                               XX         XXX     XXXX      XXX                                  XX                 X",
      " XXX       XXX   XXXX   XXXXX    XXX XX  X   XX        XXX      XXXX      XXX  XXXX  XXXX    XX    XXX XXX     XX     XXX XX  X   XXXXXXXXXXX   XXX XXX    XXXXXXXX",
      " XXX       XXXX  XXX     XXX    XXX   XXXX   XX        XXX      XXXX      XXX   XXX   XXXX  X     XXX    XX    XX    XXX   XXXX     XX     X   XXX    XX    XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XXX   XX        XXX      XXXX      XXX   XXX    XXX  X    XXX     XXX   XX   XXX     XXX    XXX        XXX     XXX   XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XXX   XX        XXX      XXXX      XXX   XXX     XXXX     XXX     XXX   XX   XXX     XXX   XXX         XXX     XXX   XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XX    XX        XXX      XXXX      XXX   XXX     XXX      XXX     XXX   XX   XXX     XX    XXX         XXX     XXX   XXX   XXX",
      "XXX         XXX  XXX     XXX   XXX     XX    XX        XXX      XXXX      XXX   XXX      XXX     XXX     XXX   XX   XXX     XX    XXX         XXX     XXX   XXX  XX",
      "XXXX       XXX   XXX     XXX   XXX     XX    XX         XXX     XXXX     XXX    XXX      XXXX    XXX     XXX   XX   XXX     XX    XXX         XXX     XXX   XXXXXX",
      " XXX       XXX    XX     XXX   XXX    XXX    XX         XXX     XXXX     XX     XXX     X XXX    XXX     XXX   XX   XXX    XXX     XX     X   XXX     XXX   XXX XXX",
      "  XXX     XXX     XXX   XXXX    XXX   XXXX   XX          XXX    XXXX    XX      XXX    X   XXX    XX    XXX    XX    XXX   XXXX    XXX   XXX   XX    XXX    XXX  XXX",
      "   XXXX XXX        XXXXX XXXX    XXXXX  XX  XXXX          XXX   XXXX   X       XXXX  XXX    XXXX   XXX XXX    XXXX    XXXXX  XX     XXX XXX     XXX XXX    XXXX   XXX" }, "\n"),
    wo = table.concat({
      "                                                         XXX",
      "                                                          XX",
      "XXXX    XXXX     XXX                                      XX                     XXXX  XXXX",
      " XXX     XXX     XX                                       XX                     XXX    XXX",
      " XXX     XXX     XX               X          X            XX                     XXX    XXXX                 X",
      " XXX     XXX     XX    XXX XXX    XXXXXXXXXXXXXXXXXXXXX   XX     XXX XXX         XXX    XXX    XXXX   XXXXX  XXXXXXXXXX",
      " XXX     XXX     X    XXX    XX    XX      X  XX      X   XX    XX    XXX        XXX    XXX    XXX     XXX    XX      X",
      "  XXX   XXXXX   XX   XXX     XXX  XXX        XXX          XX   XXX     XX        XXX   XX      XXX     XXX   XXX",
      "  XXX   XXXXX   XX   XXX     XXX  XXX        XXX          XX   XXX    XXXX       XXX  XXXXXX   XXX     XXX   XXX",
      "  XXX   X XXX   X    XXX     XXX  XXX        XXX          XX   XXX               XXX     XXXX  XXX     XXX   XXX",
      "   XXX  X XXXX XX    XXX     XXX  XXXX       XXXX         XX   XXX               XXX      XXX  XXX     XXX   XXXX",
      "   XXX X   XXX X     XXX     XXX   XXXXX      XXXXX       XX   XXX               XXX      XXX  XXX     XXX    XXXXX",
      "   XXX X   XXX X     XXX     XXX    XXXXXX     XXXXXX     XX   XXX     X         XXX      XXX   XX     XXX     XXXXXX",
      "    XXXX   XXXX       XX    XXX       XXXXX      XXXXX    XX    XXX   XXX        XXX     XXX    XXX   XXXX       XXXXX",
      "    XXX     XXX        XXX XXX         XXXXX      XXXXX  XXXX    XXX XXX         XXXX   XXX      XXXXX XXXX       XXXXX",
      "                                  XXX    XXX XXX    XXX                                                      XXX    XXX",
      "                                  XXX    XXX XXX    XXX                                                      XXX    XXX",
      "                                   XXX   XX   XXX   XX                                                        XXX   XX",
      "                                     XXXXX      XXXXX                                                           XXXXX" }, "\n"),
    sq = table.concat({
      "      XXX                                                                                    XX",
      "  XXX   XX                                                                                   XXX",
      " XX                                                                                          XX",
      "XXX                                                                             X",
      "XXX            XXX XXX        XXXXXXX  XXXX   XXXXX   XXX XX  X   XXXX    XXXX  XXXXXXXXXXX XXXX  XXXXXXXXX   XXX XXX    XXXXXXXX",
      "XXXX          XX    XXX     XXX  XXX   XXX     XXX   XXX   XXXX    XXX    XXX     XX     X   XXX  X    XXX   XX    XXX    XXX   XXX",
      "XXXXXXXXX    XXX     XX    XXX   XXX   XXX     XXX  XXX     XXX    XXX    XXX    XXX         XXX       XXX  XXX     XX    XXX   XXX",
      " XXXXXXXXXX  XXX    XXXX  XXX    XXX   XXX     XXX  XXX     XXX    XXX    XXX   XXX          XXX      XXX   XXX    XXXX   XXX   XXX",
      "     XXXXXX  XXX          XXX    XXX   XXX     XXX  XXX     XX     XXX    XXX   XXX          XXX     XXX    XXX           XXX   XXX",
      "        XXXX XXX          XXX    XXX   XXX     XXX  XXX     XX     XXXX   XXX   XXX          XXX    XXX     XXX           XXX  XX",
      "         XXX XXX          XXX    XXX   XXX     XXX  XXX     XX     XXXX   XXX   XXX          XXX    XXX     XXX           XXXXXX",
      "X       XXX  XXX     X    XXX    XXX    XX     XXX  XXX    XXX     XXX X  XXX    XX     X    XXX   XXX      XXX     X     XXX XXX",
      "XX      XXX   XXX   XXX    XX    XXX    XXX   XXXX   XXX   XXXX    XXX  XXXXX    XXX   XXX   XXX  XXX     X  XXX   XXX    XXX  XXX",
      "XXXX  XXX      XXX XXX      XX  XXXX     XXXXX XXXX   XXXXX  XX   XXXX   XXXXX    XXX XXX   XXXX  XXXXXXXXX   XXX XXX    XXXX   XXX",
      "                                 XXX",
      "                                 XXX",
      "                                 XXX",
      "                                 XXXX" }, "\n"),
    jg = table.concat({
      "                                                          XX                                    X                       XX",
      "  XXXX                                                    XXX             XXX                   XXX                     XXX",
      "  XXX                                                     XX               XXX                   XXX                    XX",
      "  XXX                                        X                             XXX                   XXX",
      "  XXX     XXX XXX    XXXX   XXXX    XXXXXX   XXXXXXXXXXX XXXX     XXXXXX   XXXXXXXX               XXX      XXXX    XX  XXXX     XXXXXX",
      "  XXX    XXX    XX   XXX    XXX   XXX    X     XX     X   XXX    XX    X   XXX    XX             XXXX       XXXX  X     XXX   XXX    X",
      "  XXX   XXX     XXX  XXX    XXX   XXX         XXX         XXX   XXX        XXX    XXX           XXXXXX       XXX  X     XXX   XXX",
      "  XXX   XXX     XXX  XXX    XXX   XXX        XXX          XXX  XXX         XXX    XXX           XX XXX        XXXX      XXX   XXX",
      "  XXX   XXX     XXX  XXX    XXX   XXXXXXX    XXX          XXX  XXX         XXX   XXX           XX  XXXX       XXX       XXX   XXXXXXX",
      "  XXX   XXX     XXX  XXX    XXX     XXXXXXX  XXX          XXX  XXX         XXX  XXX            XX   XXX        XXX      XXX     XXXXXXX",
      "  XXX   XXX     XXX  XXX    XXX         XXX  XXX          XXX  XXX         XXXXXXX            XXXXX XXXX       XXXX     XXX         XXX",
      "  XXX   XXX     XXX   XX    XXX         XXX   XX     X    XXX  XXX         XXX XXX            XXX    XXX      X XXX     XXX         XXX",
      "  XXX    XX    XXX    XXX  XXXX   X     XX    XXX   XXX   XXX   XXX        XXX  XXX          XX      XXXX    X   XXX    XXX   X     XX",
      "  XXX     XXX XXX      XXXXXXXX   XXXXXXX      XXX XXX   XXXX    XXXX XX  XXXX   XXXX      XXX        XXXXXXXX    XXXX XXXX   XXXXXXX",
      "  XX                        XXX",
      "  XX                        XX",
      " XX                   X    XX",
      " X                    XXXXX",
      "X" }, "\n"),
    cl = table.concat({
      "              XXX",
      "               XX                                       XX                                                      XX",
      "    XXX  XXX   XX                                       XXX                  XXXX       XXX     XXX  XXX     XXX  XXX",
      "   XX      X   XX                                       XX                    XXX       XX     XX      X    XXX     XX",
      "  XX           XX                                                             XXX       XX    XX           XXX      XXX",
      " XXX           XX     XXX XX  X    XXXXXX     XXXXXX   XXXX     XXXXXX        XXX       XX   XXX           XXX       XXX",
      "XXXX           XX    XXX   XXXX  XXX    X   XXX    X    XXX    XX    X        XXXX      X   XXXX          XXX        XXX",
      "XXX            XX   XXX     XXX  XXX        XXX         XXX   XXX              XXX     XX   XXX           XXX        XXX",
      "XXX            XX   XXX     XXX  XXX        XXX         XXX  XXX               XXX     X    XXX           XXX        XXX",
      "XXX            XX   XXX     XX   XXXXXXX    XXXXXXX     XXX  XXX               XXXX   XX    XXX           XXX        XXX",
      "XXX            XX   XXX     XX     XXXXXXX    XXXXXXX   XXX  XXX                XXX   X     XXX           XXX        XXX",
      "XXXX           XX   XXX     XX         XXX        XXX   XXX  XXX                XXXX  X     XXXX           XXX       XXX",
      " XXX           XX   XXX    XXX         XXX        XXX   XXX  XXX                 XXX X       XXX           XXX      XXX",
      "  XXX      X   XX    XXX   XXXX  X     XX   X     XX    XXX   XXX                XXXXX        XXX      X    XXX     XX",
      "   XXXXX XX   XXXX    XXXXX  XX  XXXXXXX    XXXXXXX    XXXX    XXXX XX            XXX          XXXXX XX      XXXX XXX" }, "\n"),
    wc = table.concat({
      "                                                                                                                                    XX",
      "XXXX    XXXX     XXX                                                                                                     XXX  XXX   XXX",
      " XXX     XXX     XX                                                                                                     XX      X   XX",
      " XXX     XXX     XX                                                                                                    XX                X",
      " XXX     XXX     XX    XXX XX  XXXXXXX    XXX   XXX XXX   XXXXXXXXX   XXX XXX    XXXXXXXX     XXXXXXXX  XXXXX         XXX          XXXX  XXXXXXXXXXX XXXX   XXXX",
      " XXX     XXX     X    XXX   XXXX  XXX      X   XX    XXX   XX        XXX    XX    XXX   XXX    XXX  XXXXX  XX        XXXX           XXX    XX     X  XXX    XXX",
      "  XXX   XXXXX   XX   XXX     XXX   XXX    XX  XXX     XX   XX       XXX     XXX   XXX   XXX    XXX   XXX   XXX       XXX            XXX   XXX        XXX    XXX",
      "  XXX   XXXXX   XX   XXX     XXX   XXX    XX  XXX    XXXX  XX       XXX     XXX   XXX   XXX    XXX   XXX   XXX       XXX            XXX  XXX         XXX    XXX",
      "  XXX   X XXX   X    XXX     XX    XXX    X   XXX          XX       XXX     XXX   XXX   XXX    XXX   XXX   XXX       XXX            XXX  XXX         XXX    XXX",
      "   XXX  X XXXX XX    XXX     XX     XXX  XX   XXX          XXXXXX   XXX     XXX   XXX  XX      XXX   XXX   XXX       XXX            XXX  XXX         XXX    XXX",
      "   XXX X   XXX X     XXX     XX     XXX  X    XXX          XXX  XX  XXX     XXX   XXXXXX       XXX   XXX   XXX       XXXX           XXX  XXX         XXX    XXX",
      "   XXX X   XXX X     XXX    XXX     XXX  X    XXX     X    XX       XXX     XXX   XXX XXX      XXX   XXX   XXX        XXX           XXX   XX     X    XX    XXX",
      "    XXXX   XXXX       XXX   XXXX     XXXX      XXX   XXX   XX        XX    XXX    XXX  XXX     XXX   XXX   XXX         XXX      X   XXX   XXX   XXX   XXX  XXXX",
      "    XXX     XXX        XXXXX  XX     XXXX       XXX XXX    XX         XXX XXX    XXXX   XXX   XXXX  XXXXX XXXXX         XXXXX XX   XXXX    XXX XXX     XXXXXXXX",
      "                                                           XX                                                                                               XXX",
      "                                                           XX                                                                                               XX",
      "                                                           XXX                                                                                        X    XX",
      "                                                          XXXX                                                                                        XXXXX" }, "\n"),
    om = table.concat({
      "                                                                               XXX",
      "      XX                                          XX                      XX    XX",
      "   XXX  XXX                                       XXX        XXX     XX   XXX   XX",
      "  XXX     XX                                      XX         XXX      X   XX    XX",
      " XXX      XXX                                                XXX                XX   X",
      " XXX       XXX  XXXXXXXX  XXXXX    XXXX    XXXX  XXXX        XXX         XXXX   XX   XXXXXXXXXXX   XXX XXX   XXXXXXXX",
      "XXX        XXX   XXX  XXXXX  XX     XXX    XXX    XXX        XXX          XXX   XX     XX     X   XX    XXX   XXX   XXX",
      "XXX        XXX   XXX   XXX   XXX    XXX    XXX    XXX        XXX          XXX   XX    XXX        XXX     XX   XXX   XXX",
      "XXX        XXX   XXX   XXX   XXX    XXX    XXX    XXX        XXX          XXX   XX   XXX         XXX    XXXX  XXX   XXX",
      "XXX        XXX   XXX   XXX   XXX    XXX    XXX    XXX        XXXXXXXXX    XXX   XX   XXX         XXX          XXX   XXX",
      "XXX        XXX   XXX   XXX   XXX    XXXX   XXX    XXX        XXX     X    XXX   XX   XXX         XXX          XXX  XX",
      " XXX       XXX   XXX   XXX   XXX    XXXX   XXX    XXX        XXX          XXX   XX   XXX         XXX          XXXXXX",
      " XXX      XXX    XXX   XXX   XXX    XXX X  XXX    XXX        XXX          XXX   XX    XX     X   XXX     X    XXX XXX",
      "  XXX     XX     XXX   XXX   XXX    XXX  XXXXX    XXX        XXX          XXX   XX    XXX   XXX   XXX   XXX   XXX  XXX",
      "   XXXX XXX     XXXX  XXXXX XXXXX  XXXX   XXXXX  XXXX        XXX         XXXX  XXXX    XXX XXX     XXX XXX   XXXX   XXX",
      "                                                             XXX",
      "                                                             XXX",
      "                                                             XX",
      "                                                             X" }, "\n") }
  local wide = { en = 162, bo = 126, mi = 165, wo = 119, sq = 131, jg = 135, cl = 120, wc = 160, om = 119 }
  local company = table.concat({
      " XX  XX                             XX                       XX                               XX  XX",
      "XX                                  XX                                                       XX    X",
      "XX       XX  XXX  XX   XXX  XXXXXXX XX XXX    XXXXX   XXXX   XX XX  XXX  XXXXX  XXXXX       XX         XXXXX  XXXXX  XXX   XXXXX     XXXXXX  XX   XXX  XX  XXX",
      "XXXX     XX   XX  XX   XX    XX     XXX  XX  XX   XX XX      XX     XX  XX   XX XX  XX      XX        XX   XX XXX XXX XX   XX  XX   XX   XX  XX   XX   XX   XX",
      " XXXXXX  XX   XX  XX   XX   XX      XX   XX  XX   XX XX      XX    XX   XX   XX XX   XX     XX        XX   XX XX  XXX  XX  XX   XX  XX   XX  XX   XX   XX   XX",
      "    XXXX XX   XX  XXX  XX   XX      XX   XX XXX      XXXXX   XX    XX  XXX      XX  XX      XX       XXX   XX XX  XX   XX  XX   XX XXX   XX  XXX  XX   XX   XX",
      "     XXX XX   XX  XXX  XX   XX      XX   XX  XX         XXX  XX   XX    XX      XX XX       XX        XX   XX XX  XX   XX  XX   XX  XX   XX  XXX  XX   XX   XX",
      "X    XX  XX  XXX  XX X XX   XX   X  XX   XX  XX   X      XX  XX  XX     XX   X  XX XX        XX       XX   XX XX  XX   XX  XX   XX  XX   XX  XX X XX   XX  XXX",
      "XX  XX    XXXXXX  XX  XXXX   XX XX  XX   XX   XX XX  XX XX   XX XXX  XX  XX XX  XX  XX        XX  XX   XX XX  XXX XXX XXX  XX  XX    XXXX X  XX  XXXX   XXXXXX",
      "              X                                                                                                            XX                               X",
      "         X   XX                                                                                                            XX                          X   XX",
      "         XXX                                                                                                               XX                          XXX" }, "\n")
  local name300 = table.concat({
      "                                                                                     XXXXX",
      "                                                                                     XXXXXX",
      "  XX                                                                 XXXX             XXXXXX",
      "XXXXX       XXXX           XX    XXXX         XXXXX          XXXX  XXXXXXXX            XXXXXXX",
      "XXXXX       XXXXX          XX    XXXX        XXXXXXX         XXXXXX  XXXXXXX           XXXXXXXX",
      " XXXXX       XXXX         XXX    XXXX          XXXXX          XXXX     XXXXXX         X   XXXXXXX",
      " XXXXX       XXXXX        XX     XXXX           XXXXX         XXXX      XXXXX       XX     XXXXXX",
      "  XXXX        XXXX        XX     XXXX            XXXX         XXXX       XXXX      XXX       XXXXX",
      "  XXXXX       XXXXX       XX     XXXX            XXXXX        XXXX       XXXX     XXX         XXXX",
      "   XXXXX      XXXXX      XX      XXXX             XXXX        XXXX       XXXX    XXXX          XXXX",
      "    XXXX     XXXXXXX     XX      XXXX            XXXXX        XXXX       XXXX    XXX           XXXX",
      "    XXXX     XX XXXX     X       XXXX           XXXXXXX       XXXX       XXX     XXX           XXXX",
      "     XXXX    X  XXXXX   XX       XXXX         XX   XXXX       XXXX      XXXX     XXX            XXX",
      "     XXXX   XX   XXXX   XX       XXXX       XXX    XXXXX      XXXX     XXX       XXXX           XXX",
      "      XXXX  X    XXXXX XX        XXXX      XXX      XXXX      XXXXXXXXXX         XXXX          XXX",
      "      XXXX XX     XXXXXXX        XXXX     XXX       XXXXX     XXXXXXXXXX         XXXXX         XXX",
      "      XXXXXXX      XXXXX         XXXX     XXXX      XXXXX     XXX   XXXXX         XXXXX        XX",
      "       XXXXX       XXXXX         XXXX     XXXXX    XXXXXXX    XXX    XXXXX        XXXXXX      XXX",
      "       XXXXX       XXXXX         XXXX     XXXXXXXXX   XXXX    XXX     XXXXXX       XXXXXXX   XX",
      "        XXXX        XXX          XXX       XXXXXX      XX     XXX      XXXXXX        XXXXXXXX",
      "                                             X                                         XXXX" }, "\n")
  local COMPANY, NAME = 158, 99
  local W3, LEFT, RIGHT = 417, 92, 325
  local ink = "#eef6ff"
  local hollow = { 0, -6, 9, 0, 0, 6, 0, -6 }
  -- a fluted cap, 25 pixels across
  local fluted = {}
  for y = -12, 12 do
    local row = {}
    for x = -12, 12 do row[#row + 1] = sqrt(x * x + y * y) <= 11.6 + 0.9 * cos(10 * math.atan(y, x)) and "X" or " " end
    fluted[#fluted + 1] = table.concat(row)
  end
  fluted = table.concat(fluted, "\n")
  -- the line work, in the module's own coordinates: lists of points
  local art, walk = {}, nil   -- (walk: the JAG's)
  -- the metal's grain and the scan lines, to and fro in one stroke each
  local brushed, scanned = { {}, {} }, {}
  for i = 0, 63 do
    local p, x = brushed[i % 2 + 1], 4 + 6.4 * i + 5 * share(i)
    local up = i // 2 % 2 == 0
    p[#p + 1], p[#p + 2] = x, up and BAR + 1 or MH - 3
    p[#p + 1], p[#p + 2] = x, up and MH - 3 or BAR + 1
  end
  for i = 0, (MH - BAR - 8) // 8 do
    local y, left = BAR + 4 + 8 * i, i % 2 == 0
    for e = 0, 1 do scanned[#scanned + 1], scanned[#scanned + 2] = (e == 0) == left and 3 or W3 - 3, y end
  end
  local arcs = {}   -- a knob's, up to each of 24 parts
  for n = 0, 24 do
    arcs[n] = {}
    for i = 0, n do local a = rad(-150 + 12.5 * i) arcs[n][2 * i + 1], arcs[n][2 * i + 2] = 32 * sin(a), -32 * cos(a) end
  end
  local fretted, frets = {}, nil
  do
  local function add(p) art[#art + 1] = p end
  local function curve(n, f) local p = {} for i = 0, n do local x, y = f(i / n) p[2 * i + 1], p[2 * i + 2] = x, y end return p end
  local TAU = 2 * math.pi
  for g = 0, 1 do   -- the serpents from the corners, under the title
    add(curve(40, function(t) local x = 10 + g * 7 + (W3 - 20 - 14 * g) * t return x, 95 - 6 * g - 50 * (2 * t - 1) ^ 8 end))
  end
  for side = -1, 1, 2 do   -- their heads, and the ribbon's ends
    local m = W3 / 2
    add(curve(18, function(t) local a, r = TAU * 1.1 * t, 9 - 6 * t return m + side * (188 - r * sin(a)), 48 + r * cos(a) - 2 end))
    add({ m + side * 100, 40, m + side * 122, 44, m + side * 112, 51, m + side * 122, 60, m + side * 96, 58 })
  end
  for g = 0, 1 do add(curve(24, function(t) return 108 + 201 * t, 40 + 18 * g + 2.5 * sin(TAU * t) end)) end
  walk = { table.unpack(art) }
  local serpent = art
  art = walk
  for g = 0, 1 do   -- the knot that has the JAG's lamps: a ring of eight corners, and two bands woven through it
    add(curve(8, function(t) return 208 + (96 - 9 * g) * sin(TAU * (t + 1 / 16)), 226 - (96 - 9 * g) * cos(TAU * (t + 1 / 16)) end))
    local r = 52 - 6 * g
    add(curve(96, function(t) local a = TAU * t return 208 + r * (0.62 * sin(a) + 0.38 * sin(3 * a)), 226 - r * (0.62 * cos(a) - 0.38 * cos(3 * a)) end))
    add(curve(96, function(t) local a = TAU * t local x, y = 0.62 * sin(a) + 0.38 * sin(3 * a), 0.62 * cos(a) - 0.38 * cos(3 * a) return 208 + r * (x - y) * 0.7071, 226 - r * (x + y) * 0.7071 end))
  end
  art = serpent
  local knots = { 182, 262, 342 }
  for i, y in ipairs(knots) do
    add(curve(36, function(t) return 208 + 33 * sin(TAU * t), y + 33 * cos(TAU * t) end))
    for g = 0, 1 do   -- a band of five loops
      local r = 27 - 5 * g
      add(curve(90, function(t) local a = TAU * (t + 0.05) return 208 + r * (0.6 * sin(a) + 0.4 * sin(4 * a)), y - r * (0.6 * cos(a) - 0.4 * cos(4 * a)) end))
    end
    for g = 0, 1 do   -- the body that winds round them
      local side = i % 2 == 0 and 1 or -1
      add(curve(20, function(t) local a = math.pi * t return 208 + side * (41 + 7 * g) * sin(a), y - (40 + 0.01 * g) * cos(a) end))
    end
  end
  local bird = { -26, 34, -27, 12, -20, -8, -6, -18, 8, -16, 18, -8, 28, -4, 35, 4, 34, 14, 28, 8, 18, 8, 10, 14, 6, 24, -4, 32, -6, 44 }
  for side = -1, 1, 2 do
    local function at(p) local q = {} for i = 1, #p, 2 do q[i], q[i + 1] = 208 - side * (39 - p[i]), 418 + p[i + 1] end return q end
    add(at(bird)) add(at({ 16, 1, 27, 2 }))
    add(at(curve(30, function(t) local a, r = TAU * 1.6 * t, 17 - 13 * t return -16 - r * cos(a), 40 + r * sin(a) end)))
    add(at(curve(14, function(t) local a = TAU * t return 9 * sin(a), 9 * cos(a) end)))
  end
  art = walk   -- one bird, large, looking at the stick
  local function big(p) local q = {} for i = 1, #p, 2 do q[i], q[i + 1] = 66 + 1.35 * p[i], 424 + 1.35 * p[i + 1] end return q end
  add(big(bird)) add(big({ 16, 1, 27, 2 }))
  add(big(curve(30, function(t) local a, r = TAU * 1.6 * t, 17 - 13 * t return -16 - r * cos(a), 40 + r * sin(a) end)))
  add(big(curve(14, function(t) local a = TAU * t return 9 * sin(a), 9 * cos(a) end)))
  art = serpent
  function frets(top)   -- the key pattern down both sides, in one stroke each
    local all = {}
    for side = -1, 1, 2 do
      local function x(v) return W3 / 2 + side * (W3 / 2 - v) end
      all[#all + 1] = { x(15), top - 8, x(15), 874, x(4), 874, x(4), top - 8 }
      local p = {}
      for y = top, 846, 28 do
        for _, q in ipairs({ { 15, 0 }, { 7, 10 }, { 7, 21 }, { 12, 16 }, { 12, 11 }, { 12, 16 }, { 7, 21 }, { 4, 28 } }) do p[#p + 1], p[#p + 2] = x(q[1]), y + q[2] end
      end
      all[#all + 1] = p
    end
    return all
  end
  end
  local function trace(p, dx, dy, colour, thick, glow)
    draw.path(p, { x = ox + dx * s, y = oy + dy * s, scale = s, colour = colour, thick = max(1, thick * s), glow = (glow or 0) * s })
  end
  local function printed(rows, x, y, dot, glow)   -- white, with a cyan and a pink copy beside it
    draw.pixels(rows, ox + (x - 2) * s, oy + y * s, dot * s, { colour = tint(pink, 0.75) })
    draw.pixels(rows, ox + (x + 2) * s, oy + (y + 1) * s, dot * s, { colour = tint(cyan, 0.75) })
    draw.pixels(rows, ox + x * s, oy + y * s, dot * s, { colour = ink, glow = (glow or 0) * s })
  end
  local links = {   -- what is connected inside, where a plug does not take its place
    cl = { { 263, 566, 316, 566 }, { 263, 626, 290, 626, 290, 686, 316, 686 }, { 263, 686, 290, 686 } },
    wc = { { 168, 680, 195, 680, 195, 556, 223, 556 }, { 263, 618, 290, 618, 290, 680, 316, 680 }, { 263, 680, 290, 680 } } }
  local function face(kind, k)   -- all that stands still
    rect(3, BAR, W3 - 6, MH - BAR - 2, { colour = "#0a4fb4", fill = true })
    trace(brushed[1], 0, 0, tint("#4fb0ff", 0.07), 2) trace(brushed[2], 0, 0, tint("#041a55", 0.28), 1.6)
    trace(scanned, 0, 0, tint("#020a2c", 0.22), 2.5)
    fretted[k.top] = fretted[k.top] or frets(k.top - 26)
    for pass = 1, 3 do
      local c = pass == 1 and tint(pink, 0.45) or pass == 2 and tint(cyan, 0.55) or tint(ink, 0.85)
      local dx, dy, thick, glow = pass == 1 and -1.8 or pass == 2 and 1.8 or 0, pass == 2 and 0.8 or 0, pass == 3 and 1.3 or 1.4, pass == 2 and 3 or 0
      for _, p in ipairs(kind == "jg" and walk or art) do trace(p, dx, dy, c, thick, glow) end
      for _, p in ipairs(fretted[k.top]) do trace(p, dx, dy, c, thick, glow) end
    end
    for _, p in ipairs(links[kind] or {}) do trace(p, 0, 0, tint(ink, 0.8), 2) end
    write("MODEL " .. k.wiard, 108, 50, 201, 2, ink, 0)
    printed(titles[kind], (W3 - wide[kind] * 1.25) / 2, 65, 1.25)
    printed(name300, (W3 - NAME * 1.45) / 2, 829, 1.45)
    draw.pixels(company, ox + (W3 - COMPANY * 1.2) / 2 * s, oy + 861 * s, 1.2 * s, { colour = tint(ink, 0.85) })
  end
  local function torn(id, seed)   -- now and then a slice of it slips
    local now = frame // 5
    if share(now * 1.7 + seed) > 0.05 then return end
    for i = 1, 3 do
      local y, h = BAR + 20 + share(now + i * 9 + seed) * (MH - BAR - 60), 3 + 12 * share(now + i * 5)
      rect(3, y, W3 - 6, h, { colour = tint(i == 2 and pink or cyan, 0.22), fill = true })
      rect(3 + share(now + i) * 200, y + h, 150, 2, { colour = tint(white, 0.5), fill = true })
    end
  end
  local function wknob(id, x, y, name)
    local r = 25
    seize(id, x - 40, y - 32, 80, 66)
    local own = held(id)
    if own then local dx, dy = dragged() if dx then place(id, grab.value + (dx - dy) / 320) end end
    local t = shareOf(id)
    pixels(fluted, 25, x + 2, y + 3, r, tint("#020a2c", 0.6))
    pixels(fluted, 25, x, y, r, "#0b0b12")
    pixels(ring, 9, x, y, 15, tint(white, 0.10))
    trace(arcs[24], x, y, tint("#041a55", 0.8), 3)
    local n = floor(24 * t + 0.5)
    if n > 0 then trace(arcs[n], x, y, own and pink or cyan, 3, own and 6 or 3) end
    local a = rad(-150 + 300 * t)
    line(x + sin(a) * 6, y - cos(a) * 6, x + sin(a) * 22, y - cos(a) * 22, white, 3.4, own and 5 or 0)
    write(own and param.text(id) or name, x - 66, y - 39, 132, 2, own and yellow or ink, 0)
  end
  local function toggle(id, x, y, names)   -- a lever, its words over it
    local n, now = #names, pick(id)
    local off = n == 3 and { -50, -14, 38 } or { -31, 31 }
    for i, t in ipairs(names) do
      local tx = x + off[i]
      local l, e = i == 1 and x - 74 or x + (off[i - 1] + off[i]) / 2, i == n and x + 74 or x + (off[i] + (off[i + 1] or 0)) / 2
      if tap(l, y - 26, e - l, 50) then param.set(id, i - 1) touched = id now = i - 1 end
      write(t, tx - 34, y - 15, 68, 2, i - 1 == now and yellow or tint(ink, 0.75), 0, i - 1 == now and 4 or 0)
    end
    pixels(disc, 9, x, y + 6, 11, "#8f9bb5") pixels(hole, 5, x, y + 6, 6, "#0b0b12")
    local tx = x + (now - (n - 1) / 2) * (n == 3 and 22 or 34)
    line(x, y + 6, tx, y + 6, "#dfe7f5", 7) pixels(disc, 9, tx, y + 6, 6, white, 2)
  end
  local function led(i, name, hue, much)
    local x = 41 + 37 * i
    pixels(disc, 9, x, 107, 7, "#061a4a")
    if much > 0.02 then pixels(disc, 9, x, 107, 5.5, tint(hue, min(1, much)), 7 * min(1, much)) end
    write(name, x - 20, 122, 40, 2, ink, 0)
  end
  local function eyes(l, r)   -- they look where it is loud
    for i, v in ipairs({ l, r }) do
      local x, much = i == 1 and 169 or 247, max(0, min(1, v))
      rect(x - 3.5, 414.5, 7, 7, { colour = much > 0.5 and pink or cyan, fill = true, glow = 3 + 10 * much })
    end
  end
  local function common(id, w, l, r)
    local kind, k = id:sub(1, 2), kindOf(id)
    draw.keep(string.format("wiard%s %.1f %.1f %.3f", kind, ox, oy, s), function() face(kind, k) end)
    torn(id, #id + id:byte(1) + id:byte(3) * 31)
    if l then eyes(l, r) end
  end
  local function knobs(id, left, right)
    for i, n in ipairs(left) do wknob(id .. "." .. n[1], LEFT, 184 + (i - 1) * 67, n[2]) end
    for i, n in ipairs(right) do wknob(id .. "." .. n[1], RIGHT, 184 + (i - 1) * 67, n[2]) end
  end
  function bodies.en(id, w)
    local a, b = meter.get(id .. ".pos1"), meter.get(id .. ".pos2")
    common(id, w, a / 10, b / 10)
    for i = 1, 4 do led(i, tostring(2 * i), green, a - 2 * i + 1) led(i + 4, tostring(2 * i), green, b - 2 * i + 1) end
    knobs(id, { { "a1", "A" }, { "d1", "D" }, { "am1", "AMOD" }, { "dm1", "DMOD" }, { "mixmod", "MIXMOD" } }, { { "a2", "A" }, { "d2", "D" }, { "am2", "AMOD" }, { "dm2", "DMOD" }, { "mix", "MIX" } })
    toggle(id .. ".mode1", LEFT, 502, { "AR", "AD", "CYCLE" }) toggle(id .. ".mode2", RIGHT, 502, { "AR", "AD", "CYCLE" })
  end
  local function sign(v) return v >= 0 and green or red, abs(v) / 4 end
  function bodies.bo(id, w)
    local l, r = meter.get(id .. ".l1"), meter.get(id .. ".l2")
    common(id, w, l, r)
    for n = 1, 2 do
      led(4 * n - 3, "F", "#7fd0ff", n == 1 and l or r)
      for i, o in ipairs({ "tri", "saw", "sqr" }) do led(4 * n - 3 + i, ({ "T", "SW", "SQ" })[i], sign(meter.get(id .. "." .. o .. n))) end
    end
    knobs(id, { { "f1", "FREQ" }, { "p1", "PEAK" }, { "t1", "TYPE" }, { "m1", "MOD" }, { "r1", "LFO 1" } }, { { "f2", "FREQ" }, { "p2", "PEAK" }, { "t2", "TYPE" }, { "m2", "MOD" }, { "r2", "LFO 2" } })
    toggle(id .. ".range1", LEFT, 502, { "LOW", "HIGH" }) toggle(id .. ".range2", RIGHT, 502, { "LOW", "HIGH" })
  end
  function bodies.mi(id, w)
    local l, r = meter.get(id .. ".l1"), meter.get(id .. ".l2")
    common(id, w, l / 8, r / 8)
    for n = 1, 2 do
      local db = 20 * log(max(n == 1 and l or r, 1e-4), 10)   -- 0 dB is a volt
      for i, t in ipairs({ "-10", "0", "+10", "+20" }) do led(4 * n - 4 + i, t, i < 3 and green or i == 3 and yellow or red, (db - (10 * i - 20)) / 3 + 0.5) end
    end
    knobs(id, { { "x11", "X1" }, { "x21", "X2" }, { "y1", "Y" }, { "z1", "Z" }, { "log1", "LIN-LOG" } }, { { "x12", "X1" }, { "x22", "X2" }, { "y2", "Y" }, { "z2", "Z" }, { "log2", "LIN-LOG" } })
    toggle(id .. ".ring1", LEFT, 502, { "VCA", "RING" }) toggle(id .. ".ring2", RIGHT, 502, { "VCA", "RING" })
  end
  function bodies.wo(id, w)
    common(id, w, meter.get(id .. ".l1") * 1.6, meter.get(id .. ".l2") * 1.6)
    for n = 1, 2 do
      led(4 * n - 3, "LR", red, meter.get(id .. ".lfo" .. n) / 10) led(4 * n - 2, "ST", red, meter.get(id .. ".step" .. n) / 10)
      led(4 * n - 1, "SM", red, meter.get(id .. ".smcv" .. n) / 8) led(4 * n, "B", red, meter.get(id .. ".l" .. n) * 1.8)
    end
    knobs(id, { { "r1", "LFO RATE" }, { "s1", "SMOOTH" }, { "w1", "WOGGLE" }, { "t1", "TIME" }, { "c1", "CLUSTER" } }, { { "r2", "LFO RATE" }, { "s2", "SMOOTH" }, { "w2", "WOGGLE" }, { "t2", "TIME" }, { "c2", "CLUSTER" } })
  end
  local function pushed(id, x, y, r, name)   -- on while it is held
    if tap(x - r - 6, y - r - 6, 2 * r + 12, 2 * r + 12) then touched = id grab = { id = id, x = px, y = py, value = 0, moved = false } param.set(id, 1)
    elseif param.get(id) > 0.5 and not held(id) then param.set(id, 0) end
    local on = param.get(id) > 0.5
    pixels(disc, 9, x, y, r, "#a9b4cb") pixels(disc, 9, x, y, r * 0.78, "#0b0b12") pixels(disc, 9, x, y, r * (on and 0.5 or 0.58), on and "#8f9bb5" or "#dfe7f5")
    write(name, x - 50, y - r - 11, 100, 2, ink, 0)
  end
  function bodies.sq(id, w)
    local now = 1
    for i = 1, 8 do if meter.get(id .. ".g" .. i) > 5 then now = i end end
    common(id, w, now < 5 and 1 or 0.1, now > 4 and 1 or 0.1)
    for i = 1, 8 do led(i, tostring(i), red, i == now and 1 or 0) end
    knobs(id, { { "s1", "1" }, { "s2", "2" }, { "s3", "3" }, { "s4", "4" }, { "select", "SELECT" } }, { { "s5", "5" }, { "s6", "6" }, { "s7", "7" }, { "s8", "8" }, { "slide", "SLIDE" } })
    pushed(id .. ".reset", LEFT, 510, 15, "RESET")
  end
  local points = { blue, "#20d8c0", green, "#a070ff", red, "#ff70c0", white, orange }
  function bodies.jg(id, w)
    common(id, w)
    local cx, cy = 208, 226
    for i = 1, 8 do   -- 1 at the bottom, and on clockwise
      local a, much = rad(180 + 45 * (i - 1)), min(1, meter.get(id .. ".j" .. i) / 10)
      local x, y = cx + 91 * sin(a), cy - 91 * cos(a)
      pixels(disc, 9, x, y, 11, "#061a4a")
      if much > 0.02 then pixels(disc, 9, x, y, 9, tint(points[i], much), 9 * much) end
      write(tostring(i), cx + 69 * sin(a) - 10, cy - 69 * cos(a), 20, 2.5, ink, 0)
    end
    local much = min(1, meter.get(id .. ".dome") / 10)
    pixels(disc, 9, cx, cy, 11, "#061a4a")
    if much > 0.02 then pixels(disc, 9, cx, cy, 9, tint(yellow, much), 9 * much) end
    wknob(id .. ".freq", 60, 190, "LFO FREQ")
    pushed(id .. ".button", 357, 190, 27, "GATE")
    if meter.get(id .. ".gate") > 5 then pixels(ring, 9, 357, 190, 24, cyan, 8) end
    toggle(id .. ".mode", LEFT, 356, { "REP", "MOM", "LATCH" }) toggle(id .. ".polar", RIGHT, 356, { "+/-5V", "0-10V" })
    toggle(id .. ".set", 348, 470, { "AND", "OR" })
    rect(66 - 4.5, 424 - 4.5, 9, 9, { colour = cyan, fill = true, glow = 9 })
    -- the stick: it stays where it is left, two taps bring it back
    local kx, ky, x, y, r = id .. ".x", id .. ".y", 208, 440, 66
    if seize(kx, x - r, y - r, 2 * r, 2 * r) and last.at == -100 then letGo(ky) end
    if held(kx) and dragged() then
      local function to(v) return max(-1, min(1, v)) end
      param.set(kx, to(((px - ox) / s - x) / 44)) param.set(ky, to((y - (py - oy) / s) / 44))
    end
    local a, b, own = param.at(kx), param.at(ky), held(kx)
    pixels(cap, 15, x, y, 62, "#0b0b12") pixels(rim, 15, x, y, 62, tint(own and pink or cyan, 0.7), own and 6 or 2)
    line(x, y, x + 44 * a, y - 44 * b, "#8f9bb5", 13)
    pixels(disc, 9, x + 44 * a, y - 44 * b, 17, "#dfe7f5", own and 6 or 0) pixels(disc, 9, x + 44 * a, y - 44 * b, 10, white)
    write(own and param.text(kx) .. " " .. param.text(ky) or "X  Y", x - 70, y - 75, 140, 2, own and yellow or ink, 0)
  end
  local function loud(id)   -- the four lamps of a level, 0 dB a volt
    local db = 20 * log(max(meter.get(id .. ".l1"), 1e-4), 10)
    for i, t in ipairs({ "-10", "0", "+10", "+20" }) do led(4 + i, t, i < 3 and green or i == 3 and orange or red, (db - (10 * i - 20)) / 3 + 0.5) end
  end
  function bodies.cl(id, w)
    common(id, w, meter.get(id .. ".ar") / 10, meter.get(id .. ".l1") / 4)
    for i, o in ipairs({ "sine", "tri", "pul" }) do led(i, ({ "SN", "TR", "PU" })[i], sign(meter.get(id .. "." .. o))) end
    led(4, "G", yellow, meter.get(id .. ".ar") / 10) loud(id)
    knobs(id, { { "coarse", "COARSE" }, { "fc1", "FC1" }, { "pulse", "PULSE" }, { "pwm", "PWM" }, { "attack", "ATTACK" } }, { { "fine", "FINE" }, { "synch", "SYNCH" }, { "lin", "LIN" }, { "vol", "VOL" }, { "release", "RELEASE" } })
    toggle(id .. ".range", LEFT, 502, { "LOW", "HIGH" })
  end
  function bodies.wc(id, w)
    common(id, w, meter.get(id .. ".ar") / 10, meter.get(id .. ".l1") / 5)
    local wave, bank = floor(meter.get(id .. ".w") + 0.5), floor(meter.get(id .. ".b") + 0.5)
    for i = 0, 3 do led(1 + i, tostring(8 >> i), green, wave >> 3 - i & 1) led(5 + i, tostring(8 >> i), red, bank >> 3 - i & 1) end
    write("WAVE", 14, 107, 54, 2, ink, 0) write("BANK", 349, 107, 54, 2, ink, 0)
    knobs(id, { { "coarse", "COARSE" }, { "fc1", "FC1" }, { "wave", "WAVE" }, { "wenv", "WAVE ENV" }, { "attack", "ATTACK" } }, { { "fine", "FINE" }, { "synch", "SYNCH" }, { "bank", "BANK" }, { "vol", "VOL" }, { "release", "RELEASE" } })
    toggle(id .. ".range", LEFT, 502, { "LOW", "HIGH" }) toggle(id .. ".swing", RIGHT, 502, { "10V", "+/-5V" })
  end
  function bodies.om(id, w)
    local level, m = meter.get(id .. ".l1"), meter.get(id .. ".m")
    common(id, w, level / 5, level / 5)
    for i, t in ipairs({ "LP", "BP", "HP", "AP" }) do led(i, t, yellow, max(0, 1 - abs(m - i + 1))) end
    loud(id)
    knobs(id, { { "coarse", "COARSE" }, { "m12", "1-2 MIX" }, { "m34", "3-4 MIX" }, { "f1", "F CONT 1" }, { "mode", "MODE" } }, { { "fine", "FINE" }, { "q", "Q" }, { "qm", "Q MOD" }, { "lin", "LINEAR" }, { "f2", "F CONT 2" } })
    toggle(id .. ".phase", LEFT, 502, { "+", "-" }) toggle(id .. ".mixin", RIGHT, 502, { "OFF", "MIX" })
  end
  function wiardJack(j)   -- a nut, and a triangle beside it: full into it, hollow out of it
    local d, x, y = j.def, j.def[3], j.def[4]
    local c = colourOf[d[5]]
    local wanted = pull and (pull.from and not j.out or pull.into and j.out) or sel and sel.out ~= j.out
    local lit = wanted and frame % 30 < 18 or sel == j
    if d[6] and x < 300 then line(x + 20, y, x + 74, y, ink, 5) end   -- the multiple's bar
    write(d[2], x - 46, y - 28, 92, 2, ink, 0)
    pixels(disc, 9, x, y, 19, "#a9b4cb") pixels(disc, 9, x, y, 16, "#4a536b")
    pixels(ring, 9, x, y, 16, lit and white or c, lit and 6 or 2)
    local v = j.out and meter.get(j.id) or 0
    local hue, much = lamp(v)
    pixels(hole, 5, x, y, 9, "#04040a")
    if much > 0.02 then pixels(hole, 5, x, y, 9, tint(hue, much), 5 * much) end
    if not d[6] then
      local tx = x + 27
      if j.out then trace(hollow, tx, y, ink, 1.6)
      else for i = 0, 4 do rect(tx + 2 * i, y - 1 - 1.3 * i, 2, 2 + 2.6 * i, { colour = ink, fill = true }) end end
    end
  end
end)()

-- ---- modules that are folders: a processor.dsp, and perhaps a panel.lua (scripture/brain/cells/modular-folder.md) -----
;(function()
  for id, k in pairs(own) do
    k.id, k.places, k.jacks, k.at = id, 1, { ins = k.ins, outs = k.outs }, {}
    k.ins, k.outs = {}, {}
    for i = 1, 16 do ranges[id .. ".k" .. i] = { 0, 1, 1, true } end
  end
  local function kindOfJack(name, said)
    if colourOf[said] then return said end
    for _, g in ipairs({ { "clock", "clock" }, { "clk", "clock" }, { "gate", "gate" }, { "trig", "trigger" }, { "reset", "trigger" }, { "cv", "cv" }, { "voct", "cv" }, { "env", "cv" }, { "mod", "cv" } }) do
      if name:lower():find(g[1], 1, true) then return g[2] end
    end
    return "audio"
  end
  local function copied(t) local c = {} for n, v in pairs(t) do c[n] = v end return c end
  local function hue(c, otherwise)
    if type(c) ~= "string" then return otherwise end
    return ({ pink = pink, cyan = cyan, blue = blue, violet = violet, red = red, orange = orange, yellow = yellow, green = green, white = white, dim = dim })[c] or c:match("^#%x%x%x%x%x%x$") or otherwise
  end
  local function finite(v, low, high, otherwise) v = tonumber(v) return v and v == v and max(low, min(high, v)) or otherwise end

  -- what a panel.lua can use: its own copies, so that nothing it does to them reaches the rack
  local function world(k)
    local id = k.id
    local function param_(name) return k.at[name] and k.at[name] or error("no knob, button or switch \"" .. tostring(name) .. "\" in processor.dsp", 3) end
    local function about(name) return k.info.knobs[param_(name)] end
    local e = { math = copied(math), string = copied(string), table = copied(table), ipairs = ipairs, pairs = pairs, next = next, select = select, tonumber = tonumber, tostring = tostring, type = type, error = error,
      pink = pink, cyan = cyan, blue = blue, violet = violet, red = red, orange = orange, yellow = yellow, green = green, white = white, dim = dim, night = night,
      H = MH, HP = HP, tint = tint, rect = function(x, y, w, h, o) rect(x, y, w, h, copied(o or {})) end, line = line, write = write, path = path, tap = tap, over = over, box = box, name = k.folder, slot = tonumber(id:sub(3)) }
    function e.circle(x, y, r, o) local c = copied(o or {}) c.thick, c.glow = max(1, (c.thick or 1) * s), (c.glow or 0) * s draw.circle(ox + x * s, oy + y * s, r * s, c) end
    function e.pixels(rows, x, y, dot, colour, glow) draw.pixels(rows, ox + x * s, oy + y * s, dot * s, { colour = colour, glow = (glow or 0) * s }) end
    function e.image(file, x, y, dot) return draw.image(k.folder, file, ox + x * s, oy + y * s, (dot or 1) * s) end
    function e.read(file) return folder.text(k.folder, file) end
    function e.pointer() return (px - ox) / s, (py - oy) / s, down end
    function e.frame() return frame end
    function e.share(name)   -- 0 to 1 of its range
      local t, c = param.at(id .. ".k" .. param_(name)), about(name)
      if t >= 0 then return t end   -- (not known yet: where the program begins)
      if #c.menu > 0 or c.max == c.min then return 0 end
      return c.log and log(c.init / c.min) / log(c.max / c.min) or (c.init - c.min) / (c.max - c.min)
    end
    function e.value(name)                                                          -- as the program has it
      local c, t = about(name), e.share(name)
      if #c.menu > 0 then return min(#c.menu - 1, floor(t * #c.menu)) end
      local v = c.log and c.min * (c.max / c.min) ^ t or c.min + (c.max - c.min) * t
      if c.step > 0 and (not c.log or c.step >= 1) then v = c.min + floor((v - c.min) / c.step + 0.5) * c.step end
      return v
    end
    function e.set(name, t) param.set(id .. ".k" .. param_(name), max(0, min(1, t))) end
    function e.text(name) return param.text(id .. ".k" .. param_(name)) end
    function e.meter(name)
      for i, g in ipairs(k.info.meters) do if g.id == name then return meter.get(id .. ".g" .. i) end end
      error("no bargraph \"" .. tostring(name) .. "\" in processor.dsp", 2)
    end
    function e.volts(name)   -- what is on a jack now
      for i, j in ipairs(k.info.outs) do if j[1] == name then return meter.get(id .. ".o" .. i) end end
      for i, j in ipairs(k.info.ins) do if j[1] == name then local o = from(jacks[id .. ".i" .. i]) return o and meter.get(o.id) or 0 end end
      error("no jack \"" .. tostring(name) .. "\" in processor.dsp", 2)
    end
    function e.plugged(name)
      for i, j in ipairs(k.info.ins) do if j[1] == name then return from(jacks[id .. ".i" .. i]) ~= nil end end
      return false
    end
    function e.knob(name, x, y, r, colour, label)
      local c = about(name)
      turn(id .. ".k" .. param_(name), x, y, r or 34, hue(colour, k.colour), label == nil and c.id or label, c.min < 0 and c.max > 0 and -c.min / (c.max - c.min) or nil)
    end
    function e.switch(name, x, y, w, h, colour, label)   -- a tap: the next of a menu, on or off
      local c, kid = about(name), id .. ".k" .. param_(name)
      local n, col = max(2, #c.menu), hue(colour, k.colour)
      local now = min(n - 1, floor(param.at(kid) * n))
      if tap(x, y, w, h) then touched = kid now = (now + 1) % n param.set(kid, #c.menu > 0 and (now + 0.5) / n or now) end
      box(x, y, w, h, col, #c.menu == 0 and now == 1)
      if #c.menu > 0 then write(label or c.id, x + 4, y + h * 0.28, w - 8, 2, tint(col, 0.9), 0) write(param.text(kid), x + 4, y + h * 0.68, w - 8, 2.5, white, 0)
      else write(label or c.id, x + 4, y + h / 2, w - 8, 2.5, white, 0) end
    end
    function e.button(name, x, y, w, h, colour, label)   -- on while it is held
      local kid = id .. ".k" .. param_(name)
      if tap(x, y, w, h) then touched = kid grab = { id = kid, x = px, y = py, value = 0, moved = false } param.set(kid, 1)
      elseif param.get(kid) > 0.5 and not held(kid) then param.set(kid, 0) end
      box(x, y, w, h, hue(colour, k.colour), param.get(kid) > 0.5)
      write(label or about(name).id, x + 4, y + h / 2, w - 8, 2.5, white, 0)
    end
    return e
  end

  -- without a panel.lua, or without places in it: as many columns as are needed, the jacks in rows below
  local function layout(k)
    local info, face = k.info, k.face or {}
    local n = #info.knobs
    local cols = n <= 1 and 1 or n <= 6 and 2 or n <= 12 and 3 or 4
    k.hp = finite(face.hp, 4, 60, max(math.ceil(cols * 118 / HP), min(8, math.ceil(max(#info.ins, #info.outs) * 76 / HP)), 5))
    local w = k.hp * HP
    local each = max(1, floor(w / 76))
    local y = MH - 64
    for _, which in ipairs({ "outs", "ins" }) do
      local all, places = info[which], type(face[which]) == "table" and face[which] or {}
      local rows = math.ceil(#all / each)
      k[which] = {}
      for i, j in ipairs(all) do
        local row = (i - 1) // each
        local many = min(each, #all - row * each)
        local d, p = k.jacks[which][i], type(places[j[1]]) == "table" and places[j[1]] or {}
        d[2] = tostring(p.label or j[1]):upper():gsub("_", " ")
        d[3], d[4] = finite(p[1], 0, w, w * ((i - 1) % each + 0.5) / many), finite(p[2], BAR, MH, y - (rows - 1 - row) * 88)
        d[5] = kindOfJack(j[1], p.kind or j[2])
        k[which][i] = d
      end
      if rows > 0 then y = y - rows * 88 - 6 end
    end
    k.cols, k.floor = cols, y - 40
  end

  local function rebuild(k)
    k.info, k.face, k.wrong, k.at = folder.table(k.folder), nil, nil, {}
    k.name, k.colour, k.ins, k.outs = k.folder:upper(), cyan, {}, {}
    if not k.info then return end
    for i, c in ipairs(k.info.knobs) do k.at[c.id] = i end
    k.world = world(k)
    k.world.W = 0
    local face, wrong = folder.run(k.folder, "panel.lua", k.world)
    if wrong then k.wrong = wrong elseif type(face) == "table" then k.face = face elseif face ~= nil then k.wrong = "PANEL.LUA GIVES NO TABLE BACK" end
    face = k.face or {}
    k.name = tostring(face.name or k.info.name ~= "" and k.info.name or k.folder):upper():gsub("_", " "):sub(1, 24)
    k.colour = hue(face.colour, cyan)
    layout(k)
    k.world.W = k.hp * HP
  end
  function freshen()
    for id, k in pairs(own) do
      if here(id) then
        local name = param.text(id .. ".prog")
        if name ~= k.folder or not k.stamp or frame - k.seen > 30 then
          k.seen = frame
          local stamp = folder.stamp(name)
          if name ~= k.folder or stamp ~= k.stamp then k.folder, k.stamp = name, stamp rebuild(k) end
        end
      end
    end
  end

  local function plain(k, id, w)
    local info = k.info
    local n, top, cols = #info.knobs, BAR + 40, k.cols
    if #info.meters > 0 then
      for i, g in ipairs(info.meters) do
        local y, v = k.floor - (#info.meters - i) * 34 + 6, meter.get(id .. ".g" .. i)
        write(g.id, 12, y - 12, w - 24, 2, tint(white, 0.8), -1)
        rect(12, y - 4, w - 24, 10, { colour = tint(k.colour, 0.15), fill = true })
        rect(12, y - 4, (w - 24) * max(0, min(1, (v - g.min) / max(1e-9, g.max - g.min))), 10, { colour = k.colour, fill = true })
      end
    end
    local rows, floor_ = math.ceil(n / cols), k.floor - #info.meters * 34
    local cell = min(170, (floor_ - top) / max(1, rows))
    for i, c in ipairs(info.knobs) do
      local x, y = w * ((i - 1) % cols + 0.5) / cols, top + cell * ((i - 1) // cols + 0.5)
      if c.kind == "b" then k.world.button(c.id, x - 48, y - 24, 96, 48)
      elseif c.kind == "c" or #c.menu > 0 then k.world.switch(c.id, x - 52, y - 28, 104, 56)
      else k.world.knob(c.id, x, y, min(34, cell * 0.24)) end
    end
  end
  function bodies.ow(id, w)
    local k, state = own[id], param.text(id .. ".run")
    if k.info and k.face and k.face.face and not k.wrong then
      draw.keep(string.format("own%s %s %d %.1f %.1f %.4f", id, k.folder, k.stamp, ox, oy, s), function() local _, wrong = folder.guard(k.face.face, w, MH) if wrong then k.wrong = wrong end end)
    end
    if k.info then
      if k.face and k.face.draw and not k.wrong then
        local _, wrong = folder.guard(k.face.draw, w, MH)
        if wrong then k.wrong = wrong core.log(k.folder .. ": " .. wrong) end
      else plain(k, id, w) end
    end
    if k.wrong then write(k.wrong, 10, MH - 30, w - 20, 2, frame % 60 < 40 and red or orange, 0) end
    if pick(id .. ".prog") == 0 then
      if tap(0, BAR, w, MH - BAR) then touched = false listAt = 0 menu = { kind = "folders", id = id } end
      write("TAP TO CHOOSE A MODULE", 10, MH / 2, w - 20, 3, cyan, 0)
    elseif state ~= "PLAYS" then
      write(state == "-" and "STARTING" or state, 10, k.info and MH - 14 or MH / 2, w - 20, k.info and 2 or 3, state == "COMPILING..." and yellow or red, 0)
      if not k.info then write(k.folder or "", 10, MH / 2 - 40, w - 20, 3, white, 0) end
    end
  end
end)()

local function module(m, w)
  local id, k = m.id, kindOf(m.id)
  local c = k.colour
  rect(1, 0, w - 2, MH, { colour = "#0a0918", fill = true })
  rect(1, 0, w - 2, BAR, { colour = tint(c, 0.26), fill = true })
  rect(1, 0, w - 2, MH, { colour = tint(c, shift and shift.id == id and 1 or 0.6), thick = 2 })
  write((k.places == 1 or id:sub(1, 2) == "mu" and w < 100) and k.name or k.name .. (id:sub(3) == "1" and not here(id:sub(1, 2) .. "2") and "" or " " .. id:sub(3)), 8, BAR / 2, w - (w > 200 and 112 or 46), 3, white, -1)
  if w > 200 then   -- a place to the left, to the right
    for way = -1, 1, 2 do
      local x = way < 0 and w - 102 or w - 69
      if tap(x, 0, 32, BAR) then touched = false step(id, way) end
      write(way < 0 and "<" or ">", x, BAR / 2, 32, 3, tint(white, 0.8), 0)
    end
  end
  local ask = asking("x" .. id)
  if tap(w - 36, 0, 36, BAR) then touched = false if twice("x" .. id) then remove(id) return else say("ONCE MORE TO TAKE " .. short(id) .. " OUT") end end
  if ask then rect(w - 36, 1, 34, BAR - 2, { colour = red, fill = true, glow = 8 }) end
  write(ask and "?" or "X", w - 36, BAR / 2, 34, 3, ask and white or tint(white, 0.6), 0)
  bodies[id:sub(1, 2)](id, w)
  if k.written then logo(id, w) end
  for _, j in ipairs(k.ins) do (k.wiard and wiardJack or jackAt)(jacks[id .. "." .. j[1]]) end
  for _, j in ipairs(k.outs) do (k.wiard and wiardJack or jackAt)(jacks[id .. "." .. j[1]]) end
end

-- ---- the cables ---------------------------------------------------------------------------------------
local function cable(x1, y1, x2, y2, c, alpha, bright, u)   -- in the page's pixels; it hangs
  local sag, to = min(190 * u, 40 * u + 0.28 * (abs(x2 - x1) + 0.4 * abs(y2 - y1))), {}
  for i = 0, 20 do
    local t = i / 20
    to[#to + 1] = x1 + (x2 - x1) * t
    to[#to + 1] = y1 + (y2 - y1) * t + 4 * sag * t * (1 - t)
  end
  draw.path(to, { colour = tint("#000000", 0.55 * alpha), thick = 12 * u })
  draw.path(to, { colour = tint(c, (0.62 + 0.38 * bright) * alpha), thick = 7 * u, glow = 12 * bright * alpha * u })
end
local function plugAt(x, y, c, u, alpha)
  draw.rect(x - 9 * u, y - 9 * u, 18 * u, 18 * u, { colour = tint(c, alpha), fill = true })
  draw.rect(x - 4 * u, y - 4 * u, 8 * u, 8 * u, { colour = night, fill = true })
end
local function nearest(x, y, u, wantsOut)
  local best, to = 46 * u, nil
  for id, p in pairs(spots) do
    if wantsOut == nil or (jacks[id].out or false) == wantsOut then
      local d = sqrt((p[1] - x) ^ 2 + (p[2] - y) ^ 2)
      if d < best then best, to = d, jacks[id] end
    end
  end
  return to, best
end

local function hands(u)   -- plugs taken, carried and let go; before the modules see the pointer
  if pressed then
    local j, d = nearest(px, py, u)
    if j and d < 32 * u then
      pull = { jack = j, x = px, y = py, moved = false }
      if j.out then pull.from = j else
        local o = from(j)
        if o and here(o.module) then pull.from, pull.old = o, j else pull.into = j end
      end
      pressed = false
      touched = nil
    end
  end
  if not pull then return end
  if down then
    lastX, lastY = px, py
    if abs(px - pull.x) + abs(py - pull.y) > 14 * u then pull.moved, sel = true, nil end
    return
  end
  local p = pull
  pull = nil
  if p.moved then
    if p.from then
      local into = nearest(lastX, lastY, u, false)
      if p.old and into ~= p.old then unplug(p.old) say("UNPLUGGED " .. nameJack(p.old)) end
      if into and into ~= p.old then plug(p.from, into) end
    else plug(nearest(lastX, lastY, u, true), p.into) end
  elseif sel and (sel.out or false) ~= (p.jack.out or false) then
    plug(sel.out and sel or p.jack, sel.out and p.jack or sel)
    sel = nil
  else sel = sel ~= p.jack and p.jack or nil end
end

-- a scroll bar: `at` of `most` out of sight, `part` of the whole seen; dragged by its handle, a tap beside it goes there
local function scrollbar(id, x, y, w, h, at, most, part, c)
  local flat = w > h
  local long = flat and w or h
  local size = max(90, long * part)
  local room, p = long - size, flat and (px - ox) / s - x or (py - oy) / s - y
  local start = room * at / most
  if tap(x, y, w, h) then
    rail = { id = id, off = p >= start and p <= start + size and p - start or size / 2 }
    pressed = false
  end
  if not down then rail = nil end
  local own = rail and rail.id == id
  if own then at = max(0, min(most, (p - rail.off) / room * most)) start = room * at / most end
  rect(x, y, w, h, { colour = "#070714", fill = true }) rect(x, y, w, h, { colour = tint(c, 0.35), thick = 1.5 })
  local bx, by, bw, bh = x + (flat and start or 5), y + (flat and 5 or start), flat and size or w - 10, flat and h - 10 or size
  rect(bx, by, bw, bh, { colour = tint(c, own and 0.9 or 0.45), fill = true, glow = own and 6 or 0 })
  for i = -1, 1 do   -- its grip
    if flat then rect(bx + bw / 2 + i * 12 - 2, by + 6, 4, bh - 12, { colour = night, fill = true }) else rect(bx + 6, by + bh / 2 + i * 12 - 2, bw - 12, 4, { colour = night, fill = true }) end
  end
  return at
end

-- ---- over the page ------------------------------------------------------------------------------------
local function sheet(name, w, h, c)
  local x, y = (W - w) / 2, (H - h) / 2
  rect(-500, -500, W + 1000, H + 1000, { colour = "#04040cc0", fill = true })
  rect(x, y, w, h, { colour = "#0b0920", fill = true }) rect(x, y, w, h, { colour = c, thick = 3 })
  write(name, x + 24, y + 36, w - 260, 5, white, -1)
  if button("CLOSE", x + w - 180, y + 12, 164, 50, red) or pressed and not over(x, y, w, h) then menu, pressed = nil, false end
  return x + 20, y + 80, w - 40, h - 100
end
local listed
local menus = {}
-- a list's scroll bar when it has more rows than fit; the width left for the list
function listed(id, x, y, w, rows, fit, cell, c)
  local most = rows - fit
  if most <= 0 then listAt = 0 return w end
  listAt = floor(scrollbar(id, x + w - RAIL, y, RAIL, fit * cell - 8, min(listAt, most), most, fit / rows, c) + 0.5)
  return w - RAIL - 10
end
function menus.pick()
  local m, all = menu, options(menu.id)
  local rows, cell, fit = math.ceil(#all / 4), 68, 12
  local x, y, w = sheet(m.title, 1200, 110 + max(1, min(fit, rows)) * cell, m.c)
  if not menu then return end
  local v = floor((core.get(m.id) or 0) + 0.5)
  w = listed("pick", x, y, w, rows, fit, cell, m.c)
  for i, o in ipairs(all) do
    local row = (i - 1) // 4 - listAt
    local bx, by = x + (i - 1) % 4 * w / 4, y + row * cell
    if row < 0 or row >= fit then
    elseif tap(bx, by, w / 4 - 8, cell - 8) then core.set(m.id, o[1]) menu = nil return
    else
      box(bx, by, w / 4 - 8, cell - 8, m.c, o[1] == v)
      write(o[2], bx + 8, by + cell / 2 - 4, w / 4 - 24, 3, white, 0)
    end
  end
end
local offers = { { "co", "FILTER, THROUGH-ZERO OSCILLATOR, LOCK-IN DETECTOR" }, { "bx", "BOXCAR AVERAGER: ARITHMETIC ON TWO SIGNALS" }, { "mc", "NOTES IN: FOUR CV, FOUR GATES, CLOCK" }, { "mu", "ONE TO THREE, TWICE" }, { "io", "MIXER STRIPS IN AND OUT, LEVELS MATCHED" }, { "cm", "CV AND GATES OUT AS NOTES" },
  { "ba", "TEN STEPS: CLOCK, RESET, CV, GATE, TRIGGER AND EOC" },
  { "vo", "OSCILLATOR: FIVE WAVES, SYNC, FM, PWM" }, { "vf", "FILTER: FOUR POLES, RESONANCE, DRIVE" }, { "ad", "ENVELOPE FROM A GATE" }, { "lf", "SLOW WAVES, SAMPLE AND HOLD, NOISE" }, { "va", "A CV OPENS IT" }, { "mx", "FOUR INTO ONE, AUDIO OR CV" }, { "fl", "SIX MODELS: MOOG, DIODE, KORG 35, OBERHEIM" } }
table.insert(offers, 7, { "dc", "A GEIGER TUBE: CHANCE FROM RADIOACTIVE DECAY" })
table.insert(offers, 7, { "fv", "REVERB CHIP OF MANY PEDALS: 16 EFFECTS, AND YOUR OWN" })
for _, o in ipairs({ { "en", "WIARD 331: TWO ENVELOPES THAT CAN CYCLE, AN ADSR OF BOTH" }, { "bo", "WIARD 352: TWO VACTROL FILTERS, VCA TO SCREAM, TWO LFOS" },
  { "mi", "WIARD 361: MIX, PAN, FADE, RING MODULATE, TWICE" }, { "wo", "WIARD 371: STEPPED, SMOOTH AND WOGGLED CHANCE" },
  { "sq", "WIARD 321: EIGHT STEPS, QUANTIZER, SLIDE, OTHER ORDERS" }, { "jg", "WIARD 311C: JOYSTICK ROUND EIGHT POINTS, LFO, GATE" }, { "cl", "WIARD 341: OSCILLATOR WITH ITS ENVELOPE AND VCA" },
  { "wc", "WIARD 342: 256 CURVES TO SWEEP AND SHAPE WITH" }, { "om", "WIARD 351: LOW, BAND, HIGH, ALL-PASS BY A VOLTAGE" } }) do offers[#offers + 1] = o end
offers[#offers + 1] = { "bd", "BUCKET BRIGADE: FLANGER, ECHO, PLUCKED STRINGS" }
offers[#offers + 1] = { "ow", "YOUR OWN: A FOLDER WITH A PROGRAM AND A PANEL" }
table.insert(offers, 7, { "sc", "TWO CHANNELS TO LOOK AT ANY CABLE WITH" })
-- the FV-1's programs, eight to a page: the cell writes the names of the page that is asked for
function menus.effects()
  local id, page = menu.id, pick("fv.page")
  local x, y, w = sheet("EFFECT", 1300, 610, green)
  if not menu then return end
  local own = page >= OWN / 8
  if key("BUILT IN", x, y, w / 2 - 10, 60, green, not own) then param.set("fv.page", 0) return end
  if key("YOUR OWN", x + w / 2, y, w / 2 - 10, 60, cyan, own) then param.set("fv.page", OWN // 8) return end
  local any = false
  for i = 1, 8 do
    local name = param.text("fv.n" .. i)
    local bx, by = x + (i - 1) % 2 * w / 2, y + 76 + (i - 1) // 2 * 84
    if name ~= "-" then
      any = true
      box(bx, by, w / 2 - 10, 76, own and cyan or green, pick(id) == page * 8 + i - 1)
      write(name, bx + 14, by + 38, w / 2 - 38, 3, white, -1)
      if tap(bx, by, w / 2 - 10, 76) then param.set(id, page * 8 + i - 1) menu = nil return end
    end
  end
  if not any then
    write(own and page == OWN // 8 and "PUT .SPN, .BIN OR .HEX FILES INTO TWONK/FV1" or "NO MORE", x, y + 220, w - 10, 3, tint(white, 0.6), 0)
  end
  local low, high = own and OWN // 8 or 0, own and 19 or (BUILT - 1) // 8
  if page > low and key("< BACK", x, y + 420, w / 2 - 10, 60, green) then param.set("fv.page", page - 1) end
  if page < high and any and key("MORE >", x + w / 2, y + 420, w / 2 - 10, 60, green) then param.set("fv.page", page + 1) end
end
function menus.add()
  local half = math.ceil(#offers / 2)
  local cell = min(98, (H - 110) / half)   -- as many as there are fit the page
  local x, y, w = sheet("ADD A MODULE", 1700, 100 + half * cell, cyan)
  for i, o in ipairs(offers) do
    local k, free, n = kinds[o[1]], nil, 0
    for _, id in ipairs(list) do if id:sub(1, 2) == o[1] then n = n + 1 if not free and not here(id) then free = id end end end
    local bx, by, bw = x + (i > half and w / 2 or 0), y + (i - 1) % half * cell, w / 2 - 10
    if tap(bx, by, bw, cell - 8) then
      if o[1] == "ow" then listAt = 0 menu = { kind = "folders" } return end
      if free then add(free) menu = nil return end
      say("NO MORE OF THOSE")
    end
    box(bx, by, bw, cell - 8, free and k.colour or dim, false)
    write(k.name, bx + 20, by + cell * 0.31, bw - 40, 5, free and white or dim, -1)
    write(free and o[2] or n == 1 and "IT IS IN THE RACK" or "ALL " .. n .. " ARE IN THE RACK", bx + 20, by + cell * 0.7, bw - 40, 2.5, tint(white, 0.75), -1)
  end
end
function menus.folders()   -- the modules that are folders: the examples and the user's
  local all, m = folder.table(".list") or {}, menu
  local rows, cell, fit = math.ceil(#all / 3), 76, 9
  local x, y, w = sheet("MODULES FROM FOLDERS", 1500, 190 + max(1, min(fit, rows)) * cell, cyan)
  if not menu then return end
  local free, n = nil, max(1, min(fit, rows))
  for _, id in ipairs(list) do if own[id] and not free and not here(id) then free = id end end
  local wide = listed("folders", x, y, w, rows, fit, cell, cyan)
  for i, o in ipairs(all) do
    local row = (i - 1) // 3 - listAt
    local bx, by, bw = x + (i - 1) % 3 * wide / 3, y + row * cell, wide / 3 - 10
    if row >= 0 and row < fit then
      if tap(bx, by, bw, cell - 8) then
        if m.id then param.set(m.id .. ".prog", o[2]) menu = nil return end
        if free then param.set(free .. ".prog", o[2]) add(free) menu = nil return end
        say("ALL 8 ARE IN THE RACK")
      end
      box(bx, by, bw, cell - 8, (free or m.id) and cyan or dim, false)
      write(o[1], bx + 14, by + cell / 2 - 4, bw - 28, 4, free and white or dim, -1)
    end
  end
  if #all == 0 then write("NONE YET", x, y + cell / 2, w, 4, tint(white, 0.7), 0) end
  write("A NEW ONE: A FOLDER WITH A PROCESSOR.DSP IN THE SHARE'S CELLS/99E", x, y + n * cell + 34, w, 3, tint(cyan, 0.9), 0)
end
function menus.patches()
  if naming then
    local taken = {}
    for _, m in ipairs(mineList) do taken[m.name] = true end
    local does = typing(naming, W / 2 - 620, 220, 1240, 560, green, taken)
    if does == "save" then save(naming.text) naming, menu = nil, nil elseif does then naming = nil end
    return
  end
  local n = #factory + #mineList
  local rows = math.ceil(n / 2)
  local cell, fit = 84, 9
  local seen = min(rows, fit)
  local x, y, all = sheet("PATCHES: ONE REPLACES THE WHOLE RACK", 1500, 190 + seen * cell, pink)
  if not menu then return end
  local w = listed("patches", x, y, all, rows, fit, cell, pink)
  for i = 1 + listAt * 2, min(n, (listAt + fit) * 2) do
    local f, m = factory[i], mineList[i - #factory]
    local bx, by, bw = x + (i - 1) % 2 * w / 2, y + ((i - 1) // 2 - listAt) * cell, w / 2 - 10
    local c = f and pink or green
    box(bx, by, bw, cell - 8, c, false)
    if m then
      local ask = asking("e" .. m.name)
      if tap(bx + bw - 110, by, 110, cell - 8) then
        if twice("e" .. m.name) then mine.remove(m.name) return end
        return
      end
      write(ask and "SURE?" or "ERASE", bx + bw - 106, by + cell / 2 - 4, 96, 2.5, ask and red or tint(white, 0.6), 0)
    end
    if tap(bx, by, bw, cell - 8) then load(f and f.values or m.values, f and f[2] or m.name) menu = nil return end
    write(f and f[1] or m.name, bx + 14, by + (f and cell * 0.30 or cell / 2 - 4), bw - (m and 140 or 28), 3, white, -1)
    if f then write(f[2], bx + 14, by + cell * 0.66, bw - 28, 2, tint(white, 0.65), -1) end
  end
  w = all
  if button("SAVE THIS ONE", x, y + seen * cell + 12, w / 2 - 10, 64, green) then naming = { text = "" } end
  local ask = asking("clear")
  if button(ask and "SURE? ALL OUT" or "CLEAR THE RACK", x + w / 2, y + seen * cell + 12, w / 2 - 10, 64, red) and twice("clear") then load({}, "EMPTY") menu = nil end
end

local function volts(v) return string.format("%+.2f V", v) end
local function status(x, y, w, h)
  box(x, y, w, h, violet, false)
  local j = pull and pull.jack or sel
  local mid = y + h / 2
  if j then
    local o = j.out and j or from(j)
    local text = nameJack(j) .. (j.out and "" or o and "  < " .. short(o.module) .. " " .. o.def[2] or "  NOTHING IN IT")
    local cut = sel and not pull and not j.out and o
    write(text, x + 14, mid, w - 320, 3, white, -1)
    if o then write(volts(meter.get(o.id)), x + w - 300, mid, 130, 3, yellow, 1) end
    if cut and button("UNPLUG", x + w - 152, y + 5, 146, h - 10, red) then unplug(j) sel, pressed = nil, false end
  elseif frame - saidAt < 240 then write(said, x + 14, mid, w - 28, 2.5, yellow, -1)
  elseif touched then
    write(nameOf(touched), x + 14, mid, w * 0.55, 2.5, violet, -1)
    write(param.text(touched), x + w * 0.55, mid, w * 0.45 - 14, 4, white, 1, 5)
  else write("PULL A CABLE FROM JACK TO JACK, OR TAP BOTH", x + 14, mid, w - 28, 2, tint(dim, 0.9), 0) end
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  W = H * w / h
  begin(w, h, W, H)
  refresh()
  poked()
  local S, OX, OY, press = s, ox, oy, pressed
  if menu then pressed = false end
  freshen()
  look()
  local heat = min(1, meter.get("io1.p1") + meter.get("io1.p2") + meter.get("io1.p3") + meter.get("io1.p4"))
  sky(w, h, 0.5 * heat, { pink, cyan, yellow, green })

  -- where each module stands, and its jacks on the page
  local foot, carried = keysOpen and 128 or 0, shift and shift.moved
  local flat, long = {}, 0             -- all the modules; the longest row
  for _, row in ipairs(rows) do
    long = max(long, row.long)
    for _, m in ipairs(row) do flat[#flat + 1] = m end
  end
  local count = #rows + (carried and #rows < ROWS and 1 or 0)   -- a module in hand: a new row to put it in
  local high = max(1, count) * (MH + GAP) - GAP
  local tall, wide = H - HEAD - foot - 8, W   -- the room for it, less the bars it needs
  if high * zoom > MH + 1 then wide = wide - RAIL - 4 end
  local z = tall / MH * zoom           -- the page's units in a module's
  if long * z > wide - 16 then tall = tall - RAIL - 4 z = tall / MH * zoom end
  local most, deep = max(0, long * z - wide + 16), high * z - tall > 1 and high * z - tall or 0
  if seek then
    local _, _, m = find(seek)
    if m then   -- no further than it takes to see it whole
      scroll = max(min(scroll, m.x * z), (m.x + m.w) * z - wide + 16)
      rise = max(min(rise, m.y * z), (m.y + MH) * z - tall)
    end
    seek = nil
  end
  scroll, rise = max(0, min(most, scroll)), max(0, min(deep, rise))
  local start = most > 0 and 8 - scroll or (wide - long * z) / 2
  local top = OY + (HEAD - rise) * S   -- the first row's upper edge, in pixels
  local u = S * z
  spots, placed = {}, {}
  for _, m in ipairs(flat) do
    m.left, m.top = OX + (start + m.x * z) * S, top + m.y * u
    placed[m.id] = m
    local k = kindOf(m.id)
    for _, which in ipairs({ k.ins, k.outs }) do
      for _, j in ipairs(which) do spots[m.id .. "." .. j[1]] = { m.left + j[3] * u, m.top + j[4] * u } end
    end
  end
  if sel and not here(sel.module) then sel = nil end

  local inside = pressed and py >= OY + HEAD * S and py < OY + (HEAD + tall + 2) * S and px < OX + wide * S
  local press2 = pressed
  if inside then hands(u) elseif pull then local p = pressed pressed = false hands(u) pressed = p end
  -- a module by its bar: to another place, in any row
  if inside and pressed then
    for _, m in ipairs(flat) do
      if px >= m.left and px < m.left + (m.w - (m.w > 200 and 104 or 36)) * u and py >= m.top and py < m.top + BAR * u then
        shift = { id = m.id, x = px, y = py, dx = px - m.left, dy = py - m.top, moved = false }
        pressed = false
      end
    end
  end
  local slot, slotRow = nil, nil
  if shift then
    if down then lastX, lastY = px, py if abs(px - shift.x) + abs(py - shift.y) > 20 * S then shift.moved = true end end
    if shift.moved then
      slotRow = max(1, min(count, floor((lastY - top) / ((MH + GAP) * u)) + 1))
      slot = 1
      for i, m in ipairs(rows[slotRow] or {}) do if lastX > m.left + m.w * u / 2 then slot = i + 1 end end
    end
    if not down then
      if slot then put(shift.id, slotRow, slot) end
      shift, slot = nil, nil
    end
  end
  local before = touched
  touched = nil
  local rowPressed = inside and pressed
  local headPressed = pressed
  pressed = rowPressed
  for _, m in ipairs(flat) do
    if m.left + m.w * u > 0 and m.left < w and m.top + MH * u > OY + HEAD * S and m.top < OY + (HEAD + tall) * S then
      s, ox, oy = u, m.left, m.top
      module(m, m.w)
    end
  end
  s, ox, oy = S, OX, OY
  if rowPressed and touched == nil and not grab then pan = { x = px, y = py, from = scroll, up = rise } end   -- the panel itself: the row goes along
  if rowPressed and menu then press = false end   -- a module opened it with this tap: it is not one in the menu too
  if touched == nil then touched = before end
  if touched == false then touched = nil elseif rowPressed and touched then sel = nil end
  if not down then pan = nil end
  if pan then scroll, rise = max(0, min(most, pan.from - (px - pan.x) / S)), max(0, min(deep, pan.up - (py - pan.y) / S)) end
  if down and (pull and pull.moved or shift and shift.moved) then   -- a plug or a module at the edge: the page comes along
    local ex, ey = (px - OX) / S, (py - OY) / S
    if ex < 70 then scroll = scroll - 16 elseif ex > wide - 70 then scroll = scroll + 16 end
    if ey < HEAD + (shift and 25 or 60) then rise = rise - 16 elseif ey > HEAD + tall - 60 then rise = rise + 16 end
  end
  pressed = press2 and not inside
  if slot then   -- where it would go, and the module itself, in hand
    local row, y = rows[slotRow] or {}, top + (slotRow - 1) * (MH + GAP) * u
    local at = row[slot] and row[slot].left or row[#row] and row[#row].left + row[#row].w * u or OX + start * S
    local m, c = placed[shift.id], kindOf(shift.id).colour
    draw.rect(at - 6 * u, y, 12 * u, MH * u, { colour = white, fill = true, glow = 12 })
    if m then
      local x1, y1 = lastX - shift.dx, lastY - shift.dy
      draw.rect(x1, y1, m.w * u, MH * u, { colour = tint(c, 0.22), fill = true })
      draw.rect(x1, y1, m.w * u, MH * u, { colour = c, thick = 3 })
    end
  end

  -- the cables over the modules
  local alpha = ({ 0.92, 0.45, 0.14 })[cables]
  for _, j in pairs(outputs) do
    if spots[j.id] then j.bright = max(min(1, abs(meter.get(j.id)) / 5), j.bright * 0.86) end
  end
  for _, m in ipairs(flat) do
    for _, d in ipairs(kindOf(m.id).ins) do
      local j = jacks[m.id .. "." .. d[1]]
      local o = from(j)
      if o and spots[o.id] and not (pull and pull.old == j and pull.moved) then
        local a, b, c = spots[o.id], spots[j.id], colourOf[o.def[5]]
        local own = alpha
        if sel == j or sel == o then own = 1 elseif sel then own = alpha * 0.45 end
        cable(a[1], a[2], b[1], b[2], c, own, o.bright, u)
        plugAt(a[1], a[2], c, u, max(0.5, own)) plugAt(b[1], b[2], c, u, max(0.5, own))
      end
    end
  end
  if pull and pull.moved then
    local a = spots[(pull.from or pull.into).id]
    local c = colourOf[(pull.from or pull.into).def[5]]
    if a then cable(a[1], a[2], lastX, lastY, c, 1, 0.8, u) plugAt(lastX, lastY, c, u * 1.3, 1) end
  end
  pressed = press2 and not inside
  if keysOpen or most > 0 then rect(-ox / s, HEAD + tall + 4, w / s, H, { colour = "#070714", fill = true }) end
  if deep > 0 then
    rect(wide, HEAD - 6, W, tall + 14, { colour = "#070714", fill = true })
    rise = scrollbar("down", W - RAIL - 4, HEAD, RAIL, tall, rise, deep, tall / (high * z), cyan)
  end
  if most > 0 then scroll = scrollbar("along", 8, HEAD + tall + 6, wide - 16, RAIL, scroll, most, (wide - 16) / (long * z), cyan) end
  if menu and rail and (rail.id == "down" or rail.id == "along") then rail = nil end
  if #flat == 0 then
    write("AN EMPTY RACK", 0, H * 0.36, W, 8, white, 0)
    write("TAKE A PATCH TO BEGIN WITH, OR A MODULE", 0, H * 0.43, W, 3, tint(cyan, 0.9), 0)
    pressed = press2
    if button("PATCHES", W / 2 - 420, H * 0.5, 400, 110, pink) then listAt = 0 menu = { kind = "patches" } press = false end
    if button("+ MODULE", W / 2 + 20, H * 0.5, 400, 110, cyan) then listAt = 0 menu = { kind = "add" } press = false end
    pressed = press2 and not inside
  end

  -- the head
  rect(-ox / s, 0, w / s, HEAD - 6, { colour = "#070714e8", fill = true })
  title("99€", 14, HEAD / 2 - 2, 130, 7, heat)
  local x = 160
  local function head(name, wide, c, lit)
    local hit = tap(x, 5, wide, 46)
    box(x, 5, wide, 46, c, lit)
    write(name, x + 6, 28, wide - 12, 3, lit and white or c, 0, lit and 4 or 0)
    x = x + wide + 8
    return hit
  end
  if head("+ MODULE", 176, cyan, false) then listAt = 0 menu = { kind = "add" } press = false end
  if head("PATCHES", 160, pink, false) then listAt = 0 menu = { kind = "patches" } press = false end
  if head("KEYS", 110, yellow, keysOpen) then keysOpen = not keysOpen if not keysOpen then core.keys({}, 100) end end
  if head(({ "CABLES", "CABLES -", "CABLES --" })[cables], 176, green, cables == 1) then cables = cables % 3 + 1 end
  if head(({ [HALF] = "ZOOM 0.5X", [1] = "ZOOM 1X", [1.5] = "ZOOM 1.5X", [2] = "ZOOM 2X" })[zoom], 170, yellow, zoom ~= 1) then
    local to = zoom == 1 and 1.5 or zoom == 1.5 and 2 or zoom == 2 and HALF or 1
    scroll, rise = (scroll + wide / 2) * to / zoom - wide / 2, (rise + tall / 2) * to / zoom - tall / 2   -- the middle stays there
    zoom = to
  end
  local off = asking("off")
  status(x, 5, W - x - 172, 46)
  x = W - 164
  if head(off and "SURE?" or "POWER OFF", 152, red, off) then
    if twice("off") then core.set("e99.here", 0) else say("ONCE MORE: THE RACK GOES, WITH ITS PATCH") end
  end
  if keysOpen then keyboard(8, H - foot + 2, W - 16, foot - 8) end
  if menu then
    pressed = press
    menus[menu.kind]()
  end
  scanlines(w, h)
end
