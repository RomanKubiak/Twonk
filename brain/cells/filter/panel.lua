-- FILTER's panel: the made one (a box a group), with only what the chosen MODEL uses shown
-- (scripture/brain/cells/filter.md). The LADDER has its six MODEs; the POLIVOKS its OUTPUT, and
-- LP > BP while that is MIX; the SVF its SVF MODE; the SALLEN-KEY and the TB-303 are low passes only.
local function shape()
  local model = math.floor(param.get("model") + 0.5)
  ui.show("mode", model == 0)
  ui.show("polimode", model == 1)
  ui.show("blend", model == 1 and math.floor(param.get("polimode") + 0.5) == 2)
  ui.show("svfmode", model == 3)
end

function onLoad() shape() end

function onParam(id, value)
  if id == "model" or id == "polimode" then shape() end
end
