# quadraverb

The Alesis QuadraVerb Plus as an insert: Alesis's own firmware v2.03, run on
[lemus](https://github.com/lemus-dev/lemus)'s model of the unit - its 80C31, its DASP effects chip, its
converters and analog stages. The unit's display is never drawn: the firmware runs out of sight and
Twonk's panel reaches it the way a MIDI editor would.

**It needs a ROM that is not in the repository**: [rom/README.md](rom/README.md).

`upstream/` is lemus's code as it came, AGPL-3.0 ([LICENSE](upstream/LICENSE), origin in
[VERSION.txt](upstream/VERSION.txt)); its 80C31 core is MAME's, BSD-3-Clause. So this cell, which is a
program of its own, is AGPL-3.0; nothing of it is linked into the core.

The rest is in [scripture/brain/cells/quadraverb.md](../../../../scripture/brain/cells/quadraverb.md).
