// VCA of the 99€ rack. In: IN, CV, VEL (0 to 10 V; VEL has 10 V while nothing is in it). Out: OUT.
declare name "vca";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
smooth(x) = step ~ _ with { step(y) = y + (x - y) * (1 - exp(0.0 - 250.0/sr)); };

gain = smooth(hslider("gain", 0, 0, 1, 0.001));
amount = smooth(hslider("amount", 1, 0, 1, 0.001));
curved = nentry("resp", 0, 0, 1, 1) > 0.5;

process(in, cv, vel) = in*select2(curved, g, g*g*g) with {
  g = min(1, max(0, gain + amount*0.01*cv*max(0, vel)));
};
