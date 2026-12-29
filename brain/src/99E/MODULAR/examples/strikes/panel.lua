-- STRIKES' face: a picture out of the folder, and lights that follow the sound.
return {
  hp = 8, colour = "orange",
  face = function(w, h) image("drum.png", w / 2 - 96, 70, 6) end,   -- 32 by 32 dots, each 6 large
  draw = function(w, h)
    local e = meter("env")
    for i = 1, 8 do rect(20 + (i - 1) * 30, 274, 24, 8, { colour = tint(orange, e * 8 > i - 0.5 and 1 or 0.15), fill = true, glow = e * 8 > i - 0.5 and 6 or 0 }) end
    switch("SOUND", 20, 300, w - 40, 60)
    knob("TUNE", 74, 440, 32, "cyan")
    knob("DECAY", w - 74, 440, 32)
    knob("LEVEL", 74, 580, 32, "green")
    button("HIT", w - 128, 548, 104, 64, "red")
  end,
}
