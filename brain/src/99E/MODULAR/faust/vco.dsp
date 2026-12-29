// VCO of the 99€ rack. Inputs and outputs are its jacks in order, in volts; a control's name is its value's id.
// In: V/OCT, FM, PWM, SYNC. Out: SAW, PULSE, TRIANGLE, SINE, SUB (a square an octave down), all +-5 V.
declare name "vco";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
smooth(x) = step ~ _ with { step(y) = y + (x - y) * (1 - exp(0.0 - 250.0/sr)); };   // a knob, 4 ms

tune = smooth(hslider("tune", 0, -12, 12, 0.01)/12 + hslider("fine", 0, -100, 100, 0.1)/1200
     + select2(range > 0.5, -7, range - 3));                                       // LOW, 32', 16', 8', 4', 2'
range = nentry("range", 3, 0, 5, 1);
width = smooth(hslider("pw", 0.5, 0, 1, 0.001));
depth = smooth(hslider("fm", 0, 0, 1, 0.001)^2);
pwmdepth = smooth(hslider("pwm", 0.5, 0, 1, 0.001));
linear = nentry("fmmode", 0, 0, 1, 1) > 0.5;

process(voct, fm, pwm, sync) = saw, pulse, tri, sine, sub : par(i, 5, *(5)) with {
  // 0 V at 8' is C2 (note 36), as MIDI > CV has it
  octaves = tune + voct + select2(linear, fm*depth, 0);
  hz = 65.40639 * exp(0.69314718*min(9, max(-16, octaves))) * select2(linear, 1, max(0, 1 + 0.8*fm*depth));
  dt = max(0.0000001, min(0.45, hz/sr));

  // a sync pulse rises past 1 V: `a` is how long ago, in samples
  edge = (sync > 1) & (sync' <= 1);
  a = select2(edge, 0, (sync - 1)/max(0.000001, sync - sync'));

  // the phase, and the divider under it
  phase = loop ~ (_, _) with {
    loop(p1, q1) = select2(edge, wrap(p1 + dt), a*dt), select2(edge | (p1 + dt >= 1), q1, 1 - q1);
  };
  wrap(x) = x - (x >= 1);
  p = phase : _, !;
  q = phase : !, _;
  s = 1 - 2*q;                             // the sub, +-1

  // what a jump of 2 leaves over (polyBLEP), and a corner (polyBLAMP): just after, just before
  lo(x) = select2((x < dt) & (1 - edge), 0, 0 - (1 - x/dt)^2);
  hi(x) = select2(x > 1 - dt, 0, (1 - (1 - x)/dt)^2);
  jump(x) = lo(x) + hi(x);
  corner(x) = (max(0, 1 - x/dt)^3 + max(0, 1 - (1 - x)/dt)^3)/6;

  w = min(0.98, max(0.02, width + 0.1*pwm*pwmdepth));
  saw0(x) = 2*x - 1;
  pulse0(x) = select2(x < w, -1, 1);
  tri0(x) = 1 - 4*abs(x - 0.5);

  // sync cuts the wave where it stands: the jump's leftovers go to the samples on both sides, so all is a sample late
  ps = wrap(p' + dt*(1 - a));
  cut(now, h) = now' + select2(edge, 0, h*a*a/2) - select2(edge, 0, h*(1 - a)^2/2)';

  saw = cut(saw0(p) - jump(p), -1 - saw0(ps));
  pulse = cut(pulse0(p) + jump(p) - jump(wrap(p + 1 - w)), 1 - pulse0(ps));
  tri1 = tri0(p) + 8*dt*(corner(p) - corner(wrap(p + 0.5)));
  tri = cut(tri1, -1 - tri0(ps));
  sine = cut(bend(tri0(p)), -1 - bend(tri0(ps)));
  bend(x) = x*(1.5707963 - x*x*(0.6459641 - x*x*(0.0796926 - x*x*0.0046818)));     // sin(x*pi/2)
  sub = cut(s*(1 + lo(p) - hi(p)), 2*s);
};
