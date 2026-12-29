# virusc

The Access Virus C as a synth of the POLY page: Access's own firmware, run on
[lemus](https://github.com/lemus-dev/lemus)'s model of the instrument - its 80C515 and, by
[dsp56300](https://github.com/dsp56300/dsp56300)'s emulator, its DSP56362. The display is never looked at: the
firmware runs out of sight, and Twonk's panel edits it by SysEx, as an editor would.

**It needs a ROM that is not in the repository**: [rom/README.md](rom/README.md).

`upstream/` is lemus's code, AGPL-3.0, with dsp56300's, GPL-3.0, made faster here (origin and changes in
[VERSION.txt](upstream/VERSION.txt)). The names of the values' choices follow gearmulator's Osirus, GPL-3.0. So this
cell, which is a program of its own, is AGPL-3.0; nothing of it is linked into the core.

The rest is in [scripture/brain/cells/virusc.md](../../../../scripture/brain/cells/virusc.md).
