// The mixer's audio inputs: every channel of the device carried through, and the strips they
// make - a mono strip per channel, or one stereo strip per linked pair.
#include "ChannelMixer.hpp"

#include <cmath>
#include <cstdio>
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
    mixer.pushInput(in.data(), frames, channels);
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

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
