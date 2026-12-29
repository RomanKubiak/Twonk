// FILTERS of the 99€ rack: the Oberheim state-variable filter, by Eric Tarr (faustfilters/oberheim.dsp).
declare name "oberheim";
import("filters.lib");
f = library("faustfilters/oberheim.dsp");
q(r) = 0.5*exp(2.9957323*r);                                      // 0.5 to 10
// it bends in an integrator, a little at every sample: loud, that eats its resonance, the lower the cutoff the more. So it
// is fed at 40 V for its 1, and DRIVE brings the bend back
process(in, voct, cv1, cv2, cvres) = in*0.025*gain(24) : f.oberheim(hertz(voct, cv1, cv2), q(resonance(cvres))) : par(i, 4, *(40) : bend) : \(notch, bp, hp, lp).(lp, bp, hp, notch);
