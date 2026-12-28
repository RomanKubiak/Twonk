// A tremolo in the VCA's place. GAIN: how loud. CV's knob: how fast, 2 to 12 Hz.
sr = fconstant(int fSamplingFreq, <math.h>);
gain = hslider("gain", 0, 0, 1, 0.001);
speed = 2 + 10*hslider("amount", 1, 0, 1, 0.001);

process(in, cv, vel) = in*gain*(0.5 + 0.5*sin(6.2831853*phase)) with {
  phase = step ~ _ with { step(p) = wrap(p + speed/sr); wrap(x) = x - (x >= 1); };
};
