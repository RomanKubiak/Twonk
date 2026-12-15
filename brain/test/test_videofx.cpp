// The VJ page's post effects (VideoControl): the chain sent to the Zero, its order, the effect
// slots' values, and that the whole lot survives the routing text (video.conf, sessions). Also the
// C2's picture and stats coming back over the network (played by a socket here), and its touch
// screen as modulation sources.

#include "ModSources.hpp"
#include "OscSender.hpp"
#include "Parameters.hpp"
#include "VideoControl.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;

// OSC by hand, as zeroapp builds it
void putString(std::vector<std::uint8_t>& out, const std::string& text)
{
    out.insert(out.end(), text.begin(), text.end());
    do out.push_back(0); while (out.size() % 4);
}
void putInt(std::vector<std::uint8_t>& out, std::int32_t v)
{
    for (int k = 3; k >= 0; --k) out.push_back(static_cast<std::uint8_t>(static_cast<std::uint32_t>(v) >> (k * 8)));
}

void check(bool ok, const char* what)
{
    std::printf("%-72s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) ++failures;
}

int fxNamed(const char* id)
{
    for (int f = 0; f < VideoControl::fxCount; ++f)
        if (std::string(VideoControl::fx(f).id) == id) return f;
    return -1;
}

}  // namespace

int main()
{
    Parameters params;
    ModSources sources;
    OscSender osc;
    VideoControl video(params, sources, osc);
    video.registerParameters();
    sources.build(params, 8);

    const int pix = fxNamed("pixelate"), vhs = fxNamed("vhs"), neg = fxNamed("negative"), kal = fxNamed("kaleido");
    check(pix >= 0 && vhs >= 0 && neg >= 0 && kal >= 0, "the catalog has pixelate, vhs, negative and kaleido");
    check(video.fxChain().empty(), "nothing on: an empty chain (the Zero skips its post pass)");

    video.setFxEnabled(neg, true);
    video.setFxEnabled(pix, true);
    video.setFxEnabled(vhs, true);
    video.update();
    check(video.fxChain() == "pixelate vhs negative", "three on: the chain in catalog order");

    video.moveFx(neg, -10);
    check(video.fxChain() == "negative pixelate vhs", "NEGATIVE moved to the top: it applies first");
    video.moveFx(pix, 1);   // one place in the whole list: past KALEIDO, which is off
    check(video.fxChain() == "negative pixelate vhs" && video.fxOrder()[2] == pix, "PIXELATE one down: past KALEIDO (off), the chain the same");
    video.moveFx(pix, 4);
    check(video.fxChain() == "negative vhs pixelate", "PIXELATE four more: past VHS");
    video.setFxEnabled(vhs, false);
    video.update();
    check(video.fxChain() == "negative pixelate", "VHS off: out of the chain, its place kept");

    // an effect's parameter: base mapped onto its range, and modulated like a shader's
    const int size = VideoControl::fxSlot(pix, 0);
    check(video.slotLabel(size) == "SIZE" && video.slotMin(size) == 1.0f && video.slotMax(size) == 64.0f,
          "PIXELATE's SIZE slot: its label and range");
    video.base(size).set(0.5f);
    video.update();
    check(std::fabs(video.outputValue(size) - 32.5f) < 1e-3f, "SIZE at half: 32.5 pixels");
    check(video.routeCount(VideoControl::fxSlot(neg, 1)) == 0 && video.slotLabel(VideoControl::fxSlot(neg, 1)).empty(),
          "NEGATIVE has one parameter: its second slot is unused");
    const int source = sources.count() > 0 ? 0 : -1;
    check(source >= 0 && video.addRoute(size, source) == 0, "a route onto SIZE");
    video.amount(size, 0).set(-0.25f);

    // the routing text carries it all to another VideoControl
    const std::string text = video.routingText();
    Parameters params2;
    ModSources sources2;
    OscSender osc2;
    VideoControl video2(params2, sources2, osc2);
    video2.registerParameters();
    sources2.build(params2, 8);
    video2.setRoutingText(text);
    video2.update();
    check(video2.fxChain() == "negative pixelate", "restored: the same chain, in the same order");
    check(video2.fxOrder() == video.fxOrder(), "restored: the order of the effects that are off too");
    check(std::fabs(video2.base(size).value() - 0.5f) < 1e-4f, "restored: SIZE's base");
    check(video2.routeCount(size) == 1 && video2.routeKey(size, 0) == video.routeKey(size, 0) &&
              std::fabs(video2.amount(size, 0).value() + 0.25f) < 1e-4f,
          "restored: SIZE's route and its amount");

    // text from before the effects existed leaves them alone
    video2.setRoutingText("shader=hex.frag\n");
    check(video2.fxChain() == "negative pixelate", "old routing text without effects: the chain stays");

    // the shader lists: a shader's average frame rate on the Zero after its name, once it has run
    {
        VideoControl::Shader hex{"hex.frag", "HEX", {}, 23.4f};
        VideoControl::Shader fresh{"new.frag", "NEW", {}, 0.0f};
        check(hex.listName() == "23 FPS  HEX" && fresh.listName() == "NEW", "the list names: 23 FPS  HEX, a shader not run yet bare");
    }
    // the C2's picture and stats over the network: a socket here plays the C2
    {
        setenv("TWONK_OSC_LISTEN", "18551", 1);
        Parameters params3;
        ModSources sources3;
        OscSender link;
        link.open("127.0.0.1", 18552);
        VideoControl v3(params3, sources3, link);
        v3.registerParameters();
        sources3.build(params3, 8);
        const int c2 = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in me{}, core{};
        me.sin_family = core.sin_family = AF_INET;
        me.sin_addr.s_addr = core.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        me.sin_port = htons(18552);
        core.sin_port = htons(18551);
        check(c2 >= 0 && bind(c2, reinterpret_cast<sockaddr*>(&me), sizeof me) == 0, "a socket for the C2");
        timeval wait{0, 200000};
        setsockopt(c2, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
        auto sendPacket = [&](const std::vector<std::uint8_t>& p) {
            sendto(c2, p.data(), p.size(), 0, reinterpret_cast<sockaddr*>(&core), sizeof core);
        };

        // the page asks: a /zero/watch for both
        v3.watch(true, true);
        v3.update();
        bool asked = false;
        char got[1500];
        for (int i = 0; i < 20 && !asked; ++i) {
            const ssize_t n = recv(c2, got, sizeof got, 0);
            if (n <= 0) break;
            asked = std::strcmp(got, "/zero/watch") == 0 && std::memcmp(got + 12, ",ii", 3) == 0 &&
                    got[19] == 1 && got[23] == 1;
        }
        check(asked, "the VIDEO page watching: /zero/watch 1 1 to the C2");

        // a 4 x 2 picture in one packet: red, green, blue, white over four greys
        std::vector<std::uint8_t> pv;
        putString(pv, "/zero/pv");
        putString(pv, ",iiiib");
        putInt(pv, 7);
        putInt(pv, 4);
        putInt(pv, 2);
        putInt(pv, 0);
        putInt(pv, 16);
        for (const std::uint16_t v : {0xF800, 0x07E0, 0x001F, 0xFFFF, 0x0000, 0x4208, 0x8410, 0xC618}) {
            pv.push_back(static_cast<std::uint8_t>(v >> 8));
            pv.push_back(static_cast<std::uint8_t>(v));
        }
        sendPacket(pv);
        std::vector<std::uint8_t> lines;
        putString(lines, "/zero/stats");
        putString(lines, ",ssssssss");
        for (int i = 0; i < 8; ++i) putString(lines, "LINE " + std::to_string(i));
        sendPacket(lines);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        v3.update();

        std::vector<std::uint8_t> rgba;
        int w = 0, h = 0;
        std::uint64_t seen = 0;
        const bool fresh = v3.preview(rgba, w, h, seen);
        check(fresh && w == 4 && h == 2 && rgba.size() == 32, "a frame of the C2's picture: 4 x 2");
        check(fresh && rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255, "565 red: 255 0 0");
        check(fresh && rgba[4] == 0 && rgba[5] == 255 && rgba[6] == 0, "565 green: 0 255 0");
        check(fresh && rgba[8] == 0 && rgba[9] == 0 && rgba[10] == 255, "565 blue: 0 0 255");
        check(fresh && rgba[12] == 255 && rgba[13] == 255 && rgba[14] == 255, "565 white: 255 255 255");
        check(fresh && rgba[16] == 0 && rgba[20] == 66 && rgba[24] == 132 && rgba[28] == 198, "the second row: four greys");
        check(!v3.preview(rgba, w, h, seen), "the same frame again: nothing new");
        check(v3.previewLive(), "the picture is live");
        // the cameras on the C2, and picking one
        std::vector<std::uint8_t> cams;
        putString(cams, "/zero/cams");
        putString(cams, ",sssssss");
        for (const char* s : {"auto", "USB Cam", "", "stk1160", "GRABBER", "USB Cam", "MICROSCOPE"}) putString(cams, s);
        sendPacket(cams);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        v3.update();
        check(v3.cameras().size() == 2 && v3.cameras()[1].id == "USB Cam" && v3.cameras()[1].name == "MICROSCOPE" &&
                  v3.cameraRunning() == "USB Cam" && v3.cameraChoice() == "auto", "two cameras on the C2, AUTO running the microscope");
        v3.selectCamera("stk1160");
        bool picked = false;
        for (int i = 0; i < 40 && !picked; ++i) {
            const ssize_t n = recv(c2, got, sizeof got, 0);
            if (n <= 0) break;
            picked = std::strcmp(got, "/zero/camera") == 0 && std::strcmp(got + 20, "stk1160") == 0;
        }
        check(picked && v3.cameraChoice() == "stk1160", "picking the grabber: /zero/camera stk1160 to the C2");
        check(v3.routingText().find("stk1160") == std::string::npos, "the camera is not in the routing text (sessions)");
        const std::vector<std::string> shown = v3.stats();
        check(shown.size() == 8 && shown[0] == "LINE 0" && shown[7] == "LINE 7", "the C2's stats: 8 lines");
        close(c2);
    }

    // the C2's touch screen as modulation sources: X and Y hold where the finger was
    {
        const int x = sources.find("touch.x"), y = sources.find("touch.y"), down = sources.find("touch.down");
        check(x >= 0 && y >= 0 && down >= 0 && sources.at(x).group == "TOUCH", "TOUCH X, Y and DOWN in the TOUCH group");
        check(sources.value(x) == 0.5f && sources.value(down) == 0.0f, "before a touch: the middle, up");
        sources.setTouch(0.25f, 0.75f, true);
        check(sources.value(x) == 0.25f && sources.value(y) == 0.75f && sources.value(down) == 1.0f, "a finger at 0.25, 0.75: down");
        sources.setTouch(0.9f, 0.1f, false);
        check(sources.value(x) == 0.25f && sources.value(y) == 0.75f && sources.value(down) == 0.0f, "lifted: X and Y stay, DOWN 0");
        sources.setTouch(2.0f, -1.0f, true);
        check(sources.value(x) == 1.0f && sources.value(y) == 0.0f, "off the screen: clamped to 0..1");
    }
    std::printf(failures ? "test_videofx: %d FAILED\n" : "test_videofx: ok\n", failures);
    return failures ? 1 : 0;
}
