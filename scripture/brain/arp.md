# The keyboards' arpeggiator

The strip over every on-screen keyboard (`KeyArp`, drawn by `src/NOTES/ArpStrip.cpp`):

| Control | |
|---|---|
| ARP | the held notes one after the other |
| LATCH | a key touched stays in, touched again comes out |
| SYNC / FREE | steps on the transport's divisions, or at a rate of its own |
| STEP (SYNC) | 4/1 to 1/64T; D dotted, T triplet, Q five and S seven in the time of four |
| rate (FREE) | 0.1 to 30 Hz in tenths: tap or hold - and +, or drag the number |
| MODE | UP, DOWN, UP-DN, DN-UP, CONVERGE (outside in), DIVERGE, THIRDS, PEDAL (the lowest between the others), WALK, RANDOM, PLAYED |
| SCALE | OFF plays the notes held; a scale runs through it from them |
| OCT | 1 to 4 octaves |

With a scale the lowest key is its tonic (in PLAYED the first one touched). Each further key starts
another run of the same scale from its own note; one outside the scale takes the scale's note below.
MELODIC MINOR, BHIMPALASI, DESH and NAHAWAND come down another way than they go up: UP plays the one,
DOWN the other, UP-DN both.

The settings are saved with the session, each keyboard's own (the CTRLR instances' too); the notes
latched are not: a session opened lets go of them, and with ARP or LATCH on it waits for a key.
One from before this gives the defaults.

The scales are what twelve semitones can play. The maqams built on quarter tones (Rast, Bayati,
Sikah, Saba) are left out for that reason. The table is in `src/NOTES/KeyArp.cpp`. Tests: `test_keyarp`,
`test_session`.
