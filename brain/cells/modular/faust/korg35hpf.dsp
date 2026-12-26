// FILTERS of the 99€ rack: the high-pass of the MS-10 and MS-20, by Eric Tarr (faustfilters/korg35hpf.dsp).
declare name "korg35hpf";
import("filters.lib");
f = library("faustfilters/korg35hpf.dsp");
q(r) = 0.707 + 9.293*0.99*r;
process = linear(f.korg35HPF, q);
