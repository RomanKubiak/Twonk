// FILTERS of the 99€ rack: the low-pass of the MS-10 and MS-20, by Eric Tarr (faustfilters/korg35lpf.dsp).
declare name "korg35lpf";
import("filters.lib");
f = library("faustfilters/korg35lpf.dsp");
q(r) = 0.707 + 9.293*0.99*r;
process = linear(f.korg35LPF, q);
