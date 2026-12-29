-- PS-101's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip, and its full view - the front's controls,
-- the back's (what the unit's jacks and patching did, scripture/brain/cells/ps101.md) and the response.
-- A control that does nothing in the FUNCTION chosen is grey.

local atan = math.atan
local function on() return at("power") == 1 and at("inout") == 1 end

-- |direct + the network| over 20 Hz .. 20 kHz, MAIN and (one unit) AUX, as the network stands now
local function response(x, y, w, h)
  frameOf(x, y, w, h, hot)
  local big = w > 800
  for _, f in ipairs({ 100, 1000, 10000 }) do
    local gx = x + w * log(f / 20, 10) / 3
    line(gx, y + 2, gx, y + h - 2, tint(hot, 0.30), 1)
    if big then write(f >= 1000 and f // 1000 .. "K" or tostring(f), gx + 6, y + h - 12, 60, 2, grey, -1) end
  end
  local zero, fc = y + h * 0.38, meter.get("hertz")
  local live, d = fc > 0, param.get("depth") * 0.9
  local wet = live and on()
  fc = max(1, fc)
  local function curve(n, c)
    local p, steps = {}, 160
    for i = 0, steps do
      local dB = 0
      if wet then dB = max(-13, 10 * log(max(1e-6, d * d + 1 + 2 * d * cos(-2 * n * atan(20 * 1000 ^ (i / steps) / fc))), 10)) end
      p[#p + 1] = x + 4 + (w - 8) * i / steps
      p[#p + 1] = max(y + 4, min(y + h - 4, zero - dB / 32 * h))
    end
    path(p, c, big and 3 or 2.5, 5)
  end
  local aux = at("outputs") == 0
  if aux then curve(4, yellow) end
  curve(8, hot)
  write("MAIN", x + 10, y + 14, 60, 2, hot, -1)
  if aux then write("AUX", x + 74, y + 14, 60, 2, yellow, -1) end
  local notch = fc * math.tan(math.pi / 16)
  local word = not live and "NOT RUNNING" or not wet and "BYPASSED" or notch >= 1000 and string.format("%.2f KHZ", notch / 1000) or string.format("%.0f HZ", notch)
  write(big and wet and "FIRST NOTCH " .. word or word, x + w - (big and 410 or 170), y + (big and 20 or 14), big and 400 or 160, big and 3 or 2, white, 1)
end

-- the lamp of the phasing, and what moves it: the follower and the control voltage
local function moving(x, y, w, h)
  local lamp = on() and max(0, min(1, meter.get("lamp"))) or 0
  box(x, y, w, h, hot, false)
  rect(x + w / 2 - 24, y + 22, 48, 48, { colour = tint(red, 0.12 + 0.88 * lamp), fill = true, glow = 26 * lamp })
  write("PHASE", x, y + 88, w, 2, tint(white, 0.8), 0)
  for i, m in ipairs({ { "env", "ENV", cyan }, { "control", "CV", hot } }) do
    local yy, t = y + 116 + (i - 1) * 40, max(0, min(1, meter.get(m[1])))
    write(m[2], x + 14, yy + 9, 50, 2, m[3], -1)
    for k = 0, 11 do rect(x + 62 + k * (w - 78) / 12, yy, (w - 78) / 12 - 3, 18, { colour = tint(m[3], (k + 0.5) / 12 <= t and 1 or 0.14), fill = true }) end
  end
end

local MANUAL, OSCILLATOR, ENVELOPE, REMOTE = 0, 1, 2, 3

function onRack(w, h)
  front(w, h, yellow, "pins", function()
    local fn = at("function")
    camo(83, 0, 130, 390, 120, "#b0287a", 1, 0.38)
    logo("PS-101", 24, 42, 320, 78, "split", yellow)
    tag("INSTANT PHASER", 26, 130, 300, 18, white)
    flip("inout", 30, 182, 88, 44, green, "EFFECT", { "OUT", "IN" })
    flip("power", 134, 182, 88, 44, red, "POWER")
    response(396, 48, 330, 164)
    kn("depth", 804, 130, 38, yellow)
    kn("phase", 944, 134, 50, white, "MANUAL", fn ~= MANUAL)
    kn("osc", 1080, 130, 38, hot, "OSC", fn ~= OSCILLATOR)
    bracket("ENVELOPE", 1144, 34, 220, cyan)
    kn("threshold", 1200, 146, 32, cyan, nil, fn ~= ENVELOPE)
    kn("release", 1308, 146, 32, cyan, nil, fn ~= ENVELOPE)
    keys("function", 1392, 62, 220, 38, hot, nil, "FUNCTION", 1)
  end)
end

local view = { name = "PS-101", line = "INSTANT PHASER", seed = 83, style = "split", c = yellow, cam = hot, lcd = "amber",
  picture = function(x, y, w, h) response(x, y, w - 246, h) moving(x + w - 226, y - 4, 226, h + 8) end,
  chain = function() return on() and param.text("function") or "BYPASSED" end,
  groups = function()
    local fn = at("function")
    return { { { "PHASER", yellow, { { "inout", keys = true, u = 1.4, name = "EFFECT" }, { "power", keys = true, u = 1.4 }, { "depth" } } },
        { "ENVELOPE FOLLOWER", cyan, { { "threshold", idle = fn ~= ENVELOPE }, { "release", idle = fn ~= ENVELOPE } } },
        { "REAR", green, { { "outputs", keys = true, u = 2.6 }, { "envfrom", keys = true, u = 2.4 } } } },
      { { "CONTROL", hot, { { "function", keys = true, u = 5 }, { "phase", idle = fn ~= MANUAL }, { "osc", idle = fn ~= OSCILLATOR }, { "remote", idle = fn ~= REMOTE } } } } }
  end }
function onDraw(w, h) full(w, h, view) end
