// Which display is the main screen, the small panel and the strip, and the turned strip's
// geometry: what is drawn and what a finger touches have to agree.

#include "UI/Backlight.hpp"
#include "UI/Screens.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static bool is(const screens::Roles& r, int main, int small, int strip) { return r.main == main && r.small == small && r.strip == strip; }
static bool at(screens::Point p, float x, float y) { return std::fabs(p.x - x) < 0.01f && std::fabs(p.y - y) < 0.01f; }

int main()
{
    using screens::assign;
    const screens::Size small{800, 480}, big{1920, 1080}, strip{480, 1920};
    ck("one display: the main", is(assign({small}), 0, -1, -1));
    ck("none listed: the first", is(assign({}), 0, -1, -1));
    ck("two: the larger is the main", is(assign({small, big}), 1, 0, -1));
    ck("...either way round", is(assign({big, small}), 0, 1, -1));
    ck("three, the strip last", is(assign({small, big, strip}), 1, 0, 2));
    ck("three, the strip first", is(assign({strip, small, big}), 2, 1, 0));
    ck("the strip has more pixels than the small panel, yet is not main", is(assign({small, strip}), 0, -1, 1));
    ck("the big one and the strip", is(assign({strip, big}), 1, -1, 0));
    ck("the strip alone is the main", is(assign({strip}), 0, -1, -1));
    ck("a strip that scans sideways is one too", is(assign({{1920, 480}, big}), 1, -1, 0));

    for (const int degrees : {0, 90, 180, 270}) {
        const screens::Turn t{degrees, strip};
        const screens::Size up = t.upright();
        ck("upright: long side across when turned a quarter", degrees % 180 == 0 ? up.w == 480 : up.w == 1920 && up.h == 480);
        const screens::Point p = t.toPanel({100.0f, 30.0f});
        ck("a point lands on the panel", p.x >= 0.0f && p.x <= 480.0f && p.y >= 0.0f && p.y <= 1920.0f);
        ck("a finger there is that point again", at(t.fromPanel(p), 100.0f, 30.0f));
    }
    // clockwise a quarter: the picture's top left is the panel's top right
    ck("90: top left to the top right", at(screens::Turn{90, strip}.toPanel({0.0f, 0.0f}), 480.0f, 0.0f));
    ck("90: top right to the bottom right", at(screens::Turn{90, strip}.toPanel({1920.0f, 0.0f}), 480.0f, 1920.0f));
    ck("270: top left to the bottom left", at(screens::Turn{270, strip}.toPanel({0.0f, 0.0f}), 0.0f, 1920.0f));

    {   // the backlight, on a made-up /sys
        char dir[] = "/tmp/twonk-backlight-XXXXXX";
        const std::filesystem::path root = mkdtemp(dir);
        Backlight none;
        ck("no backlight: not there", !none.open(root.string()));
        none.set(50);   // and nothing happens
        std::filesystem::create_directory(root / "panel");
        std::ofstream(root / "panel" / "max_brightness") << "255\n";
        std::ofstream(root / "panel" / "brightness") << "255\n";
        const auto value = [&] { int v = -1; std::ifstream(root / "panel" / "brightness") >> v; return v; };
        Backlight light;
        ck("a backlight is found", light.open(root.string()));
        light.set(50);
        ck("half of 255", value() == 127);
        light.set(0);
        ck("never quite dark", value() == 12);
        std::filesystem::remove_all(root);
    }
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
