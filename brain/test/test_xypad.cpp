// The X/Y pad: three fingers, three points; their physics, and the take with all three.

#include "MOD/ModMatrix.hpp"
#include "CORE/Parameters.hpp"
#include "MOD/XyPad.hpp"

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

    // the turn: a finger that circles turns its point, clockwise up, a turn a circle
    const auto circle = [&](float turns, float phase = 0.0f) {
        const int steps = static_cast<int>(std::fabs(turns) * 60.0f);
        for (int i = 0; i <= steps; ++i) {
            const float a = phase + (turns < 0.0f ? -1.0f : 1.0f) * 6.2831853f * static_cast<float>(i) / 60.0f;
            pad.finger(0, true, 0.5f + 0.2f * std::sin(a), 0.5f + 0.2f * std::cos(a));   // y up: clockwise
            run(0.01);
        }
    };
    const auto off = [](float a, float b) { return std::fabs(a - b - std::round(a - b)); };   // round the turn
    pad.finger(0, true, 0.1f, 0.5f);
    run(0.02);
    const float before = value("xypad.turn");
    for (int i = 0; i < 40; ++i) { pad.finger(0, true, 0.1f + 0.02f * static_cast<float>(i), 0.5f); run(0.01); }
    ck("a finger going straight does not turn its point", near(value("xypad.turn"), before));
    for (int i = 40; i >= 0; --i) { pad.finger(0, true, 0.1f + 0.02f * static_cast<float>(i), 0.5f); run(0.01); }
    ck("... nor going back the way it came", near(value("xypad.turn"), before));
    pad.finger(0, false);
    run(0.02);
    pad.finger(0, true, 0.5f, 0.7f);
    run(0.02);
    const float start = value("xypad.turn");
    circle(1.25f);
    ck("a circle and a quarter clockwise turns it as much", off(value("xypad.turn"), start + 1.25f) < 0.04f);
    ck("... and it turns the right way round", pad.spin(0) > 0.1f);
    pad.finger(0, false);
    run(0.5);
    const float left = value("xypad.turn");
    run(0.5);
    ck("HOLD: it stays turned, and still", near(value("xypad.turn"), left) && !pad.moving());
    params.find("xypad.mode")->set(XyPad::spring);
    run(2.0);
    ck("SPRING: upright again", off(value("xypad.turn"), 0.0f) < 0.01f);
    run(2.0);
    ck("... and then at rest", !pad.moving());

    // BOUNCE: a wall it glances off turns it as a wheel along that wall; SPIN 0 does not
    params.find("xypad.mode")->set(XyPad::bounce);
    params.find("xypad.bounce")->set(1.0f);
    const auto throwIt = [&](float dx, float dy, float x, float y) {
        for (int k = 0; k < 4; ++k) {
            pad.finger(0, true, x + dx * static_cast<float>(k), y + dy * static_cast<float>(k));
            run(0.03);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        pad.finger(0, false);
    };
    const auto wall = [&] {   // until the first bounce off the floor
        float was = value("xypad.y");
        for (int i = 0; i < 500; ++i) {
            run(0.01);
            const float now = value("xypad.y");
            if (now > was) return;
            was = now;
        }
    };
    params.find("xypad.spin")->set(0.0f);
    throwIt(0.03f, -0.04f, 0.2f, 0.4f);
    wall();
    ck("SPIN 0: a wall leaves it as it is", near(pad.spin(0), 0.0f));
    params.find("xypad.spin")->set(1.0f);
    throwIt(0.03f, -0.04f, 0.2f, 0.4f);
    wall();
    const float right = pad.spin(0);
    ck("SPIN: off the floor to the right, clockwise", right > 0.5f && right < 5.0f);
    throwIt(-0.03f, -0.04f, 0.8f, 0.4f);
    wall();
    ck("... to the left, the other way, as fast", pad.spin(0) < 0.0f && near(-pad.spin(0), right, right * 0.5f));
    bool within = true;
    for (int i = 0; i < 500; ++i) { run(0.01); within = within && value("xypad.turn") >= 0.0f && value("xypad.turn") < 1.0f; }
    ck("... round and round within 0..1, never at rest without FRICTION", within && pad.moving());
    params.find("xypad.friction")->set(1.0f);
    run(5.0);
    ck("FRICTION stops the turning too", near(pad.spin(0), 0.0f, 2e-3f) && !pad.moving());
    params.find("xypad.friction")->set(0.0f);
    params.find("xypad.mode")->set(XyPad::hold);
    run(0.02);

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

    ck("... and without turns", near(old.takePoints()[5][0].turn, 0.0f));
    std::string turning = "xyrec 4 0.0000";
    for (int i = 0; i < 4 * XyPad::pointsPerBeat; ++i) turning += " 250,750,1000@" + std::to_string(i % 2 ? 100 : 900) + ",0,500";
    XyPad turned(params);
    turned.apply(turning);
    ck("a take with turns keeps them", turned.hasTake() && near(turned.takePoints()[4][0].turn, 0.9f) && near(turned.takePoints()[5][2].turn, 0.5f) &&
                                           turned.capture().find("@900,0,500") != std::string::npos);
    bool shortWay = true;
    for (int i = 0; i < 100; ++i) {
        t += 0.0037;
        turned.update(t, 0, false, 120.0);
        const float at = turned.point(0).turn;
        shortWay = shortWay && (at >= 0.899f || at <= 0.101f);
    }
    ck("... and plays from 0.9 to 0.1 over the top, not back round", shortWay);
    turned.clearTake();

    // the ROUTES page lists the points as sources, by their names
    bool listed = false, turnListed = false;
    for (const ModMatrix::Endpoint& e : ModMatrix::sources(params))
        if (e.label == "PAD TURN1" && e.key == "param:xypad.turn") turnListed = true;
    ck("ROUTES: PAD TURN1 is a source", turnListed);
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
