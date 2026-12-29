# MESH: a physically modelled drum (DRUMSYNTH model 6)

A drum, a bar, a bell or a plate as physics has it, struck or bowed. Ours, written from the
published techniques; the idea of the whole is
[sozbtn/physical-modelling-percussion-instrument](https://github.com/sozbtn/physical-modelling-percussion-instrument)
(SMC 2018: banded waveguides and a nonlinear waveguide mesh, coupled, played from a Sensel Morph).
That repository carries no licence, so none of its code, tables or presets are here.

## The sound

- **EXCITER**: STICK (a narrow half-sine and a click), MALLET and HAND (raised-cosine pulses, a hand
  with a little skin noise), BRUSH (lowpassed noise that swells over ATTACK and dies), BOW (STK's
  friction table against how the body moves, swelling over ATTACK and held for the step's gate; a
  gate shorter than ATTACK is held until it has swelled). HARD: how narrow the strike, how bright the
  brush; a louder hit is a little harder. POSITION: the centre (the low, round modes) to the rim
  (all alike). PRESSURE: the bow's.
- **BODY**: sixteen resonant modes at the ratios of a body (cell/MeshBodies.hpp): an ideal circular
  membrane (Bessel zeros), a tom (its head pulled harmonic by the air in the shell), a free bar, a
  marimba bar, a plate held at its edges (1 : 1.37), a church bell's partials, a bowl's rim modes, a
  wood block. FREQ the lowest; DECAY its time to -60 dB; DAMP how much sooner the higher ones die;
  SPREAD squeezes or stretches the ratios (half way as the body has them); BEND starts a hard hit
  above pitch and lets it fall as it rings (the head's tension).
- **MESH**: an 8 x 8 rectilinear waveguide mesh (Van Duyne and Smith), each segment SIZE samples (1
  to 16: small and bright to large and low), its rim a lowpass (M TONE), a loss (M DECAY) and a
  first-order allpass whose coefficient its own output bends (NONLIN: the shimmer that spreads
  through a gong or a cymbal). Struck where the modes are; heard at two other junctions, left and
  right. MESH mixes it against the modes.
- **COUPLING**: TO MESH, the modes driving the mesh; TO BODY, the mesh driving the modes.
- **OUTPUT**: DRIVE (tanh), LEVEL, TUNE (semitones, with the step's pitch).

A hit's CUTOFF moves HARD, its DECAY the decays, its RESO the NONLIN, for that hit.

## Cost

One voice on the server's Xeon: the modes alone about 1 % of a core, with the mesh 2 to 3 % (at -O3;
the planes of junctions are vectorised). About three times that on the Pi 4.

## Presets

Seventeen, under PHYSICAL: KICK DRUM, FLOOR TOM, RACK TOM, TIMPANI, CONGA, TALKING HAND, SNARE,
BRUSH SNARE, MARIMBA, GLOCKENSPIEL, STEEL TONGUE, WOOD BLOCK, CHURCH BELL, SINGING BOWL (bowed),
GONG, CYMBAL, BOWED PLATE.

test_drum_cells: the cell at its defaults (silent before the hit's frame, sounding after, lasting,
stopping with its track), and every preset sounding, finite and below +6 dB.
