# jd990

The Roland JD-990 as an insert: Roland's own firmware v1.05, run on
[gearmulator](https://github.com/dsp56300/gearmulator)'s model of the instrument - its H8/570, its
wave chip, its effects DSPs. The display is never drawn: the firmware runs out of sight, and Twonk's panel
edits it by SysEx, as an editor would. It plays by MIDI, and its effects can take the slot's sound.

**It needs ROMs that are not in the repository**: [rom/README.md](rom/README.md).

`upstream/` is gearmulator's code, GPL-3.0 (origin and the one change in
[VERSION.txt](upstream/VERSION.txt)). So this cell, which is a program of its own, is GPL-3.0; nothing of
it is linked into the core.

The rest is in [scripture/brain/cells/jd990.md](../../../../scripture/brain/cells/jd990.md).
