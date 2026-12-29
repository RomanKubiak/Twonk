// MIXER of the 99€ rack: four into one, for audio and for CV. Clean up to 6 V, then it rounds off towards 10 V.
// In: IN 1 to 4. Out: OUT, and the same upside down.
declare name "mixer";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
smooth(x) = step ~ _ with { step(y) = y + (x - y) * (1 - exp(0.0 - 250.0/sr)); };

l1 = smooth(hslider("l1", 0.7, 0, 1, 0.001)^2);
l2 = smooth(hslider("l2", 0.7, 0, 1, 0.001)^2);
l3 = smooth(hslider("l3", 0.7, 0, 1, 0.001)^2);
l4 = smooth(hslider("l4", 0.7, 0, 1, 0.001)^2);
master = smooth(4*hslider("master", 0.5, 0, 1, 0.001)^2);

process(a, b, c, d) = limit((a*l1 + b*l2 + c*l3 + d*l4)*master) <: _, *(-1) with {
  limit(x) = select2(abs(x) > 6, x, select2(x > 0, -1, 1)*(6 + 4*soft((abs(x) - 6)/4)));
  soft(v) = t*(27 + t*t)/(27 + 9*t*t) with { t = min(3, v); };
};
