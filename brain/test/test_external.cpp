/// @file test_external.cpp
/// @brief The EXTERNAL insert through the mixer, with a cable (a delay and a gain) for the effect.
#include "MIXER/ChannelMixer.hpp"
#include "MIXER/Effects.hpp"
#include "MIXER/ExternalDevices.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}

namespace {

constexpr unsigned n = 128, inputs = 8;

/// @brief The mixer with outputs wired to inputs: out 3/4, @p late frames later, on in 5/6.
struct Desk {
    ChannelMixer mixer;
    std::size_t late = 0;
    float gain = 1.0f, hiss = 0.0f;
    bool plugged = true;
    std::vector<float> wireL, wireR;       // all that was sent
    std::vector<float> heardL, heardR;     // the track as it left its inserts
    long at = 0;
    unsigned seed = 1;

    explicit Desk(std::size_t lateFrames) : late(lateFrames)
    {
        mixer.setSampleRate(48000);
        mixer.setMix(track, 1, 1);
        std::vector<float> silence(n * inputs, 0.0f);
        mixer.pushInput(silence.data(), nullptr, n, inputs);   // the capture is a block ahead of the playback
    }
    static constexpr int track = 3, slot = ChannelMixer::trackSlot(3, 0);
    external::Loop* loop() { return mixer.externalLoop(slot); }
    float noise() { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f; }
    static float tone(long i) { return 0.4f * std::sin(static_cast<float>(i % 48000) * 0.05f); }

    void run(int blocks, bool play = true)
    {
        std::vector<float> l(n), r(n), out(n * 2), in(n * inputs);
        for (int b = 0; b < blocks; ++b) {
            mixer.beginBlock(n);
            for (unsigned i = 0; i < n; ++i) l[i] = play ? tone(at + i) : 0.0f, r[i] = -0.5f * l[i];
            std::fill(out.begin(), out.end(), 0.0f);
            mixer.addTrack(track, l.data(), r.data(), n, out.data(), 2);
            mixer.endBlock(out.data(), n, 2);
            heardL.insert(heardL.end(), l.begin(), l.end());
            heardR.insert(heardR.end(), r.begin(), r.end());
            const float* d = mixer.directOut();
            for (unsigned i = 0; i < n; ++i) {
                wireL.push_back(d ? d[i * ChannelMixer::maxOutputs + 2] : 0.0f);
                wireR.push_back(d ? d[i * ChannelMixer::maxOutputs + 3] : 0.0f);
            }
            std::fill(in.begin(), in.end(), 0.0f);
            for (unsigned i = 0; i < n; ++i) {
                const long from = at + i - static_cast<long>(late);
                in[i * inputs + 4] = (plugged && from >= 0 ? gain * wireL[static_cast<std::size_t>(from)] : 0.0f) + hiss * noise();
                in[i * inputs + 5] = (plugged && from >= 0 ? gain * wireR[static_cast<std::size_t>(from)] : 0.0f) + hiss * noise();
            }
            mixer.pushInput(in.data(), nullptr, n, inputs);
            at += n;
        }
    }
    void patch(float mixValue, float ms = 0.0f)
    {
        mixer.setInsertType(slot, fx::external);
        loop()->set(external::sendTo, 10);     // OUT 3/4
        loop()->set(external::backFrom, 19);   // IN 5/6
        loop()->set(external::mix, mixValue);
        loop()->set(external::latency, ms);
    }
    /// @brief How far the last @p frames heard are from the tone @p ago frames earlier, times @p by.
    float apart(unsigned frames, long ago, float by) const
    {
        float worst = 0.0f;
        for (long i = at - frames; i < at; ++i) {
            worst = std::max(worst, std::fabs(heardL[static_cast<std::size_t>(i)] - by * tone(i - ago)));
            worst = std::max(worst, std::fabs(heardR[static_cast<std::size_t>(i)] + 0.5f * by * tone(i - ago)));
        }
        return worst;
    }
    int measure()
    {
        loop()->measure();
        for (int i = 0; i < 1000 && loop()->measuring(); ++i) run(1, false);
        return loop()->measured();
    }
};

}  // namespace

