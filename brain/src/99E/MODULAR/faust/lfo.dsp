// LFO of the 99€ rack. In: RATE (1 V/octave), RESET. Out: SINE, TRIANGLE, SAW, SQUARE, S&H, NOISE, all +-5 V.
declare name "lfo";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
smooth(x) = step ~ _ with { step(y) = y + (x - y) * (1 - exp(0.0 - 250.0/sr)); };

rate = smooth(9.9657843*hslider("rate", 0.5, 0, 1, 0.001) + 5.6438562*nentry("range", 0, 0, 1, 1));   // from 0.02 Hz up 1000 times; FAST: 50 times that
warp = smooth(0.02 + 0.96*hslider("warp", 0.5, 0, 1, 0.001));

process(cv, reset) = sine, tri, saw, square, held, noise : par(i, 6, *(5)) with {
  dt = min(0.4, 0.02*exp(0.69314718*min(17, max(-8, rate + cv)))/sr);
  start = (reset > 1) & (reset' <= 1);
  p = loop ~ _ with { loop(p1) = select2(start, wrap(p1 + dt), 0); wrap(x) = x - (x >= 1); };
  turn = start | (p < p');
  tri = select2(p < warp, 1 - 2*(p - warp)/(1 - warp), 2*p/warp - 1);              // WARP: where the top is
  sine = tri*(1.5707963 - tri*tri*(0.6459641 - tri*tri*(0.0796926 - tri*tri*0.0046818)));
  saw = 2*p - 1;
  square = select2(p < warp, -1, 1);
  noise = (+(12345) ~ *(1103515245))/2147483647.0;
  held = hold ~ _ with { hold(h) = select2(turn, h, noise); };
};
