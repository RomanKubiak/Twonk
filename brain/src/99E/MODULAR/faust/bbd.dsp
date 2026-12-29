// BBD of the 99€ rack: a bucket brigade with its high-speed clock, after Doepfer's A-188-1 (its manual, its scheme and the
// curve of its VCO; no code or circuit of theirs is here). Volts in and out.
// In: CV 1, CV 2, IN, IN, CLK IN, FB IN (the last two have -100 V while nothing is in them). Out: CLK, CV, BBD, MIX.
//
// The clock is a phase, and each time it goes round the buckets move on by one: a voltage goes in, the oldest one comes out
// and is held. A chip of n stages holds n/2 voltages (it takes two buckets to hand one on). There can be several rounds
// to a sample, so the buckets are in eight banks, and each bank sees one round at most. What comes out is the average of
// what was held during the sample. Nothing filters what goes in or out: a slow clock folds, steps and whines.
declare name "bbd";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
pole(hz) = 1 - exp(0.0 - 6.2831853*hz/sr);
follow(a, x) = step ~ _ with { step(y) = y + (x - y)*a; };
smooth(x) = follow(pole(40), x);
way(x) = smooth(x - 1);                                           // a switch: -, OFF, +

delay = smooth(hslider("delay", 0.7, 0, 1, 0.001));
cv2amount = smooth(hslider("cv2", 0, 0, 1, 0.001));
level = smooth(hslider("level", 0.75, 0, 1, 0.001));
feedback = smooth(1.15*hslider("fb", 0, 0, 1, 0.001));            // it sings before the end of the knob
mix = smooth(hslider("mix", 0.5, 0, 1, 0.001));
chip = int(nentry("stages", 3, 0, 5, 1));                         // 128, 256, 512, 1024, 2048, 4096 stages
way1 = way(nentry("pol1", 2, 0, 2, 1));
way2 = way(nentry("pol2", 2, 0, 2, 1));
wayfb = way(nentry("polfb", 2, 0, 2, 1));
waymix = way(nentry("polmix", 2, 0, 2, 1));
bent = nentry("track", 0, 0, 1, 1) > 0.5;

all = 4095;                                                       // rounds are counted in 12 bits
half = 64 << chip;                                                // rounds from in to out
fastest = select2(chip > 3, 450000.0, 250000.0);                  // the VCO is trimmed to its chip

process(cv1, cv2, in1, in2, clkin, fbin) = (loop ~ _ : _, _) : \(bbd, wet).(clk, volts, bbd, dry*(1 - mix) + wet'*waymix*mix) with {
  // the high-speed VCO: 9 V is its fastest, an octave less for each volt less, or as the real one's curve has it
  volts = 9*delay + cv1*way1 + cv2*cv2amount*way2;
  under = min(11, max(0, 9 - volts));
  hz = fastest*exp(0.0 - 0.69314718*select2(bent, under, under*(0.753 + 0.0533*under)));
  outside = clkin > -50;
  tick = (clkin > 1) & (clkin' <= 1);
  dp = select2(outside, min(7.9, 0.5*hz/sr), 0.5*tick);           // rounds in this sample: half of the clock, as it has two phases
  rate = max(0.000001, select2(outside, dp, follow(pole(3), dp)));
  clk = select2(outside, 5*(2*f - int(2*f) < 0.5)*(hz < 0.45*sr), clkin);   // (faster than that no cable here can carry)

  // where the clock is as things go in: the rounds counted, and the part of the next
  f = turn ~ _ with { turn(x) = x + dp - int(x + dp); };
  ins = int(f' + dp);
  n = turn ~ _ with { turn(x) = (x + ins) & all; };

  full = (turn ~ _)' >= half with { turn(x) = min(all, x + ins); };    // (a cleared program still has its table's old rounds)

  // where it is as they come out: a sample and a half ahead, which is what the feedback loses here on its way round
  readphase = turn ~ (_, _) with {
    turn(fr, nr) = x - int(x), (nr + int(x)) & all with {
      ahead = float(((nr - n' + 8) & all) - 8) + fr - f';
      x = fr + min(7.9, max(0, dp + select2(outside, 1.5*dp, 0) - ahead));
    };
  };
  fr = readphase : _, !;
  nr = readphase : !, _;
  outs = (nr - nr') & all;
  dr = max(0.000001, float(outs) + fr - fr');

  dry = (in1 + in2)*level;
  whine = 0.005*square*min(1, max(0, (22000 - rate*sr)/6000)) with {   // the clock itself, once one can hear it
    up(x) = min(x, 1 - x);
    square = select2(dp > 0, 1 - 2*(f >= 0.5), (up(f) - up(f'))/max(0.000001, dp));
  };
  hiss = (+(12345) ~ *(1103515245))/2147483647.0*0.001*(1 + 0.04/rate);
  kept = exp(0.0 - half/(rate*sr));                               // the buckets leak: a third is left after a second

  loop(back) = bbd, wet with {
    x = bend(dry + feedback*select2(fbin > -50, back, fbin)) + hiss;
    raw = buckets(x)*kept;
    wet = raw - follow(pole(2), raw) + whine;
    bbd = wet*wayfb;
  };
  // clean up to some 3 V, 5 V at most, a little lopsided
  bend(v) = lid(v + 0.25) - 0.25 with { lid(u) = u/sqrt(sqrt(1 + (u*0.2)*(u*0.2)*(u*0.2)*(u*0.2))); };

  buckets(x) = (hold ~ (_, _)) : !, !, _ with {
    // bank j: which round of this sample is its, counted from 0
    mine(j, from) = (j - from - 1) & 7;
    row(m) = (m & all) >> 3;
    y(j) = rwtable(513, 0.0, to, x' + (x - x')*min(1, (k + 1 - f')/max(0.000001, dp)), row(nr' + 1 + mine(j, nr') - half)) : \(old).(select2(full, 0, old)) with {
      k = mine(j, n');
      to = select2(k < ins, 512, row(n' + 1 + k));                // (512: nowhere)
    };
    smear = min(0.4, 0.00024*half);                               // each hand-over leaves a little behind
    hold(last, held) = pick(y) : \(new).(select2(outs > 0, last, new), select2(outs > 0, held, pick(z)), total) with {
      z(j) = select2(k == 0, y((j + 7) & 7), last) : \(before).(y(j) + (before - y(j))*smear) with { k = mine(j, nr'); };
      pick(g) = sum(j, 8, g(j)*(mine(j, nr') == outs - 1));       // the last to come out
      at(k) = min(1, (k + 1 - fr')/dr);
      total = held*select2(outs > 0, 1, at(0)) + sum(j, 8, z(j)*(mine(j, nr') < outs)*(at(mine(j, nr') + 1) - at(mine(j, nr'))));
    };
  };
};
