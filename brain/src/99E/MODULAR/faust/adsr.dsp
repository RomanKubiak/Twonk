// ADSR of the 99€ rack. In: GATE, RETRIG (volts). Out: ENV, 0 to 10 V, and the same downwards.
// Curves as of a capacitor: the attack aims past the top and is cut off there, the rest runs out.
declare name "adsr";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
seconds(k) = 0.001*exp(9.2103404*k);                              // 1 ms to 10 s

attack = 1 - exp(0.0 - 1.4663371/(sr*seconds(hslider("a", 0.1, 0, 1, 0.001))));
decay = 1 - exp(0.0 - 3.0/(sr*seconds(hslider("d", 0.6, 0, 1, 0.001))));
release = 1 - exp(0.0 - 3.0/(sr*seconds(hslider("r", 0.55, 0, 1, 0.001))));
sustain = hslider("s", 0.6, 0, 1, 0.001) : (step ~ _) with { step(y, x) = y + (x - y)*(1 - exp(0.0 - 250.0/sr)); };

process(gate, retrig) = (loop ~ (_, _)) : (_, !) <: *(10), *(-10) with {
  on = gate > 1;
  start = on & (((gate' > 1) == 0) | ((retrig > 1) & (retrig' <= 1)));
  // rising: 1 from the start until the top
  loop(e1, r1) = e, rising with {
    rising = select2(start, on & (r1 > 0.5) & (e1 < 1), 1);
    e = select2(on, e1 - e1*release, select2(rising, e1 + (sustain - e1)*decay, min(1, e1 + (1.3 - e1)*attack)));
  };
};
