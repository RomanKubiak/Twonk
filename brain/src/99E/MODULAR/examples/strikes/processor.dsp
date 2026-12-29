// STRIKES: plays sounds of the folder, one a trigger. Put others in place of these files, or more of them into the list.
declare name "STRIKES";
declare ins "trig:trigger, voct:cv, pick:cv";
declare outs "left:audio, right:audio";
import("stdfaust.lib");

sounds = soundfile("sounds[url:{'low.wav';'wood.wav';'metal.wav'}]", 2);
which = nentry("[0]SOUND[style:menu{'LOW':0;'WOOD':1;'METAL':2}]", 0, 0, 2, 1);
tune  = hslider("[1]TUNE[unit:ST]", 0, -24, 24, 0.1);
decay = hslider("[2]DECAY[unit:s][scale:log]", 1.5, 0.02, 4, 0.01);
level = hslider("[3]LEVEL", 0.8, 0, 1, 0.01) : si.smoo;
hit   = button("[4]HIT");

process(trig, voct, pick) = play : *(amp), *(amp) : attach(_, env : hbargraph("env", 0, 1)), _
with {
    strike = max(trig > 2, hit) : ba.impulsify;
    part = which + pick*0.3 : ba.sAndH(strike) : int : max(0) : min(2);   // last of all kept in range: Faust wants to see it
    size = part, 0 : sounds : _, !, !, !;
    rate = part, 0 : sounds : !, _, !, !;
    speed = rate/ma.SR*pow(2, voct + tune/12);
    at = (_ + speed : min(1e6) : *(1 - strike)) ~ _;
    // between two samples: a line
    read(i) = part, int(min(size - 1, i)) : sounds : !, !, _, _;
    play = (read(at), read(at + 1)) : mixed with { f = at - floor(at); mixed(a, b, c, d) = a*(1 - f) + c*f, b*(1 - f) + d*f; };
    env = (select2(strike, _*ba.tau2pole(decay/3), 1)) ~ _;
    amp = 5*level*env*(at < size - 1);
};
