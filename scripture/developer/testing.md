# Test it, look at it, deploy it

## The tests

    cd brain/test
    make                      # all of them, built and run in parallel
    make run-test_trem        # one

[test.md](../brain/test.md) says how the Makefile works. A new test is a `test_<name>.cpp` that prints what it measured, checks
it and returns 1 when something is wrong; its name goes into `TESTS`, with a rule. They run with the address and
undefined-behaviour sanitizers, so a read past an array's end fails too. No test needs a sound card or a screen.

Every limb has a `test/` of its own.

## Pictures without a screen

    brain/build.sh screenshot --view DRUMS --play --frames 60        # -> brain/build/screenshot.png

| | |
|---|---|
| `--set ID=VALUE` | a parameter, as often as you like: `--set wasp.1.here=1` |
| `--effects N` | the effects of strip N |
| `--size 800x480` | the small screen; `--dark` the dark theme |
| `--frames N` | draw that many before the picture; a page with cells needs some 200 |
| `TWONK_DRAG="x,y>x,y x,y>x,y"` | fingers, one after the other from frame 60, 12 frames each; a tap starts and ends in one place |
| `TWONK_TYPE="text"` | typed on a computer's keyboard from frame 60, a letter every other frame |
| `TWONK_FULL=track.0.fx1` | that insert's full view |
| `TWONK_IDCHECK=1` | reports two controls with one id |

`brain/build/host/twonk --help` has the rest. The manual's pictures are made the same way, from a list:
[wiki.md](wiki.md).

## The ARM build, on the desktop

    brain/build.sh release        # cross build -> brain/build/aarch64
    brain/build.sh try-arm        # runs it here under qemu, up to a picture

`try-arm` needs `qemu-user` with binfmt on the desktop (Debian: `qemu-user-binfmt`). It finds a missing library or a crash that only the ARM build
has. How long something takes it does not tell: that is measured on the brain.

## Deploying to the brain

    ssh atom@twonk cp twonk/twonk twonk/twonk.before-trem       # the way back
    rsync -a brain/build/aarch64/{twonk,fonts,cells} atom@twonk:twonk/
    ssh atom@twonk sudo systemctl restart twonk
    ssh atom@twonk journalctl -u twonk -n 50

`brain/build.sh deploy atom@twonk` does it with the sample packs, ROMs and device files as well. **`~/twonk/cells/99E` on the brain belongs to its
user**: folder modules are written there. Never copy over it with `--delete`.

The visualizer: `eyes/c2/armbian/install.sh atom@c2`.

## What it costs

- CONFIG > CELLS shows for every cell its late and missed blocks.
- `top -H -p $(pgrep -x twonk)` on the brain: a line per thread.
- **Never run a benchmark there at realtime priority** (`chrt`): it takes the time of the cells that play, and the brain
  kills them for being late. Use `nice` and count CPU time.

## Before you commit

1. All tests pass; the ARM build runs.
2. The page in `scripture/` and the one in the [manual](../manual/README.md) say what is there now, and the pictures show it.
3. No ROM, firmware, sample pack or password in it: the repository is public.
