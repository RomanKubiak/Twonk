-- EUCLID's face: the steps in a ring, the hits lit, the one that plays white.
local at = 0
local function ring(w)
  local n, k = value("STEPS"), math.min(value("STEPS"), value("HITS"))
  local x, y, r = w / 2, 190, 100
  local now = math.floor(meter("step") + 0.5)
  for i = 0, n - 1 do
    local a = 2 * math.pi * i / n
    local sx, sy = x + math.sin(a) * r, y - math.cos(a) * r
    local hit = (i + value("ROTATE")) * k % n < k
    local size = i == now and 15 or 11
    rect(sx - size, sy - size, 2 * size, 2 * size, { colour = hit and yellow or tint(dim, 0.35), fill = true, glow = i == now and hit and 14 or 0 })
    if i == now then rect(sx - size - 3, sy - size - 3, 2 * size + 6, 2 * size + 6, { colour = white, thick = 2 }) end
  end
  write(k .. " / " .. n, x - 60, y, 120, 5, yellow, 0, 6)
end

return {
  name = "EUCLID", hp = 8, colour = "yellow",
  ins = { clock = { 48, 706 }, reset = { 139, 706 }, hits = { 230, 706 } },
  outs = { gate = { 48, 810 }, off = { 139, 810 }, accent = { 230, 810 } },
  face = function(w, h)   -- drawn once, and kept
    for i = 0, 11 do line(0, 330 + i * 28, w, 318 + i * 28, tint(yellow, 0.05), 6) end
  end,
  draw = function(w, h)   -- every frame
    ring(w)
    knob("STEPS", w / 2, 400, 34)
    knob("HITS", 74, 560, 34, "orange")
    knob("ROTATE", w - 74, 560, 34, "cyan")
  end,
}
