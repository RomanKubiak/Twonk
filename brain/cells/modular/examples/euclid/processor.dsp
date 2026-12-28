// EUCLID: so many hits spread over so many steps as evenly as they go. Its face is panel.lua.
declare name "EUCLID";
declare ins "clock:clock, reset:trigger, hits:cv";
declare outs "gate:gate, off:gate, accent:trigger";
import("stdfaust.lib");

steps  = hslider("[0]STEPS", 16, 1, 16, 1);
hits   = hslider("[1]HITS", 5, 0, 16, 1);
rotate = hslider("[2]ROTATE", 0, 0, 15, 1);

high(x) = x > 2;
edge(x) = high(x) & (1 - high(x'));
process(clock, reset, cv) = 10*on*high(clock), 10*(1 - on)*high(clock), 10*(at == 0)*high(clock)*ran
with {
    n = int(steps);
    k = int(min(steps, max(0, hits + cv*1.6)));           // 10 V: all of them
    ran = max(edge(clock)) ~ *(1 - edge(reset));          // no step before the first clock
    at = go ~ _ : hbargraph("step", 0, 15) : int;
    go(p) = select2(edge(reset), select2(edge(clock), int(p), int(p + 1)%n), n - 1);
    on = ((at + int(rotate))*k%n < k)*ran;
};
