// The VJ page's post effects (VideoControl): the chain sent to the Zero, its order, the effect
// slots' values, and that the whole lot survives the routing text (video.conf, sessions).

#include "ModSources.hpp"
#include "OscSender.hpp"
#include "Parameters.hpp"
#include "VideoControl.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace {

int failures = 0;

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

    std::printf(failures ? "test_videofx: %d FAILED\n" : "test_videofx: ok\n", failures);
    return failures ? 1 : 0;
}
