# What the brain's interface costs, and why

Measured on the brain (Pi 4) on 2026-12-28, the 99€ page with four Wiard modules, stopped, 60 frames a second. Percent of one core.

| | Before | After |
|---|---|---|
| The interface's thread, that page | 55 | 26 |
| The interface's thread, another page, nothing happening | 13 | 9.5 |

What was done, the largest first:

- **Triangles go straight to OpenGL** ([GlDraw.cpp](../../brain/src/UI/GlDraw.cpp)). `SDL_RenderGeometry` takes every triangle apart into corners of its own and copies
  them twice; that was more than half of it. Now ImGui's lists go over as they are, in the context SDL's renderer has, whose state is put back
  after. Only where that renderer is `opengles2`; `TWONK_SDL_DRAW=1` has SDL draw as before. The two pictures were compared on the brain: the same.
- **What stands still stays on the graphics chip.** What a panel draws in `draw.keep` is turned into triangles once (`gldraw::Still`); after that it is one call a frame.
- **Values are found by their index.** Panels ask for hundreds a frame, and each was looked up by comparing names in a list.
- **Changed values are looked for only when one has changed** (`Parameter::changes()`), not in all the thousands every frame.
- **A cell writes only the words that have changed** (`Processor::wordsWith`), on the audio's thread: all of the rack's took 0.2 ms.

## Measuring

    TWONK_PROFILE=1      in the app's environment: the share of the interface, frames and corners, every ten seconds
    sudo perf record -F 999 -t <the thread> -g -- sleep 6      (linux-perf is installed on the brain)

`top -H` shows the threads apart: the one with the app's own number is the interface, the one at priority -81 the audio.
For a panel: put everything that does not move into `draw.keep`, with everything it depends on in the key.
