# korgm1

The Korg M1 as a synth of the POLY page: Korg's own OS (rev. 19), run on [lemus](https://github.com/lemus-dev/lemus)'s
model of the instrument - its V50, its tone generator, its filters, its effects chip. The display is never drawn: the
OS runs out of sight, and Twonk's panel edits it by SysEx, as an editor would.

**It needs ROMs, and Korg's factory sounds, that are not in the repository**: [rom/README.md](rom/README.md).

`upstream/` is lemus's code, AGPL-3.0, its processor MAME's, BSD-3-Clause (origin in
[VERSION.txt](upstream/VERSION.txt)). So this cell, which is a program of its own, is AGPL-3.0; nothing of it is
linked into the core.

The rest is in [scripture/brain/cells/korgm1.md](../../../../scripture/brain/cells/korgm1.md).
