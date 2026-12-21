// The X/Y pad: three fingers, three points; their physics, and the take with all three.

#include "ModMatrix.hpp"
#include "Parameters.hpp"
#include "XyPad.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <chrono>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static bool near(float a, float b, float within = 1e-3f) { return std::fabs(a - b) < within; }

int main()
{
    Parameters params;
    XyPad::registerParams(params);
    XyPad pad(params);
    const auto value = [&](const char* id) { return params.find(id) ? params.find(id)->value() : -1.0f; };
    double t = 100.0;
    const auto run = [&](double seconds) {
        for (double end = t + seconds; t < end; t += 0.01) pad.update(t, 0, false, 120.0);
    };

    // three fingers down at once, each its point and parameters
    run(0.05);
    pad.finger(0, true, 0.1f, 0.2f);
    pad.finger(1, true, 0.5f, 0.9f);
    pad.finger(2, true, 0.8f, 0.3f);
    run(0.05);
    ck("three fingers: three points", near(value("xypad.x"), 0.1f) && near(value("xypad.y"), 0.2f) && near(value("xypad.x2"), 0.5f) &&
                                          near(value("xypad.y2"), 0.9f) && near(value("xypad.x3"), 0.8f) && near(value("xypad.y3"), 0.3f));
    ck("... each touched", near(value("xypad.touch"), 1.0f) && near(value("xypad.touch2"), 1.0f) && near(value("xypad.touch3"), 1.0f));
    // the second lets go; the others stay
    pad.finger(1, false);
    run(0.05);
    ck("one let go: its touch off, the others on", near(value("xypad.touch2"), 0.0f) && near(value("xypad.touch"), 1.0f) && near(value("xypad.touch3"), 1.0f));
    ck("... HOLD: it stays where it was", near(value("xypad.x2"), 0.5f) && near(value("xypad.y2"), 0.9f));
    // SPRING: each goes back to the middle on its own
    params.find("xypad.mode")->set(XyPad::spring);
    run(1.0);
    ck("SPRING: the one let go is back in the middle", near(value("xypad.x2"), 0.5f, 0.01f) && near(value("xypad.y2"), 0.5f, 0.01f));
    ck("... the held ones stay under their fingers", near(value("xypad.x"), 0.1f) && near(value("xypad.x3"), 0.8f));
    pad.finger(0, false);
    pad.finger(2, false);
    run(1.0);
    ck("... and the others too, once let go", near(value("xypad.x"), 0.5f, 0.01f) && near(value("xypad.y3"), 0.5f, 0.01f));
    // another screen's finger does not take a point held here
    params.find("xypad.mode")->set(XyPad::hold);
    pad.finger(0, true, 0.3f, 0.3f, 0);
    pad.finger(0, true, 0.9f, 0.9f, 1);
    run(0.02);
    ck("a point held on one screen is not taken by another's", near(value("xypad.x"), 0.3f));
    pad.finger(0, false, 0.0f, 0.0f, 0);

    // BOUNCE: thrown, it flies on, and the screens keep their frame rate while it does
    params.find("xypad.mode")->set(XyPad::bounce);
    params.find("xypad.friction")->set(0.0f);
    for (int k = 0; k < 4; ++k) {   // the finger's speed is by the steady clock: a real 30 ms a move
        pad.finger(1, true, 0.2f + 0.05f * static_cast<float>(k), 0.5f);
        run(0.03);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    pad.finger(1, false);
    run(3.0);
    ck("BOUNCE: three seconds on, the ball still moves", pad.moving());
    params.find("xypad.mode")->set(XyPad::hold);
    run(0.02);
    ck("HOLD, nothing held: still, the screens may idle", !pad.moving());

    // a take of all three, its record and back
    params.find("xypad.sync")->set(0.0f);
    params.find("xypad.bars")->set(0.0f);   // 1 bar: 4 beats, 2 s at 120
    pad.record();
    pad.finger(0, true, 0.2f, 0.4f);
    pad.finger(2, true, 0.7f, 0.6f);
    run(2.2);
    pad.finger(0, false);
    pad.finger(2, false);
    ck("the take: recorded and playing", pad.hasTake() && pad.recState() == XyPad::Rec::idle);
    const std::string line = pad.capture();
    ck("... its record has the third point's", line.find(",700,600,1000") != std::string::npos);
    XyPad again(params);
    again.apply(line);
    ck("... and comes back with it", again.hasTake() && near(again.takePoints()[10][2].x, 0.7f) && near(again.takePoints()[10][0].y, 0.4f));
    XyPad old(params);
    std::string oneLine = "xyrec 4 0.0000";   // as a session kept it: a point a field
    for (int i = 0; i < 4 * XyPad::pointsPerBeat; ++i) oneLine += " 250,750,1000";
    old.apply(oneLine);
    ck("a take of the one point (before three) still loads", old.hasTake() && near(old.takePoints()[5][0].x, 0.25f) && near(old.takePoints()[5][1].x, 0.5f));

    // the ROUTES page lists the points as sources, by their names
    bool listed = false;
    for (const ModMatrix::Endpoint& e : ModMatrix::sources(params))
        if (e.label == "PAD Y3") listed = true;
    ck("ROUTES: PAD Y3 is a source", listed);
    bool asDestination = false;
    for (const ModMatrix::Endpoint& e : ModMatrix::destinations(params))
        if (e.label.find("xypad.touch2") != std::string::npos || e.key.find("xypad.touch2") != std::string::npos) asDestination = true;
    ck("... and no destination", !asDestination);

    std::printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
