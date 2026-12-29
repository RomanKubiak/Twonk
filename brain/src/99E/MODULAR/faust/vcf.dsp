// VCF of the 99€ rack: four poles in a loop, solved without a delay in it, saturating at its input as a transistor
// ladder does; the other responses are mixed from the poles. Volts in and out.
// In: IN, V/OCT, FM 1, FM 2, RES. Out: LP 24, LP 12, BP, HP.
declare name "vcf";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
smooth(x) = step ~ _ with { step(y) = y + (x - y) * (1 - exp(0.0 - 250.0/sr)); };

cutoff = smooth(10*hslider("cutoff", 0.7, 0, 1, 0.001));          // 16 Hz to 16 kHz
fm1 = smooth(hslider("fm1", 0, -1, 1, 0.001));                    // octaves a volt
fm2 = smooth(hslider("fm2", 0, -1, 1, 0.001));
res = smooth(hslider("res", 0, 0, 1, 0.001));
drive = smooth(1 + 7*hslider("drive", 0, 0, 1, 0.001)^2);

process(in, voct, cv1, cv2, cvres) = (loop ~ (_, _, _, _)) : !, !, !, !, _, _, _, _ with {
  hz = 16.0*exp(0.69314718*min(11, max(-2, cutoff + voct + cv1*fm1 + cv2*fm2)));
  g = tan(3.14159265*min(20000.0, 0.45*sr)/sr : min(3.14159265*hz/sr));
  k = 5*min(1, max(0, res + 0.1*cvres));                          // it sings from 4 on: four fifths of the knob
  G = g/(1 + g);
  hiss = 0.00001*((+(12345) ~ *(1103515245))/2147483647.0);       // what starts it singing
  x = in*drive*(1 + 0.3*k) + hiss;                                // some of the lows the loop takes, back

  loop(s1, s2, s3, s4) = 2*y1 - s1, 2*y2 - s2, 2*y3 - s3, 2*y4 - s4, y4*back, y2*back, 2*(y1 - y2)*back, (u - 4*y1 + 6*y2 - 4*y3 + y4)*back with {
    S = (((s1*G + s2)*G + s3)*G + s4)/(1 + g);
    u = bend((x - k*S)/(1 + k*G*G*G*G));
    y1 = s1 + G*(u - s1);
    y2 = s2 + G*(y1 - s2);
    y3 = s3 + G*(y2 - s3);
    y4 = s4 + G*(y3 - s4);
  };
  back = 1/(1 + 0.45*(drive - 1));
  bend(v) = 12*t*(27 + t*t)/(27 + 9*t*t) with { t = min(3, max(-3, v/12)); };   // near tanh, 12 V at most
};
