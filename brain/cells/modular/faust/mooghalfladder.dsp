// FILTERS of the 99€ rack: the Moog half ladder, 12 dB, by Eric Tarr (faustfilters/mooghalfladder.dsp).
declare name "mooghalfladder";
import("filters.lib");
f = library("faustfilters/mooghalfladder.dsp");
q(r) = 0.707 + 24.293*0.995*r;
process = linear(f.moogHalfLadder, q);
