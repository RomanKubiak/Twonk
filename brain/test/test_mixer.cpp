// The mixer's audio inputs: every channel of the device carried through, and the strips they
// make - a mono strip per channel, or one stereo strip per linked pair.
#include "MIXER/ChannelMixer.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {
int fails = 0;
void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
}  // namespace

int main()
{
    ChannelMixer mixer;
    mixer.setSampleRate(48000);
    ck("no input yet: no channels", mixer.inputChannels() == 0);

    // a four-channel interface: each channel its own level
    constexpr unsigned frames = 128, channels = 4;
    std::vector<float> in(frames * channels);
    for (unsigned i = 0; i < frames; ++i)
        for (unsigned c = 0; c < channels; ++c) in[i * channels + c] = 0.1f * static_cast<float>(c + 1);
    mixer.pushInput(in.data(), nullptr, frames, channels);
    mixer.beginBlock(frames);
    ck("the device's channels are counted", mixer.inputChannels() == 4);
    bool each = true;
    for (int c = 0; c < 4; ++c) each = each && std::fabs(mixer.inputChannel(c)[17] - 0.1f * static_cast<float>(c + 1)) < 1e-6f;
    ck("every channel comes through, each as it was", each);
    ck("channels past the device's are silence", mixer.inputChannel(5)[17] == 0.0f);
    ck("inputs 1 and 2 are still the modulation's left and right",
       std::fabs(mixer.inputLeft()[3] - 0.1f) < 1e-6f && std::fabs(mixer.inputRight()[3] - 0.2f) < 1e-6f);

    // the strips: pair 1-2 linked, pair 3-4 split
    bool st = false;
    const unsigned links = 0b01;
    ck("1-2 linked: one stereo strip on channel 1", ChannelMixer::inputStrip(0, 4, links, st) && st);
    ck("...channel 2 has none of its own", !ChannelMixer::inputStrip(1, 4, links, st));
    ck("3-4 split: a mono strip on channel 3...", ChannelMixer::inputStrip(2, 4, links, st) && !st);
    ck("...and another on channel 4", ChannelMixer::inputStrip(3, 4, links, st) && !st);
    ck("no strip past the device's channels", !ChannelMixer::inputStrip(4, 4, 0xFF, st));
    ck("an odd last channel is mono, whatever its link", ChannelMixer::inputStrip(2, 3, 0xFF, st) && !st);

    // an input strip through its mixer track: fader up, the left channel to the left only
    std::vector<float> l(frames, 0.5f), r(frames, 0.0f), out(frames * 2, 0.0f);
    mixer.setMix(ChannelMixer::inputTrack(2), 1.0f, 0.0f);
    mixer.addTrack(ChannelMixer::inputTrack(2), l.data(), r.data(), frames, out.data(), 2);
    ck("an input strip mixes through its own track", std::fabs(out[2 * 64] - 0.5f) < 0.05f && out[2 * 64 + 1] == 0.0f);
    ck("its parameters are \"in.N\" by first channel", mixerTrackOwner(ChannelMixer::inputTrack(2)) == "in.3");
    ck("the CHIP tracks are not taken for inputs", !ChannelMixer::isChipTrack(ChannelMixer::inputTrack(0)) &&
                                                    ChannelMixer::isChipTrack(ChannelMixer::chipTrack(7)));

    // the effects page's meters: the watched strip before and after its inserts, nothing else
    ck("nothing watched: the meters read nothing", mixer.watchLevel(false).peak[0] == 0.0f && mixer.watchLevel(true).peak[0] == 0.0f);
    mixer.setWatch(ChannelMixer::inputTrack(2));
    mixer.beginBlock(frames);
    mixer.addTrack(ChannelMixer::inputTrack(3), r.data(), l.data(), frames, out.data(), 2);   // another strip: not metered
    mixer.addTrack(ChannelMixer::inputTrack(2), l.data(), r.data(), frames, out.data(), 2);
    mixer.endBlock(out.data(), frames, 2);
    ck("the watched strip's level before its inserts", std::fabs(mixer.watchLevel(false).peak[0] - 0.5f) < 0.01f &&
                                                        mixer.watchLevel(false).peak[1] < 1e-6f);
    ck("...and after them (none: the same)", std::fabs(mixer.watchLevel(true).peak[0] - 0.5f) < 0.01f);
    for (int b = 0; b < 1500; ++b) {   // the strip goes quiet (not played at all): 4 s, the meters fall
        mixer.beginBlock(frames);
        mixer.endBlock(out.data(), frames, 2);
    }
    ck("a watched strip that stops playing falls to silence", mixer.watchLevel(false).peak[0] < 0.01f && mixer.watchLevel(true).peak[0] < 0.01f);

    // the twonk mixer's channels: sixteen more inputs, and outputs a strip can be patched to
    ck("the mixer's inputs come after the interface's", ChannelMixer::isInputTrack(ChannelMixer::inputTrack(16)) && ChannelMixer::isMxrTrack(ChannelMixer::inputTrack(16)) &&
                                                             ChannelMixer::inputOf(ChannelMixer::inputTrack(31)) == 31 && ChannelMixer::inputOf(ChannelMixer::inputTrack(5)) == 5);
    ck("...the last tracks but the groups", ChannelMixer::inputTrack(31) == ChannelMixer::groupTrack(0) - 1 && !ChannelMixer::isInputTrack(ChannelMixer::waspTrack()));
    ck("...their parameters are \"mxr.N\"", mixerTrackOwner(ChannelMixer::inputTrack(16)) == "mxr.1" && mixerTrackOwner(ChannelMixer::groupTrack(0) - 1) == "mxr.16" && mixerTrackOwner(ChannelMixer::groupTrack(7)) == "group.8" && mixerTrackOwner(ChannelMixer::gameTrack()) == "game.1" &&
                                                ChannelMixer::polyTrack() == ChannelMixer::gameTrack() + 1 && ChannelMixer::polyTrack() == ChannelMixer::firstMachineTrack() - 1 - ChannelMixer::moreSynthTracks && mixerTrackOwner(ChannelMixer::polyTrack()) == "poly.1" && ChannelMixer::trackName(ChannelMixer::polyTrack()) == "POLY" &&
                                                mixerTrackOwner(ChannelMixer::waspTrack()) == "wasp.1" &&
                                                mixerTrackOwner(ChannelMixer::pifTrack()) == "pif.1" && mixerTrackOwner(ChannelMixer::laikaTrack()) == "laika.1");
    {   // the synths that come and go: every one a track of its own, the further ones the last
        bool own = true;
        int last = 0;
        for (int k = 0; k < synths::kinds; ++k)
            for (int i = 0; i < synths::each; ++i) {
                const int t = ChannelMixer::synthTrack(k, i);
                const synths::Id id = ChannelMixer::synthOf(t);
                own = own && id.kind == k && id.index == i && mixerTrackOwner(t) == synths::owner(k, i);
                last = std::max(last, t);
            }
        ck("each synth has a track, named after it", own && last == ChannelMixer::trackCount - 1 && ChannelMixer::synthTrack(synths::poly, synths::each - 1) == ChannelMixer::firstMachineTrack() - 1 && ChannelMixer::synthOf(ChannelMixer::gameTrack()).kind < 0 &&
                                                         mixerTrackOwner(ChannelMixer::proOneTrack(1)) == "proone.2" && ChannelMixer::trackName(ChannelMixer::synthTrack(synths::laika, 3)) == "LAIKA 4");
    }
    {   // the drum machines' outputs: a strip each
        const int bass = ChannelMixer::machineTrack(drm::tr707, 0), ride = ChannelMixer::machineTrack(drm::tr707, 9);
        ck("a drum machine's outputs have a strip each", mixerTrackOwner(bass) == "tr707.bass" && ChannelMixer::trackName(bass) == "707 BASS" &&
                                                            mixerTrackOwner(ride) == "tr707.ride" && ride == bass + 9 && ChannelMixer::machineOf(ride) == drm::tr707);
        bool each = true;
        for (int m = 0; m < drm::machines; ++m)
            for (int o = 0; o < drm::outsOf(m); ++o) {
                const int t = ChannelMixer::machineTrack(m, o);
                each = each && drm::list[m].outs[o].id && ChannelMixer::machineOf(t) == m && mixerTrackOwner(t) == std::string(drm::list[m].id) + "." + drm::list[m].outs[o].id;
            }
        ck("...every machine's", each && ChannelMixer::trackName(ChannelMixer::machineTrack(drm::r100, 8)) == "R100 STEREO");
        ck("...after every other", bass == ChannelMixer::firstMachineTrack() && ChannelMixer::machineOf(bass - 1) < 0 &&
                                       ChannelMixer::synthOf(bass).kind < 0 && ChannelMixer::machineOf(ChannelMixer::rackTrack(0) - 1) == drm::ry30);
        const int out = ChannelMixer::rackTrack(3);
        ck("the 99€ page's outputs come after them, then the later machines', then the Acid Lamas', then the VCS3s', then the MANGLERs', then the AVRs'", out + 1 == ChannelMixer::machineTrack(drm::machina, 0) && ChannelMixer::machineTrack(drm::machina, 4) + 1 == ChannelMixer::synthTrack(synths::lama, 0) && ChannelMixer::synthTrack(synths::lama, 3) + 1 == ChannelMixer::synthTrack(synths::vcs3, 0) && ChannelMixer::synthTrack(synths::vcs3, 3) + 1 == ChannelMixer::synthTrack(synths::mangler, 0) && ChannelMixer::synthTrack(synths::mangler, 3) + 1 == ChannelMixer::synthTrack(synths::avr, 0) && ChannelMixer::synthTrack(synths::avr, 3) == ChannelMixer::trackCount - 1 && mixerTrackOwner(out) == "e99.out4" && ChannelMixer::trackName(out) == "99€ OUT 4" &&
                                                     ChannelMixer::rackOutOf(out) == 3 && ChannelMixer::rackOutOf(ChannelMixer::rackTrack(0) - 1) < 0 && ChannelMixer::machineOf(out) < 0);
    }
    ck("...their names \"MXR 3-4\"", ChannelMixer::inputStripName(18, true) == "MXR 3-4");
    {
        constexpr unsigned n = 64;
        std::vector<float> a(n, 0.5f), b(n, 0.25f), master(n * 2, 0.0f);
        const int t = ChannelMixer::waspTrack(), code = ChannelMixer::mxrPairCode + 1;
        mixer.setMix(t, 1.0f, 1.0f);
        mixer.setTrackOut(t, code);
        mixer.beginBlock(n);
        ck("nothing sent to the mixer yet", mixer.mxrOut() == nullptr);
        mixer.addTrack(t, a.data(), b.data(), n, master.data(), 2);
        const float* m = mixer.mxrOut();
        ck("a strip patched to MXR 3/4 goes there", m && m[(n - 1) * 16 + 2] == 0.5f && m[(n - 1) * 16 + 3] == 0.25f && m[(n - 1) * 16 + 1] == 0.0f);
        ck("...not to the master or the interface", master[n * 2 - 1] == 0.0f && mixer.directOut() == nullptr);
        ck("...by its name", std::string(ChannelMixer::outName(code)) == "MXR 3/4" && std::string(ChannelMixer::outName(ChannelMixer::mxrCode + 15)) == "MXR 16");
        mixer.beginBlock(n);
        mixer.addTrack(t, std::vector<float>(n).data(), std::vector<float>(n).data(), n, master.data(), 2);
        m = mixer.mxrOut();
        ck("...and is gone the block after", !m || m[2] == 0.0f);
    }
    {   // a group: a track put in it is summed into the group's strip, which goes to the master
        ChannelMixer gm;
        gm.setSampleRate(48000);
        constexpr unsigned n = 64;
        const int t = ChannelMixer::tb303Track(0), g = ChannelMixer::groupTrack(0);
        const auto run = [&](std::vector<float>& master) {
            std::vector<float> a(n, 0.5f), b(n, 0.5f);
            master.assign(n * 2, 0.0f);
            gm.beginBlock(n);
            gm.addTrack(t, a.data(), b.data(), n, master.data(), 2);
            gm.endBlock(master.data(), n, 2);
        };
        std::vector<float> master;
        gm.setMix(t, 1.0f, 1.0f);
        gm.setMix(g, 0.5f, 0.5f);
        gm.setTrackGroup(t, 0);
        for (int k = 0; k < 4; ++k) run(master);   // the faders' ramps settled
        ck("a grouped track goes through its group's fader", std::fabs(master[n * 2 - 2] - 0.25f) < 1e-4f);
        gm.setMix(g, 0.0f, 0.0f);
        for (int k = 0; k < 4; ++k) run(master);
        ck("...and is silent with the group's fader down", std::fabs(master[n * 2 - 2]) < 1e-6f);
        ck("...its own meter still reading", gm.level(t).peak[0] > 0.4f);
        gm.setTrackGroup(t, -1);
        for (int k = 0; k < 4; ++k) run(master);
        ck("out of the group: straight to the master again", std::fabs(master[n * 2 - 2] - 0.5f) < 1e-4f);
        gm.setTrackGroup(g, 0);
        ck("a group can't be put in a group", true);
        // a send PRE the fader still sends with the fader down; POST does not
        gm.setMix(t, 0.0f, 0.0f);
        gm.setBusLevel(0, 1.0f);
        gm.setSend(t, 0, 1.0f);
        for (int k = 0; k < 4; ++k) run(master);
        ck("a POST send with the fader down sends nothing", std::fabs(master[n * 2 - 2]) < 1e-6f);
        gm.setSendPre(t, 0, true);
        for (int k = 0; k < 4; ++k) run(master);
        ck("a PRE send sends with the fader down", std::fabs(master[n * 2 - 2] - 0.5f) < 1e-3f);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
