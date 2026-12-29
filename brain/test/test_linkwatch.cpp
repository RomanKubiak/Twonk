// When the odyssey board is unplugged and plugged back in, sending to its old ALSA
// port does not fail, so the link has to notice for itself. LinkWatch is that decision.

#include "CORE/LinkWatch.hpp"

#include <cstdio>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main()
{
    // ---- silence only counts once the board has been heard -----------------
    {
        LinkWatch w;
        w.reset(100.0);
        ck("never heard: silence is not a dead link", !w.silent(200.0));
        w.heard(100.1);
        ck("telemetry at 10 Hz keeps it alive", !w.silent(100.2));
        bool alive = true;
        for (double t = 100.2; t < 105.0; t += 0.1) {
            w.heard(t);
            alive = alive && !w.silent(t + 0.1);
        }
        ck("...for as long as it keeps coming", alive);
        ck("a short gap is tolerated", !w.silent(105.0 + 1.0));
        ck("a gap past the limit is a dead link", w.silent(105.0 + 2.0));
    }

    // ---- reopening forgets the old link ------------------------------------
    {
        LinkWatch w;
        w.reset(0.0);
        w.heard(0.5);
        ck("the old link went quiet", w.silent(10.0));
        w.reset(10.0);
        ck("a reopened link is not judged by the old one", !w.silent(20.0));
    }

    // ---- the port check is paced -------------------------------------------
    {
        LinkWatch w;
        w.reset(0.0);
        int checks = 0;
        for (double t = 0.0; t < 10.0; t += 1.0 / 60.0)    // a 60 fps frame loop
            if (w.portCheckDue(t)) ++checks;
        ck("port list looked at about once a second", checks >= 9 && checks <= 10);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