int main()
{
    using namespace external;
    ck("the sends are the mixer's outputs", static_cast<int>(info(sendTo).max) == ChannelMixer::outCodes - 1 && std::string(ChannelMixer::outName(10)) == "OUT 3/4");
    ck("the returns by name", std::string(backName(0)) == "OFF" && std::string(backName(1)) == "IN 1" && std::string(backName(19)) == "IN 5/6" &&
                                  std::string(backName(25)) == "MXR 1" && std::string(backName(backCodes - 1)) == "MXR 15/16");
    ck("and by channel", backChannels(19).left == 4 && backChannels(19).right == 5 && backChannels(3).left == 2 && backChannels(3).right == 2 &&
                             backChannels(backCodes - 1).left == 30 && backChannels(backCodes - 1).right == 31 && backChannels(0).left == -1);
    ck("EXTERNAL is no cell", !fx::isCell(fx::external) && std::string(fx::typeInfo(fx::external).name) == "EXTERNAL");

    // the round trip: the wire's delay and the block the capture is ahead
    constexpr long trip = 300 + n;
    {
        Desk d(300);
        d.mixer.setInsertType(Desk::slot, fx::external);
        d.run(20);
        ck("put in and not patched: the track passes, nothing is sent", d.apart(n, 0, 1.0f) < 1e-6f && *std::max_element(d.wireL.begin(), d.wireL.end()) == 0.0f);
        d.patch(1.0f);
        d.run(40);
        ck("MIX 100 %: what came back, a round trip late, in stereo", d.apart(n * 4, trip, 1.0f) < 1e-5f);
        d.loop()->set(sendGain, -6.0206f), d.loop()->set(backGain, 12.0f);
        d.run(40);
        ck("SEND and RETURN levels", d.apart(n * 4, trip, 0.5f * 3.98107f) < 1e-4f);
        d.loop()->set(sendGain, 0.0f), d.loop()->set(backGain, 0.0f);

        const int found = d.measure();
        std::printf("      measured %d, the trip is %ld\n", found, trip);
        ck("MEASURE finds the round trip to the sample", found == trip);
        d.loop()->set(latency, static_cast<float>(found) / 48.0f);
        d.loop()->set(mix, 0.5f);
        d.run(80);
        ck("then dry and wet are in step: half of each is the whole", d.apart(n * 4, trip, 1.0f) < 1e-4f);
        d.loop()->set(mix, 0.0f);
        d.run(40);
        ck("MIX 0: the dry, as late", d.apart(n * 4, trip, 1.0f) < 1e-5f);
        d.loop()->set(on, 0.0f);
        d.run(40);
        ck("off: the track as it was, and nothing sent", d.apart(n * 4, 0, 1.0f) < 1e-6f && std::fabs(d.wireL.back()) < 1e-6f);
        d.loop()->set(on, 1.0f), d.loop()->set(mix, 1.0f);
        d.run(20);
        d.run(1, false);
        const std::size_t tail = d.heardL.size() - n;
        float after = 0.0f;
        for (std::size_t i = tail; i < d.heardL.size(); ++i) after = std::max(after, std::fabs(d.heardL[i]));
        ck("the track has stopped: what still comes back is heard", after > 0.1f && !d.mixer.restsWhenSilent(Desk::track));
        ck("its meters", d.loop()->takePeak(false) > 0.3f && d.loop()->takePeak(true) > 0.3f && d.loop()->takePeak(true) == 0.0f);
        d.mixer.setInsertType(Desk::slot, fx::none);
        d.run(5);
        ck("taken out: the track passes", d.loop() == nullptr && d.apart(n, 0, 1.0f) < 1e-6f);
    }
    {
        Desk d(3000);
        d.patch(1.0f);
        d.hiss = 0.01f, d.gain = 0.3f;
        const int found = d.measure();
        ck("a hissing, quieter effect is still measured", std::abs(found - static_cast<int>(3000 + n)) <= 2);
        d.plugged = false, d.hiss = 0.0f;
        ck("nothing plugged in: says so", d.measure() == noReturn);
        d.hiss = 0.9f;
        ck("noise louder than the click: says so", d.measure() == tooNoisy);
    }
    // how many there are
    {
        ChannelMixer m;
        m.setSampleRate(48000);
        int held = 0;
        for (int t = 0; t < ChannelMixer::externalLoops + 2; ++t) {
            m.setInsertType(ChannelMixer::trackSlot(t, 1), fx::external);
            held += m.externalLoop(ChannelMixer::trackSlot(t, 1)) != nullptr;
        }
        ck("as many as there are loops, and the next one gets none", held == ChannelMixer::externalLoops);
        std::vector<float> l(n, 0.25f), r(n, 0.25f), out(n * 2, 0.0f);
        m.beginBlock(n);
        m.setMix(ChannelMixer::externalLoops, 1, 1);
        m.addTrack(ChannelMixer::externalLoops, l.data(), r.data(), n, out.data(), 2);
        ck("that one's track passes", std::fabs(out[n] - 0.25f) < 0.2f && out[n] > 0.0f);
        m.setInsertType(ChannelMixer::trackSlot(0, 1), fx::none);
        m.setInsertType(ChannelMixer::trackSlot(ChannelMixer::externalLoops, 1), fx::external);
        ck("one let go is free for another", m.externalLoop(ChannelMixer::trackSlot(ChannelMixer::externalLoops, 1)) != nullptr);
        m.setInsertType(ChannelMixer::inputSlot(0), fx::external);
        ck("not on the input's own inserts, which run before there are outputs", m.externalLoop(ChannelMixer::inputSlot(0)) == nullptr);
    }
    // back through the twonk mixer's channels, and silence when they are gone
    {
        ChannelMixer m;
        m.setSampleRate(48000);
        const int slot = ChannelMixer::trackSlot(0, 0);
        m.setInsertType(slot, fx::external);
        m.externalLoop(slot)->set(sendTo, static_cast<float>(ChannelMixer::mxrPairCode));
        m.externalLoop(slot)->set(backFrom, 26);   // MXR 2
        std::vector<float> l(n), r(n), out(n * 2), ch(n, 0.3f);
        const auto block = [&](bool linked) {
            std::fill(l.begin(), l.end(), 0.1f), std::fill(r.begin(), r.end(), 0.1f);
            m.beginBlock(n);
            m.addTrack(0, l.data(), r.data(), n, out.data(), 2);
            if (linked) m.keepLinkInput(1, ch.data(), n);
        };
        m.setMix(0, 1, 1);
        for (int i = 0; i < 4; ++i) block(true);
        ck("a twonk mixer channel comes back, sent to another", std::fabs(l[5] - 0.3f) < 1e-5f && m.mxrOut() && std::fabs(m.mxrOut()[5 * ChannelMixer::mxrOutputs] - 0.1f) < 1e-5f);
        block(false), block(false);
        ck("the mixer unplugged: silence, not the last block over again", l[5] == 0.0f);
    }
    // the devices by name
    {
        const std::string file = "external-devices.test";
        std::remove(file.c_str());
        ExternalDevices::Values v{};
        for (int f = 0; f < fieldCount; ++f) v[static_cast<std::size_t>(f)] = info(f).def;
        v[sendTo] = 10, v[backFrom] = 19, v[sendGain] = -3.5f, v[mix] = 0.75f, v[latency] = 23.4375f, v[early] = 0;
        ExternalDevices lib;
        lib.load(file);
        ck("no file: no devices", lib.list().empty());
        const int ring = lib.save("  MoogerFooger RingMod ", v);
        v[sendTo] = 11;
        const int echo = lib.save("Echo", v);
        ck("two kept, A to Z, the name tidied", ring > 0 && echo > 0 && ring != echo && lib.list().size() == 2 && lib.list()[1].name == "MoogerFooger RingMod");
        ck("no name: not kept", lib.save("   ", v) == 0 && lib.list().size() == 2);
        ExternalDevices again;
        again.load(file);
        const ExternalDevices::Device* d = again.find(ring);
        ck("read back as they were", d && d->name == "MoogerFooger RingMod" && d->values[sendTo] == 10 && d->values[early] == 0 && again.list().size() == 2);
        ExternalDevices::Values was = v;
        was[sendTo] = 10;
        ck("and the same as the slot it came from, ON or not", d && ExternalDevices::same(*d, was) && (was[on] = 0, ExternalDevices::same(*d, was)));
        was[mix] = 0.5f;
        ck("a knob turned: changed", d && !ExternalDevices::same(*d, was));
        ck("saved again under its name, in any case: the same device", again.save("moogerfooger ringmod", was) == ring && again.list().size() == 2 && again.find(ring)->values[mix] == 0.5f);
        ck("renamed: the same number, so a session finds it", again.rename(ring, "Ring") && again.find(ring)->name == "Ring" && !again.rename(ring, "ECHO"));
        again.remove(ring);
        ExternalDevices later;
        later.load(file);
        ck("deleted: gone, and its number is not given again", !later.find(ring) && later.save("Phaser", v) > std::max(ring, echo));
        std::ofstream(file) << "device x\nmix 9\ndevice 4 Bad\nmix 99\nlatency nan\nwhat 1\ndevice 4 Twice\ndevice 5\n";
        later.load(file);
        ck("a damaged file: what can be read, in range", later.list().size() == 1 && later.list()[0].name == "Bad" && later.list()[0].values[mix] == 1.0f && later.list()[0].values[latency] == 0.0f);
        std::remove(file.c_str());
    }
    std::printf(fails ? "\n%d FAILED\n" : "\ntest_external: all passed\n", fails);
    return fails ? 1 : 0;
}
