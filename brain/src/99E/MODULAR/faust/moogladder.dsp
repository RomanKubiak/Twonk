// FILTERS of the 99€ rack: the Moog ladder, 24 dB, by Dario Sanfilippo (faustfilters/moogladder.dsp).
declare name "moogladder";
import("filters.lib");
f = library("faustfilters/moogladder.dsp");
q(r) = 0.70710678 + 24.29289*0.995*r;                             // at 25 it would sing for ever, and louder
process = linear(f.moogLadder, q);
