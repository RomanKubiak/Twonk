# brain/test: the host tests

Tests of the parts that need no window and no audio device, built and run on the build host.

| Command, in brain/test | Does |
|---|---|
| `make` | builds all the tests (96 at 2026-12-29), then runs them; fails if any does |
| `make build` | only builds them |
| `make run-test_looper` | builds and runs one |
| `make JOBS=4` | four at a time; without it, as many as there are cores and free gigabytes |

- **Building first, running after**, so no test is timed against the compiler. A test that fails does not stop
  the others, and each one's output stays together.
- **One program's sources are compiled side by side** by [cxx.py](../../brain/test/cxx.py), which the rules call for
  `$(PROGRAM)`. It keeps the objects in `obj/`, shares them between the tests that compile the same file with the same
  flags, and compiles again only what changed, headers included. However many rules run, no more than `JOBS`
  compilers do.
- **`ALONE`** in the [Makefile](../../brain/test/Makefile) lists the tests that run last, one by one: test_cell gives the
  cell 3 ms for each block, as the audio thread would, and now and then missed one beside the others.
- **Costs**: some tests print what a synth or effect takes of a core. Run beside the others they read high; use
  `make run-test_...` for the real figure.

A new test goes into `TESTS`, with a rule of its own like the others'. Tests run at the same time, so one that
needs a folder or a port takes one no other uses.

On the 16-core build host: everything from nothing 2 minutes, nothing changed 30 s (test_grains and test_tresonator
take 24 s each), one by one it was about 8 minutes.
