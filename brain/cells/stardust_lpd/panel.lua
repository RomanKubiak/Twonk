-- STARDUST's panel mechanics (with panel.json; see scripture/brain/cells.md, "Panels").

-- A compressor whose THRESH is at the top (0.00 dB) does nothing: its other controls are
-- greyed while it is, as they then change nothing.
local idle = { mb = { "mb.ratio", "mb.attack", "mb.release" }, wb = { "wb.ratio", "wb.attack", "wb.release" } }

function onParam(id, value)
  local band = id:match("^(%a+)%.thresh$")
  if band and idle[band] then
    for _, p in ipairs(idle[band]) do ui.dim(p, value >= 0.999) end
  end
end

-- LEVELS: the input pair, the gain reduction of the eight bands and the wideband (a bar each
-- falling from the top, held a moment so a short duck can be seen), and the output pair.
local held = {}
local bands = { "gr.1", "gr.2", "gr.3", "gr.4", "gr.5", "gr.6", "gr.7", "gr.8", "gr.wide" }
local names = { "1", "2", "3", "4", "5", "6", "7", "8", "W" }
local range = 24   -- dB of reduction at the bottom

-- A stereo pair of meters at x, captioned under the pair.
local function pair(left, right, caption, x, mw, h, labelH)
  draw.meter(left, x, 0, mw, h, { label = "" })
  draw.meter(right, x + mw + 2, 0, mw, h, { label = "" })
  draw.text(caption, x - 4, h - labelH, { w = 2 * mw + 10, h = labelH, size = 10, colour = "dim", align = "center" })
end

function onDraw(w, h, canvas)
  if canvas ~= "levels" then return end
  local labelH = 14
  local mw = math.max(6, math.min(16, w * 0.06))   -- one meter's width
  local pw = 2 * mw + 2                            -- a pair's
  local gap = math.max(6, w * 0.04)
  pair("in.l", "in.r", "IN", 0, mw, h, labelH)
  pair("out.l", "out.r", "OUT", w - pw, mw, h, labelH)

  -- the reduction, with its scale on the left
  local scaleW = 16
  local x0, x1 = pw + gap + scaleW, w - pw - gap
  local wellH = h - labelH
  draw.rect(x0, 0, x1 - x0, wellH, { colour = "well", fill = true, round = 2 })
  for db = 6, range - 6, 6 do
    local y = wellH * db / range
    draw.line(x0, y, x1, y, { colour = "#80808040" })
    draw.text(tostring(db), x0 - scaleW - 2, y - 6, { w = scaleW, h = 12, size = 9, colour = "dim", align = "right" })
  end
  local each = (x1 - x0) / #bands
  for i, id in ipairs(bands) do
    local gain = meter.get(id)
    local db = gain < 1 and math.min(range, -20 * math.log(math.max(gain, 1e-6), 10)) or 0
    held[id] = math.max(db, (held[id] or 0) - 0.4)
    local x = x0 + (i - 1) * each + 1
    if held[id] > 0.05 then
      draw.rect(x, 0, each - 2, wellH * held[id] / range, { colour = i == #bands and "accent" or "amber", fill = true, round = 1 })
    end
    draw.text(names[i], x, wellH, { w = each - 2, h = labelH, size = 9, colour = "dim", align = "center" })
  end
end
