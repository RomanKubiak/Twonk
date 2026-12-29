// The thermal camera's picture as PARTIALS' levels, the small display's characters, and the
// Prophet's status message.
#include "CONFIG/DeviceStatus.hpp"
#include "CONTROL/QwiicDevices.hpp"
#include "DRONE/ThermalPartials.hpp"

#include <algorithm>
#include <cstdio>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

using P = ThermalPartials;

static P::Picture room(float base, unsigned seed = 1)
{
    P::Picture p;
    for (float& v : p) {   // the sensor's quarter degrees and its noise
        seed = seed * 1103515245u + 12345u;
        v = base + 0.25f * static_cast<float>(seed >> 16 & 1u) + 0.25f * static_cast<float>(seed >> 17 & 1u);
    }
    return p;
}

static void play(P& t, const P::Picture& p, float seconds)
{
    for (float s = 0; s < seconds; s += 0.1f) {
        t.picture(p, 0.1f);
        for (int i = 0; i < 6; ++i) t.step(1.0f / 60.0f);
    }
}

static float most(const P& t)
{
    float m = 0;
    for (int k = 0; k < P::count; ++k) m = std::max(m, t.level(k));
    return m;
}

int main()
{
    P t;
    play(t, room(25.0f), 3.0f);
    ck("a room with nothing warm in it is silent", most(t) == 0.0f);

    P::Picture hand = room(25.0f);
    hand[7 * 8 + 0] = 32.0f;   // the bottom left
    hand[7 * 8 + 1] = 29.0f;
    hand[0 * 8 + 7] = 32.0f;   // the top right
    play(t, hand, 1.0f);
    ck("the bottom left is partial 1, the top right partial 64", t.level(0) > 0.95f && t.level(63) > 0.95f);
    ck("half as warm is about half the level", t.level(1) > 0.35f && t.level(1) < 0.7f);
    ck("the others stay silent", t.level(2) == 0.0f && t.level(30) == 0.0f && t.level(62) == 0.0f);
    ck("no partial past the 64th", t.level(64) == 0.0f && t.level(127) == 0.0f);
    play(t, hand, 60.0f);
    ck("a hand held for a minute still sounds", t.level(0) > 0.9f);
    play(t, room(25.0f), 1.0f);
    ck("taken away: silent within a second", most(t) < 0.01f);

    P wide;
    P::Picture palm = room(25.0f);
    for (int i = 16; i < 64; ++i) palm[static_cast<std::size_t>(i)] = 32.0f;
    play(wide, room(25.0f), 1.0f);
    play(wide, palm, 3.0f);
    ck("a palm over three quarters of it sounds", wide.level(0) > 0.7f);
    P faint;
    P::Picture little = room(25.0f);
    little[30] = 26.5f;
    play(faint, little, 2.0f);
    ck("a degree above the room is faint, not blown up", most(faint) > 0.0f && most(faint) < 0.4f);

    // turning
    P::Picture n;
    for (std::size_t i = 0; i < n.size(); ++i) n[i] = static_cast<float>(i);
    ck("way 0 is the picture as it is", P::turned(n, 0) == n);
    ck("a quarter turn clockwise: the bottom left comes to the top left", P::turned(n, 1)[0] == 56.0f && P::turned(n, 1)[7] == 0.0f);
    ck("four quarter turns come back", P::turned(P::turned(P::turned(P::turned(n, 1), 1), 1), 1) == n);
    ck("two quarters are a half", P::turned(P::turned(n, 1), 1) == P::turned(n, 2));
    ck("mirrored: left and right change places", P::turned(n, 4)[0] == 7.0f && P::turned(n, 4)[63] == 56.0f);
    bool distinct = true;
    for (int a = 0; a < 8; ++a)
        for (int b = 0; b < a; ++b) distinct = distinct && P::turned(n, a) != P::turned(n, b);
    ck("the eight ways all differ", distinct);

    // the display: each segment of each digit its own bit, only the even bytes used
    const auto eight = QwiicDevices::segments("8888");
    int bits = 0;
    bool odd = false;
    for (std::size_t i = 0; i < eight.size(); ++i) {
        for (int b = 0; b < 8; ++b) bits += eight[i] >> b & 1;
        odd = odd || (i % 2 && eight[i]);
    }
    ck("8888 lights eight segments a digit", bits == 32 && !odd);
    const auto blank = QwiicDevices::segments("");
    ck("nothing lights nothing", std::all_of(blank.begin(), blank.end(), [](unsigned char b) { return b == 0; }));
    const auto one = QwiicDevices::segments("   1");
    ck("the fourth digit is on rows 3 and 7", one[2] == 0x08 && one[4] == 0x08 && one[6] == 0x80);

    // the Prophet's status
    DeviceStatus::Prophet p;
    const unsigned char good[] = {0xF0, 0x7D, 'P', 1, 42, 57, 3, 0xF7}, other[] = {0xF0, 0x01, 0x0A, 1, 42, 57, 3, 0xF7};
    ck("the Prophet's status is read", DeviceStatus::parseProphet(good, sizeof good, p) && p.load == 42 && p.peak == 57 && p.voices == 3);
    ck("another SysEx is not one", !DeviceStatus::parseProphet(other, sizeof other, p) && !DeviceStatus::parseProphet(good, 7, p));

    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
