# A fresh clone

```
git clone --recurse-submodules -b main <remote> Twonk
cd Twonk/brain && ./build.sh release
```

On GitHub `main` has to be named: the default branch there is an old one. A dropped submodule download:
`git submodule update --init --recursive` again. The brain builds in a podman image, made on the first run.

Work on a local disk. On a network share a PC that goes to sleep in the middle of a write can hang for good
(2026-12-29).

## What is not in git

Everything builds without these; what needs one is left out, with a warning. They are other people's, too big, or
private: never add them. Copy them from a working tree that has them.

| Path | What | Without it |
|---|---|---|
| `brain/src/*/*/rom/` | ROMs ([ROMS.md](../brain/ROMS.md)) | the cell is not built |
| `brain/samples/*.zip`, those in [.gitignore](../.gitignore) | commercial sample packs | the pack is not made |
| `brain/samples/kits/`, `brain/samples/packs/` | fetched kits and the packs made of them | `brain/samples/tools/build_packs.py` makes them |
| `brain/sd/images/` | SD card images | [sd.md](brain/sd.md) makes one |
| `eyes/c2/os/local/` | the C2 image's keys and Wi-Fi | the image has no keys |
| `eyes/c2/encoder/*.bin` | the encoder's firmware | `fetch-firmware.py` fetches it |
| `eyes/c2/build/` | Buildroot's downloads and output, 15 GB | made again, in hours |
| `limbs/prophet/roms/` | the Prophet VS's ROMs and patches | |
| `food/roms/`, manuals in `food/` | inputs to look things up in | |
| `limbs/evolver/compare/*/rec.wav` | recordings of the Evolver | |

A tree from before 2026-12-29 has the cells in `brain/cells/`: after the pull, only what git ignores is left there, the
ROMs. Move each `brain/cells/<name>/rom/` into the cell's new folder, `brain/src/<UNIT>/<NAME>/rom/`; until then the
build leaves those cells out. The LEX 224's submodule moved too: `git submodule sync && git submodule update --init`.

`git ls-files -o --directory` in the old tree lists what it has beyond git.
