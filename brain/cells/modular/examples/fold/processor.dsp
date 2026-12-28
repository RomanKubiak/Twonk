// FOLD: a wave folder. Nothing but this file: the panel is laid out from what is declared here.
declare name "FOLD";
declare ins "in:audio, foldcv:cv, biascv:cv";
declare outs "out:audio, octave:audio";
import("stdfaust.lib");

fold = hslider("[0]FOLD", 1.5, 0.5, 8, 0.01) : si.smoo;
bias = hslider("[1]BIAS[unit:V]", 0, -5, 5, 0.01) : si.smoo;
cv   = hslider("[2]FOLD CV", 0.5, -1, 1, 0.01) : si.smoo;
tone = hslider("[3]TONE[unit:Hz][scale:log]", 9000, 200, 18000, 1) : si.smoo;
kind = nentry("[4]SHAPE[style:menu{'SINE':0;'TRIANGLE':1}]", 0, 0, 1, 1);

triangle(x) = 1 - 4*abs(p - floor(p) - 0.5) with { p = x/4 + 0.25; };
folded(x) = select2(kind, sin(x*ma.PI/2), triangle(x));

// volts in and out: a wave of the rack is 5 V either way
process(in, foldcv, biascv) = 5*wet : fi.lowpass(2, tone) <: attach(_, abs : an.amp_follower(0.1) : hbargraph("[5]OUT[unit:V]", 0, 5)), 5*(2*wet*wet - 1) : _, fi.dcblocker
with {
    much = max(0.1, fold + cv*foldcv);
    wet = folded((in + bias + biascv)/5*much);
};
