// FILTERS of the 99€ rack: the diode ladder, 24 dB, by Eric Tarr (faustfilters/diodeladder.dsp).
declare name "diodeladder";
import("filters.lib");
f = library("faustfilters/diodeladder.dsp");
q(r) = 0.707 + 24.293*0.995*r;
// it clips at its input, 40 dB up: 5 V just reach that here, and DRIVE goes all the way
process(in, voct, cv1, cv2, cvres) = in*0.002*gain(40) : f.diodeLadder(hertz(voct, cv1, cv2), q(resonance(cvres))) : *(5) : bend <: _, *(0), *(0), *(0);
