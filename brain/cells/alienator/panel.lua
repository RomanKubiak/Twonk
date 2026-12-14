-- ALIENATOR's panel: the pedal's face, drawn whole (no panel.json; see docs/brain/cells.md,
-- "Panels" and docs/brain/cells/alienator.md).
--
-- The selector in the middle with the eight modes round it, each with its LED (the chosen one
-- blinks with the rhythm's gate); inside it the 12-bit word's ring, lit by the bits that toggle;
-- the pedal's six knobs on their blue shapes; the readout and ORIENTATION at the right; and a
-- TIME column: the rhythm's PERIOD with a beat light, the LFO's shape with its phase running
-- through it, DEPTH, TARGET, SHAPE and LENGTH.

local modeLabel = { "MAG", "BIN", "FOLD I", "FOLD II", "FOLD III", "FOLD IV", "SWAP I", "SWAP II" }
local modeName = { "MAGNITUDE", "BINARY", "FOLD I", "FOLD II", "FOLD III", "FOLD IV", "SWAP I", "SWAP II" }
local modeDeg = { 135, 45, 180, -150, -120, -90, -60, -30 }
local periodName = { "1/32", "1/16", "1/8T", "1/8", "1/4", "1/2", "1 BAR", "2 BARS" }
local periodBeats = { 0.125, 0.25, 1 / 3, 0.5, 1, 2, 4, 8 }
local lengthBeats = { 0, 0.25, 0.5, 1, 2, 4, 8, 16 }   -- LENGTH's first: the PERIOD
local targetKnob = { "rate", "cutoff", nil, "drive" }  -- BITS moves the ring, not a knob

local blue = "#265ca8"
local face = "#265ca814"
local blob = "#265ca84d"
local edge = "#265ca873"
local red = "#e23a28"
local function redA(a) return string.format("#e23a28%02x", math.floor(math.max(0, math.min(1, a)) * 255)) end

local leds = {}                 -- the ring's segments, decaying
for b = 0, 11 do leds[b] = 0 end
local drag = nil                -- the selector's drag: { acc, moved, x, y }
local wasDown = false
local ownBeat = 0               -- the beat for the drawing while the transport is stopped

local function dir(deg)
  local a = deg * math.pi / 180
  return math.cos(a), math.sin(a)
end

local function inside(px, py, x, y, w, h) return px >= x and px < x + w and py >= y and py < y + h end

-- the LFO's shape at phase p (0..1), -1..1, as the cell makes it (S&H drawn as steps)
local function shapeAt(shape, p)
  if shape == 1 then return p < 0.5 and 4 * p - 1 or 3 - 4 * p
  elseif shape == 2 then return 2 * p - 1
  elseif shape == 3 then return p < 0.5 and 1 or -1
  elseif shape == 4 then
    local steps = { 0.6, -0.3, 0.9, -0.8 }
    return steps[math.floor(p * 4) % 4 + 1]
  end
  return math.sin(2 * math.pi * p)
end

local function step(state)
  state = math.max(0, math.min(15, state))
  param.set("mode", state // 2)
  param.set("rhythm", state % 2)
end

function onDraw(w, h, canvas)
  if canvas ~= "" then return end
  local H = math.min(h, w / 3.6)
  local W = H * 2.75
  local fx, fy = 0, math.max(0, h - H) * 0.5
  local function at(u, v) return fx + u * H, fy + v * H end
  local px, py, down, pressed = draw.pointer()
  local released = wasDown and not down
  wasDown = down or false

  local m = math.floor(param.get("mode") + 0.5)          -- 0..7
  local blink = param.get("rhythm") >= 0.5
  local bits = math.floor(param.get("bits") + 0.5)       -- 1..12
  local post = param.get("filter") >= 0.5
  local period = math.floor(param.get("period") + 0.5)   -- 0..7
  local depth = param.get("lfo.depth")
  local target = math.floor(param.get("lfo.target") + 0.5)
  local shape = math.floor(param.get("lfo.shape") + 0.5)
  local length = math.floor(param.get("lfo.length") + 0.5)
  local lfo = meter.get("lfo")                           -- 0..1, the LFO now (0 while it is off)
  local gateOn = not blink or meter.get("gate") > 0.5

  -- the beat: the transport's while it plays; counted on here at its tempo while stopped
  if core.running() then ownBeat = core.beat() else ownBeat = ownBeat + core.tempo() / 60 / 60 end

  -- the face and the blue shapes the knobs sit on, joined to the selector
  draw.rect(fx, fy, W, H, { colour = face, fill = true, round = H * 0.07 })
  draw.rect(fx, fy, W, H, { colour = edge, round = H * 0.07, thick = 1.5 })
  local cx, cy = at(0.98, 0.52)
  local R = 0.46 * H
  local knobs = {
    { "cutoff", 0.25, 0.27, "CUTOFF" }, { "reso", 0.25, 0.76, "RESO" },
    { "drive", 1.66, 0.27, "INPUT DRIVE" }, { "output", 2.0, 0.27, "OUTPUT" },
    { "rate", 1.66, 0.76, "SAMPLE RATE" }, { "mix", 2.0, 0.76, "MIX" } }
  for _, k in ipairs(knobs) do
    local mx, my = at(k[2], k[3] + 0.02)
    draw.line(cx, cy, mx, my, { colour = blob, thick = H * 0.12 })
    draw.circle(mx, my, H * 0.15, { colour = blob, fill = true })
    if depth > 0 and targetKnob[target + 1] == k[1] then   -- the LFO's target: a halo breathing with it
      draw.circle(mx, my, H * (0.16 + 0.025 * lfo), { colour = redA(0.25 + 0.6 * lfo), thick = H * 0.012 })
    end
  end
  draw.circle(cx, cy, R * 1.07, { colour = blob, fill = true })
  draw.circle(cx, cy, R * 0.98, { colour = "panel", fill = true })   -- opaque over the joins, then tinted
  draw.circle(cx, cy, R * 0.98, { colour = face, fill = true })
  local kw, kh = 0.33 * H, 0.46 * H
  for _, k in ipairs(knobs) do
    local x, y = at(k[2], k[3])
    draw.widget(k[1], x - kw * 0.5, y - kh * 0.5, kw, kh, { widget = "knob", label = k[4] })
  end

  -- the eight modes round the selector: a tap chooses one, steady; on the chosen one it
  -- switches between steady and blinking
  for k = 0, 7 do
    local dx, dy = dir(modeDeg[k + 1])
    local sel = k == m
    draw.circle(cx + dx * R * 0.66, cy + dy * R * 0.66, H * 0.022, { colour = (sel and gateOn) and red or redA(0.18), fill = true })
    local tx, ty = cx + dx * R * 0.83, cy + dy * R * 0.83
    local tw, th = H * 0.24, H * 0.07
    draw.text(modeLabel[k + 1], tx - tw * 0.5, ty - th * 0.5, { w = tw, h = th, size = H * 0.04, colour = sel and blue or "dim", align = "center" })
    if pressed and inside(px, py, tx - tw * 0.5, ty - th * 0.8, tw, th * 1.6) then
      if sel then param.set("rhythm", blink and 0 or 1) else param.set("mode", k); param.set("rhythm", 0) end
    end
  end

  -- the word's ring: bit 11 at the top, clockwise to bit 0; the bits BITS keeps lit by their
  -- toggling, a tap sets BITS down to that bit (BINARY: that bit out)
  for i = 0, 11 do
    local b = 11 - i
    local on = meter.get("bit." .. b)
    leds[b] = math.max(leds[b] * 0.8, on > 0.5 and 1 or 0)
    local dx, dy = dir(-90 + 30 * i)
    local x0, y0 = cx + dx * R * 0.34, cy + dy * R * 0.34
    local x1, y1 = cx + dx * R * 0.54, cy + dy * R * 0.54
    local kept
    if m == 1 then kept = b ~= 12 - bits else kept = b >= 12 - bits end
    local lit = kept and (0.22 + 0.78 * leds[b]) or 0.06
    draw.line(x0, y0, x1, y1, { colour = redA(lit), thick = R * 0.08 })
    local mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    if pressed and inside(px, py, mx - R * 0.085, my - R * 0.085, R * 0.17, R * 0.17) then param.set("bits", 12 - b) end
  end
  if depth > 0 and target == 2 then   -- the LFO on BITS: the ring's edge breathes with it
    draw.circle(cx, cy, R * (0.57 + 0.04 * lfo), { colour = redA(0.2 + 0.5 * lfo), thick = H * 0.01 })
  end

  -- the knob in the middle: dragged or tapped it steps as the pedal's encoder does, each mode
  -- steady, then blinking, then the next
  do
    local kr = R * 0.27
    local dx, dy = dir(modeDeg[m + 1])
    draw.circle(cx, cy, kr, { colour = "#1c1c20", fill = true })
    draw.circle(cx, cy, kr * 0.5, { colour = "#f0f0ec", fill = true })
    draw.line(cx + dx * kr * 0.5, cy + dy * kr * 0.5, cx + dx * kr * 0.95, cy + dy * kr * 0.95, { colour = "#f0f0ec", thick = 2.5 })
    local state = m * 2 + (blink and 1 or 0)
    if pressed and (px - cx) ^ 2 + (py - cy) ^ 2 <= kr * kr then drag = { acc = 0, moved = false, x = px, y = py } end
    if drag and down and px then
      drag.acc = drag.acc + (px - drag.x) - (py - drag.y)
      drag.x, drag.y = px, py
      local stepPx = 18
      local moved = state
      while drag.acc > stepPx do moved = moved + 1; drag.acc = drag.acc - stepPx; drag.moved = true end
      while drag.acc < -stepPx do moved = moved - 1; drag.acc = drag.acc + stepPx; drag.moved = true end
      if math.abs(drag.acc) > 4 then drag.moved = true end
      if moved ~= state then step(moved) end
    elseif drag and (released or not px) then
      if not drag.moved and released then step(state + 1) end   -- a tap: one click on
      drag = nil
    end
  end

  -- the readout and ORIENTATION
  do
    local x0, x1 = fx + 2.24 * H, fx + W - H * 0.03
    local cw = x1 - x0
    draw.text(modeName[m + 1], x0, fy + H * 0.06, { w = cw, h = H * 0.1, size = H * 0.05, colour = blue, align = "center" })
    local line = m == 1 and string.format("BIT %d OUT", 12 - bits) or string.format("%d BITS", bits)
    draw.text(line, x0, fy + H * 0.16, { w = cw, h = H * 0.09, size = H * 0.045, colour = "ink", align = "center" })
    draw.text(blink and ("RHYTHM " .. periodName[period + 1]) or "STEADY", x0, fy + H * 0.25,
      { w = cw, h = H * 0.09, size = H * 0.04, colour = blink and red or "dim", align = "center" })
    draw.text("ORIENTATION", x0, fy + H * 0.50, { w = cw, h = H * 0.08, size = H * 0.04, colour = "dim", align = "center" })
    local lw, lh, ly = cw * 0.3, H * 0.04, fy + H * 0.62
    draw.rect(x0 + cw * 0.1, ly, lw, lh, { colour = post and redA(0.15) or red, fill = true, round = lh * 0.3 })
    draw.rect(x1 - cw * 0.1 - lw, ly, lw, lh, { colour = post and red or redA(0.15), fill = true, round = lh * 0.3 })
    draw.text("PRE", x0, ly + lh, { w = cw * 0.5, h = H * 0.07, size = H * 0.04, colour = "dim", align = "center" })
    draw.text("POST", x0 + cw * 0.5, ly + lh, { w = cw * 0.5, h = H * 0.07, size = H * 0.04, colour = "dim", align = "center" })
    local bx, by, br = (x0 + x1) * 0.5, fy + H * 0.86, H * 0.075
    draw.circle(bx, by, br, { colour = "#ece4c4", fill = true })
    draw.circle(bx, by, br, { colour = edge, thick = 1.5 })
    if pressed and inside(px, py, bx - br * 1.3, by - br * 1.3, br * 2.6, br * 2.6) then param.set("filter", post and 0 or 1) end
  end

  -- TIME: the rhythm's PERIOD and the LFO
  do
    local x0 = fx + W + H * 0.08
    local cw = math.min(w - x0, H * 0.72)
    if cw < H * 0.3 then return end
    draw.rect(x0, fy, cw, H, { colour = face, fill = true, round = H * 0.05 })
    draw.rect(x0, fy, cw, H, { colour = edge, round = H * 0.05, thick = 1.5 })
    local pad = H * 0.03
    local ix, iw = x0 + pad, cw - 2 * pad
    -- PERIOD, and a light on each of its steps (on the beat; dim while stopped)
    draw.widget("period", ix, fy + pad, iw * 0.78, H * 0.13, { widget = "list", label = "PERIOD" })
    local pb = periodBeats[period + 1]
    local frac = (ownBeat % pb) / pb
    local beatLit = frac < 0.5 and (blink and 1 or 0.35) or 0.08
    if not core.running() then beatLit = beatLit * 0.5 end
    draw.circle(ix + iw * 0.9, fy + pad + H * 0.075, H * 0.025, { colour = redA(beatLit), fill = true })
    -- the LFO's shape over one cycle, its phase running through it
    local sy, sh = fy + H * 0.2, H * 0.24
    local sw = iw * 0.55
    draw.rect(ix, sy, sw, sh, { colour = "well", fill = true, round = 3 })
    local lenB = length == 0 and pb or lengthBeats[length + 1]
    local phase = (ownBeat % lenB) / lenB
    local n = 32
    local lx, ly
    for s = 0, n do
      local p = s / n
      local x, y = ix + p * sw, sy + sh * (0.5 - 0.42 * shapeAt(shape, p))
      if lx then draw.line(lx, ly, x, y, { colour = depth > 0 and blue or "dim", thick = 1.5 }) end
      lx, ly = x, y
    end
    if depth > 0 then
      draw.line(ix + phase * sw, sy, ix + phase * sw, sy + sh, { colour = redA(0.35) })
      draw.circle(ix + phase * sw, sy + sh * (0.5 - 0.42 * (2 * lfo - 1)), H * 0.018, { colour = red, fill = true })
    end
    draw.text("LFO", ix, sy + sh, { w = sw, h = H * 0.06, size = H * 0.04, colour = "dim", align = "center" })
    draw.widget("lfo.depth", ix + sw + pad, sy - H * 0.02, iw - sw - pad, H * 0.3, { widget = "knob", label = "DEPTH" })
    local ly0, lh = fy + H * 0.53, H * 0.145
    draw.widget("lfo.target", ix, ly0, iw, lh, { widget = "list", label = "TARGET" })
    draw.widget("lfo.shape", ix, ly0 + lh, iw, lh, { widget = "list", label = "SHAPE" })
    draw.widget("lfo.length", ix, ly0 + 2 * lh, iw, lh, { widget = "list", label = "LENGTH" })
  end
end
