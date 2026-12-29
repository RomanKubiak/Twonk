// The Bluetooth controllers' controls as mod sources: what a node's capabilities become, the
// sticks' middle, a remote's keys, motion at rest.
#include "CONTROL/BtPads.hpp"

#include <cmath>
#include <cstdio>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static input_absinfo range(int lo, int hi, int now, int flat = 0, int resolution = 0)
{
    input_absinfo i{};
    i.minimum = lo, i.maximum = hi, i.value = now, i.flat = flat, i.resolution = resolution;
    return i;
}

static const PadNode::Control* find(const PadNode& n, const std::string& label)
{
    for (const auto& c : n.controls())
        if (c.label == label) return &c;
    return nullptr;
}
static float at(const PadNode& n, const std::string& label)
{
    const auto* c = find(n, label);
    return c ? c->value : -1.0f;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main()
{
    // a DualSense as hid-playstation has it
    PadCaps c;
    c.name = "DualSense Wireless Controller", c.vendor = 0x054c;
    for (int a : {ABS_X, ABS_Y, ABS_RX, ABS_RY}) c.axes.push_back({a, range(0, 255, 128)});
    for (int a : {ABS_Z, ABS_RZ}) c.axes.push_back({a, range(0, 255, 0)});
    for (int a : {ABS_HAT0X, ABS_HAT0Y}) c.axes.push_back({a, range(-1, 1, 0)});
    c.keys = {BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST, BTN_TL, BTN_TR, BTN_MODE};
    ck("a pad is usable, and the screen does not get it", PadNode::usable(c) && PadNode(c).ours());
    PadNode n(c);
    ck("every axis and button is listed", n.controls().size() == 15);
    ck("a stick rests in the middle, a trigger at 0", at(n, "LEFT STICK X") == 0.5f && at(n, "RIGHT TRIGGER") == 0.0f);
    n.event(EV_ABS, ABS_X, 133);
    ck("a stick a little off its middle is still in the middle", at(n, "LEFT STICK X") == 0.5f);
    n.event(EV_ABS, ABS_X, 255);
    n.event(EV_ABS, ABS_Y, 0);   // away from the player
    ck("right is 1, up is 1", near(at(n, "LEFT STICK X"), 1.0f) && near(at(n, "LEFT STICK Y"), 1.0f));
    n.event(EV_ABS, ABS_RZ, 255);
    n.event(EV_ABS, ABS_HAT0Y, -1);
    ck("a trigger pulled is 1; the D-pad up is 1", near(at(n, "RIGHT TRIGGER"), 1.0f) && at(n, "PAD Y") == 1.0f);
    n.event(EV_KEY, BTN_SOUTH, 1);
    ck("Sony's names on Sony's buttons", at(n, "CROSS") == 1.0f && find(n, "A") == nullptr);
    n.event(EV_KEY, BTN_SOUTH, 0);
    ck("let go it is 0", at(n, "CROSS") == 0.0f);

    // a pad known only by its descriptor: the right stick on Z RZ, triggers on gas and brake
    PadCaps g;
    g.name = "Xbox Wireless Controller", g.vendor = 0x045e;
    for (int a : {ABS_X, ABS_Y, ABS_Z, ABS_RZ}) g.axes.push_back({a, range(0, 65535, 32768)});
    for (int a : {ABS_GAS, ABS_BRAKE}) g.axes.push_back({a, range(0, 1023, 0)});
    g.keys = {BTN_SOUTH, BTN_EAST};
    PadNode x(g);
    ck("Z and RZ are its right stick, resting in the middle", at(x, "RIGHT STICK X") == 0.5f && at(x, "RIGHT STICK Y") == 0.5f);
    ck("gas and brake are its triggers", at(x, "RIGHT TRIGGER") == 0.0f && at(x, "LEFT TRIGGER") == 0.0f && find(x, "A"));

    // motion: lying still says nothing, turned over it does
    PadCaps m;
    m.name = "DualSense Wireless Controller Motion Sensors", m.motion = true;
    for (int a : {ABS_X, ABS_Y, ABS_Z}) m.axes.push_back({a, range(-32768, 32767, 0, 0, 8192)});
    for (int a : {ABS_RX, ABS_RY, ABS_RZ}) m.axes.push_back({a, range(-2097152, 2097152, 0, 0, 1024)});
    PadNode s(m);
    const float before = at(s, "TILT X");
    for (int i = 0; i < 1000; ++i) s.event(EV_ABS, ABS_X, i % 2 ? 60 : -60);
    ck("motion at rest does not move its source", at(s, "TILT X") == before && near(before, 0.5f));
    for (int i = 0; i < 100; ++i) s.event(EV_ABS, ABS_X, 8192);
    ck("on its side is 1", near(at(s, "TILT X"), 1.0f));
    for (int i = 0; i < 100; ++i) s.event(EV_ABS, ABS_RX, -180 * 1024);
    ck("half a turn a second is half way", near(at(s, "TURN X"), 0.25f));

    // a small VR remote: claims every media key, sends like a mouse
    PadCaps r;
    r.name = "VR BOX", r.wheels = {REL_X, REL_Y, REL_WHEEL};
    for (int k = 1; k < 200; ++k) r.keys.push_back(k);
    r.keys.push_back(BTN_LEFT);
    PadNode v(r);
    ck("a remote is usable and not kept from the screen", PadNode::usable(r) && !v.ours());
    ck("its keys are not listed before they are pressed", v.controls().size() == 3);
    ck("pressed: listed, once", v.event(EV_KEY, KEY_VOLUMEUP, 1) && !v.event(EV_KEY, KEY_VOLUMEUP, 0) && !v.event(EV_KEY, KEY_VOLUMEUP, 1) && v.controls().size() == 4);
    ck("a key let go that was never pressed is not", !v.event(EV_KEY, KEY_PLAYPAUSE, 0) && v.controls().size() == 4);
    for (int i = 0; i < 40; ++i) v.event(EV_REL, REL_X, 5);
    ck("moved right, it stays there", near(at(v, "MOVE X"), 0.7f));

    PadCaps k;
    k.name = "Keyboard K380", k.keys = {KEY_Q, KEY_SPACE, KEY_LEFTSHIFT, KEY_VOLUMEUP};
    PadCaps h;
    h.name = "WH-1000XM4 (AVRCP)", h.keys = {KEY_PLAYPAUSE, KEY_NEXTSONG};
    ck("a keyboard and a headset are not controllers", !PadNode::usable(k) && !PadNode::usable(h));
    ck("names as keys", BtPads::slug("Joy-Con (L)") == "joy-con-l" && BtPads::slug("  ") == "controller");

    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
