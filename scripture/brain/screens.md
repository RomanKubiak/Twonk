# The brain's screens

Up to three, each with its own touch. The app looks at the displays once, as it starts, and goes by
their shape (`brain/include/Screens.hpp`), since KMS gives SDL no usable names:

| Screen | Display | Chosen as | Touch (by name) | Shows |
|---|---|---|---|---|
| main | 21" monitor, HDMI-A-2, 1920×1080 | the largest that is not a strip | Melfas, and any not named here | everything |
| second | 5" panel, HDMI-A-1, 800×480 | the other one | QDtech / MPI | ROUTES, XY PAD |
| strip | [Waveshare 8.8" DSI LCD](https://www.waveshare.com/wiki/8.8inch_DSI_LCD), DSI-1, 480×1920 | at least 3 times as long as wide | Goodix | MIXER, DRUMS, ROUTES, XY PAD |

Any of them may be missing. A strip on its own becomes the main screen.

## The strip

Laid out 1920×480, at 1.2 times the design size, so that a button is as big as on the 5" panel.

- **MIXER, DRUMS, ROUTES, XY PAD**: the same pages as on the other screens, with their own scroll
  position and open panels, so the strip can stay on the mixer while the main screen is elsewhere.
  They edit the same parameters. The page is remembered (`ui.strip.page`).
- **MIXER and XY PAD** are in the glitch look here (neon on black, scanlines): the mixer's strips
  wider than on the monitor, with bigger faders and buttons for a finger
  (`MixerView::setGlitch`).
- **LIGHT**: the backlight: 100, 50, 25, 10 %. Remembered (`ui.strip.light`). Shown only when the
  app may write the backlight.
- **FLIP**: the picture the other way up, for a panel mounted with its cable at the other end. The
  touch turns with it. Remembered (`ui.strip.turn`: `90` or `270`).

The panel scans 480×1920 and neither KMS on the Pi nor SDL turns a picture by 90°, so the app
turns the triangles ImGui gives it just before they are drawn (`App::endScreen`), and turns the
fingers back (`App::handleTouch`). It is drawn every other frame, in turn with the small panel.

Each screen is shown before the next one is drawn (`App::run`, `App::endScreen`). SDL's `opengles2`
renderer shows a window only while it is the one last drawn to, and otherwise drops the frame with no
message. Until 2026-12-15 the main screen was shown last: it lost every other frame to the small panel,
and all of them once the strip took the frames between, so the monitor stayed on the Linux console.

## Connecting it

1. `brain/build.sh strip-on HOST` adds `dtoverlay=vc4-kms-dsi-waveshare-panel,8_8_inch` to
   `config.txt` (the old one is kept as `config.txt.before-strip`) and installs the backlight's
   udev rule. The driver is in the Raspberry Pi kernel; Waveshare's own is not needed.
2. Power off. Connect the panel to the Pi 4's DISPLAY (DSI) port with its 15-pin cable. It is
   powered through it.
3. Power on. The log should have `strip screen: display N, 480x1920`, and at the first touch
   `touch: Goodix ... -> strip screen`.

**Do not leave it on without the panel.** The display driver waits for every part named in the
device tree before it starts, so with the overlay and no panel the HDMI screens stay dark too
(from how the vc4 driver is written; not tried here). SSH still works: `brain/build.sh strip-off HOST`
and reboot.

The overlay is for the "8.8inch DSI LCD". The newer 8.8-DSI-TOUCH-A is another panel, with
`vc4-kms-dsi-waveshare-panel-v2,8_8_inch_a`.

## Without the panel

```sh
cd brain
TWONK_STRIP=0 ./build.sh screenshot      # 0-3: the page
# build/screenshot.bmp.strip.bmp: the strip as its panel gets it, 480x1920
```

On the brain, `STRIP` (or `STRIP 1` for a page) in `~/twonk/screenshot.request` saves the strip to
`~/twonk/screen.bmp`, as `SMALL` does the small panel.

`brain/test/test_screens` checks which display gets which job, the turning and the backlight.

## Not tried yet

As of 2026-12-15 the panel has not been connected to the brain. Its picture, touch direction and
backlight, and the Pi 4 driving three displays at once, are still to be seen.

## The X/Y pad

The pad takes 70 % of the page and its settings the rest. Up to three fingers at once, each a point
of its own and a colour: 1 pink, 2 cyan, 3 lime. On the ROUTES page they are the sources PAD X1, PAD
Y1, PAD TOUCH1, PAD TURN1 to PAD TURN3 (`xypad.x`, `xypad.y`, `xypad.touch`, `xypad.turn`, then
`xypad.x2` .. `xypad.turn3`).
The MODE moves each point when its finger lets go; REC records all three. The C2's touch screen plays
point 1. Test: `make run-test_xypad` in `brain/test`.

Each point is a hexagon, and TURN is how far it has turned clockwise: a whole turn goes from 0 to 1
and starts from 0 again, so a hexagon spinning steadily is a sawtooth. Its white corner shows where it
is, R in the column the degrees.

- Circle a finger and the hexagon turns, a turn a circle. Going straight does not turn it.
- BOUNCE: let go, it spins on, and each wall it glances off turns it like a wheel rolling along that
  wall. SPIN is how much the walls grip: 0 not at all, 100 % fully. FRICTION slows the spin with the
  flight.
- SPRING turns it back upright. HOLD and KAOSS leave it as it was.
- A take (REC) keeps the turns too.

With FRICTION 0 and BOUNCE 100 % a ball never stops. That is no change of the session, nor is what
its routes move, so it makes no autosaves. While nothing is touched, only the screen showing the pad
is redrawn for it; the pad and its routes run at the full rate either way.

## Fader caps

Every mixer's faders have plastic caps by what they carry: a channel's white, a group's yellow,
an input's blue, an output's green, the master's red (`widgets::faderCap`, `widgets::caps`).
