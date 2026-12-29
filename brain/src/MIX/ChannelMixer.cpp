#include "ChannelMixer.hpp"

#include "AUDIO/Effects.hpp"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

/// @file ChannelMixer.cpp
/// @brief Inserts, faders, sends and buses on the audio thread.

namespace {

/// @brief A gain set from any thread and ramped across a block on the audio thread.
struct Gain {
    std::atomic<float> target;
    float current;
    explicit Gain(float value = 1.0f) : target(value), current(value) {}

    /// @brief Start a ramp to the target. @return the per-sample step.
    float begin(unsigned int frames)
    {
        return (target.load(std::memory_order_relaxed) - current) / static_cast<float>(std::max(1u, frames));
    }
    void end() { current = target.load(std::memory_order_relaxed); }
};

constexpr std::size_t scratchFrames = 8192;

}  // namespace

struct ChannelMixer::Impl {
    std::array<fx::Slot, slotCount> slots;
    /// @brief How long a bus or a group whose inserts begin at slot @p first has to be silent, in and out, before it is
    ///        skipped: 2 s, but 45 with a DELAY, which may say nothing for 40 and then repeat.
    unsigned int restAfter(int first) const
    {
        for (int i = 0; i < insertCount; ++i)
            if (slots[static_cast<std::size_t>(first + i)].currentType() == fx::delay) return 45u * 96000u;
        return 96000u;
    }

    /// @brief Input frames on their way from the capture thread to the playback thread.
    struct InputRing {
        static constexpr std::size_t capacity = 1 << 14;  ///< Frames (every input channel each); a power of two.
        static constexpr std::size_t width = maxInputChannels + 2;   ///< every channel, then the first two before the input's effects
        std::vector<float> data = std::vector<float>(capacity * width);
        std::atomic<std::size_t> written{0}, read{0};
    } ring;
    std::vector<float> inLeft = std::vector<float>(scratchFrames), inRight = std::vector<float>(scratchFrames);
    std::vector<float> inDryLeft = std::vector<float>(scratchFrames), inDryRight = std::vector<float>(scratchFrames);   ///< ... before its effects
    std::array<std::vector<float>, maxInputChannels> inChannels;   ///< this block's input, channel by channel
    std::atomic<int> inputChannels{0};                           ///< what the device gives

    /// @brief A track's input modulation.
    struct Mod {
        struct Event { unsigned int frame; bool on; int mode; float depth; unsigned int id; };
        std::array<Event, 16> events{};
        std::size_t eventCount = 0;
        int mode = 0;            ///< Running mode, 0 = none.
        float target = 0.0f;     ///< Depth it is heading for.
        float depth = 0.0f;      ///< Current depth, ramped so switching does not click.
        unsigned int id = 0;     ///< Id of the running start.
    };
    std::array<Mod, trackCount> mods{};
    float modRamp = 0.02f;       ///< Per-sample approach of the depth (about 1 ms).
    std::array<Gain, trackCount> left, right;
    std::array<Gain, trackCount> trim;   ///< IN TRIM and phase
    std::array<std::array<Gain, busCount>, trackCount> sends;
    std::array<std::array<std::atomic<bool>, busCount>, trackCount> sendPre{};   ///< PRE: before the fader
    std::array<std::atomic<int>, trackCount> trackGroup;   ///< the group a track is summed into, -1 none
    std::array<std::vector<float>, groupTracks> groupLeft, groupRight;
    std::array<bool, groupTracks> groupFed{};   ///< something was summed into the group this block
    std::array<unsigned int, groupTracks> groupQuiet{};  ///< Frames since anything was summed into it.
    std::array<unsigned int, groupTracks> groupSilent{}; ///< Frames since its inserts last left anything above -120 dB.
    std::array<LevelMeter, trackCount> meters;
    std::array<Gain, busCount> busGain;
    Gain inputGainLeft{0.0f}, inputGainRight{0.0f};   ///< out of the mix until its fader is raised
    std::array<Gain, busCount> inputSends;
    Gain masterGain{1.0f};
    std::array<LevelMeter, busCount> busMeters;
    std::array<std::vector<float>, busCount> busLeft, busRight;
    std::array<bool, busCount> busFed{};          ///< Something was sent to the bus this block.
    std::array<unsigned int, busCount> busQuiet{};///< Frames since anything was sent to it.
    std::atomic<std::uint32_t> lastRun{0};        ///< What endBlock ran last (lastRun()).
    std::array<unsigned int, busCount> busSilent{};///< Frames since it last put out anything above -120 dB.
    std::vector<float> masterLeft = std::vector<float>(scratchFrames), masterRight = std::vector<float>(scratchFrames);
    std::vector<float> inputLeft = std::vector<float>(scratchFrames), inputRight = std::vector<float>(scratchFrames);

    unsigned int blockFrames = 0;
    // the looper's source, when it is a strip: its signal before the fader, this block
    std::atomic<int> capture{-1};
    std::vector<float> captureL = std::vector<float>(scratchFrames, 0.0f), captureR = std::vector<float>(scratchFrames, 0.0f);
    std::vector<float> captureDryL = std::vector<float>(scratchFrames, 0.0f), captureDryR = std::vector<float>(scratchFrames, 0.0f);   ///< ... before its inserts
    // the direct outputs: where each track and bus goes (0: the master), and this block's
    std::array<std::atomic<int>, trackCount> trackOut{};
    std::array<std::atomic<int>, busCount> busOut{};
    std::vector<float> direct = std::vector<float>(scratchFrames * maxOutputs, 0.0f);
    bool directUsed = false, directClear = true;
    std::vector<float> mxr = std::vector<float>(scratchFrames * mxrOutputs, 0.0f);   ///< the twonk mixer's
    bool mxrUsed = false;
    unsigned int mxrFrames = 0;   ///< how much of it the last use filled
    void toDirect(int code, const float* l, const float* r, unsigned int n)
    {
        if (code <= 0 || code >= outCodes) return;
        n = std::min(n, blockFrames);
        if (code >= mxrCode) {
            mxrUsed = true;
            mxrFrames = std::max(mxrFrames, n);
            if (code < mxrPairCode) {   // one channel
                const std::size_t ch = static_cast<std::size_t>(code - mxrCode);
                for (unsigned int i = 0; i < n; ++i) mxr[i * mxrOutputs + ch] += 0.5f * (l[i] + r[i]);
            } else {                    // a pair
                const std::size_t ch = static_cast<std::size_t>((code - mxrPairCode) * 2);
                for (unsigned int i = 0; i < n; ++i) {
                    mxr[i * mxrOutputs + ch] += l[i];
                    mxr[i * mxrOutputs + ch + 1] += r[i];
                }
            }
            return;
        }
        directUsed = true;
        if (code <= maxOutputs) {   // one output, the two sides summed
            const std::size_t ch = static_cast<std::size_t>(code - 1);
            for (unsigned int i = 0; i < n; ++i) direct[i * maxOutputs + ch] += 0.5f * (l[i] + r[i]);
        } else {                    // a pair
            const std::size_t ch = static_cast<std::size_t>((code - maxOutputs - 1) * 2);
            for (unsigned int i = 0; i < n; ++i) {
                direct[i * maxOutputs + ch] += l[i];
                direct[i * maxOutputs + ch + 1] += r[i];
            }
        }
    }
    // the EXTERNAL inserts: the loops, which slot has which, what goes out, and the twonk mixer's
    // channels as they came last (they are pulled after the tracks have run)
    std::array<external::Loop, externalLoops> loops;
    std::array<std::atomic<int>, externalLoops> loopSlot;
    std::vector<float> loopLeft = std::vector<float>(scratchFrames), loopRight = std::vector<float>(scratchFrames);
    std::array<std::vector<float>, mxrTracks> linkIn;
    bool linkSeen = false, linkFresh = false;
    void runLoop(int slot, float* left, float* right, unsigned int frames)
    {
        for (std::size_t k = 0; k < loops.size(); ++k) {
            if (loopSlot[k].load(std::memory_order_acquire) != slot) continue;
            external::Loop& loop = loops[k];
            const unsigned int n = std::min(frames, blockFrames);
            const auto input = [&](int channel) -> const float* {
                if (channel < 0) return nullptr;
                if (channel < inputTracks) return inChannels[static_cast<std::size_t>(channel)].data();
                return linkFresh ? linkIn[static_cast<std::size_t>(channel - inputTracks)].data() : nullptr;
            };
            const external::Channels back = external::backChannels(static_cast<int>(std::lround(loop.get(external::backFrom))));
            loop.process(left, right, n, input(back.left), input(back.right), loopLeft.data(), loopRight.data());
            toDirect(static_cast<int>(std::lround(loop.get(external::sendTo))), loopLeft.data(), loopRight.data(), n);
            return;
        }
    }
    // the sidechains: each track's signal, kept while something reads it
    std::array<std::vector<float>, trackCount> tap;
    std::array<bool, trackCount> tapWanted{};
    std::array<std::uint64_t, trackCount> tapBlock{};
    std::uint64_t block = 0;
    std::vector<float> silence = std::vector<float>(scratchFrames, 0.0f);
    // the strip the effects page shows, metered before and after its inserts
    std::atomic<int> watch{-1};
    LevelMeter watchPre, watchPost;
    bool watchSeen = false;   ///< the watched track or bus was metered this block

    Impl()
    {
        for (std::array<Gain, busCount>& s : sends)
            for (Gain& g : s)
                g.target.store(0.0f), g.current = 0.0f;
        for (Gain& g : inputSends)
            g.target.store(0.0f), g.current = 0.0f;
        for (auto& c : inChannels)
            c.assign(scratchFrames, 0.0f);
        for (int b = 0; b < busCount; ++b) {
            busLeft[static_cast<std::size_t>(b)].assign(scratchFrames, 0.0f);
            busRight[static_cast<std::size_t>(b)].assign(scratchFrames, 0.0f);
        }
        for (std::atomic<int>& g : trackGroup) g.store(-1);
        for (std::atomic<int>& s : loopSlot) s.store(-1);
        for (auto& c : linkIn) c.assign(scratchFrames, 0.0f);
        for (int g = 0; g < groupTracks; ++g) {
            groupLeft[static_cast<std::size_t>(g)].assign(scratchFrames, 0.0f);
            groupRight[static_cast<std::size_t>(g)].assign(scratchFrames, 0.0f);
        }
    }
};

ChannelMixer::ChannelMixer() : impl(std::make_unique<Impl>())
{
    for (auto& t : impl->tap) t.assign(scratchFrames, 0.0f);
    for (int s = 0; s < slotCount; ++s) {
        impl->slots[static_cast<std::size_t>(s)].setIndex(s);
        impl->slots[static_cast<std::size_t>(s)].setStrip(s >= stripBase);   // the strips' EQ and COMP run here, not as cells
    }
    // not the input's inserts: they run on the capture thread, before there are outputs to send to
    fx::setHardware([](void* self, int slot, float* left, float* right, unsigned int frames) { static_cast<Impl*>(self)->runLoop(slot, left, right, frames); }, impl.get());
    fx::setSidechain([](void* self, int track) { return static_cast<ChannelMixer*>(self)->sidechain(track); }, this);
}

const float* ChannelMixer::sidechain(int track)
{
    if (track < 0 || track >= trackCount) return impl->silence.data();
    const std::size_t t = static_cast<std::size_t>(track);
    impl->tapWanted[t] = true;
    // this block's, or the last one's if it has not run yet; older is silence (it rests)
    return impl->tapBlock[t] + 1 >= impl->block ? impl->tap[t].data() : impl->silence.data();
}

std::string ChannelMixer::trackName(int track)
{
    if (const synths::Id s = synthOf(track); s.kind >= 0) return synths::name(s.kind, s.index);
    if (const int m = machineOf(track); m >= 0) return std::string(drm::list[m].tag) + " " + drm::list[m].outs[track - machineTrack(m, 0)].name;
    if (const int o = rackOutOf(track); o >= 0) return std::string(e99::name) + " OUT " + std::to_string(o + 1);
    const std::string owner = mixerTrackOwner(track);
    const std::size_t dot = owner.find('.');
    const std::string kind = owner.substr(0, dot), n = dot == std::string::npos ? "" : owner.substr(dot + 1);
    if (kind == "track") return "TRK " + std::to_string(std::atoi(n.c_str()) + 1);
    if (kind == "tb303") return "303-" + n;
    if (kind == "loop") return "LOOP " + n;
    if (kind == "chip") return "CHIP " + n;
    if (kind == "in") return "IN " + n;
    if (kind == "mxr") return "MXR " + n;
    if (kind == "mc202") return "MC-202";
    if (kind == "partials") return "PARTIALS";
    if (kind == "slicer") return "SLICER";
    if (kind == "game") return "GAME";
    if (kind == "group") return "GROUP " + n;
    if (kind == "drone") return n == "1" ? std::string("DRONE") : std::string("SWARM");   // the grain drone, then the Swarmatron
    return owner;
}

ChannelMixer::~ChannelMixer() = default;

void ChannelMixer::setSampleRate(unsigned int rate)
{
    for (external::Loop& loop : impl->loops)
        if (rate > 0) loop.setRate(static_cast<float>(rate));
    if (rate == 0)
        return;
    for (fx::Slot& slot : impl->slots)
        slot.setSampleRate(static_cast<float>(rate));
    for (LevelMeter& meter : impl->meters)
        meter.setSampleRate(rate);
    for (LevelMeter& meter : impl->busMeters)
        meter.setSampleRate(rate);
    impl->modRamp = 1.0f - std::exp(-1.0f / (0.001f * static_cast<float>(rate)));
}

void ChannelMixer::setTrim(int track, float gain)
{
    if (track >= 0 && track < trackCount)
        impl->trim[static_cast<std::size_t>(track)].target.store(gain, std::memory_order_relaxed);
}

void ChannelMixer::setMix(int track, float gainLeft, float gainRight)
{
    if (track < 0 || track >= trackCount)
        return;
    impl->left[static_cast<std::size_t>(track)].target.store(gainLeft, std::memory_order_relaxed);
    impl->right[static_cast<std::size_t>(track)].target.store(gainRight, std::memory_order_relaxed);
}

LevelMeter::Reading ChannelMixer::level(int track) const
{
    return track >= 0 && track < trackCount ? impl->meters[static_cast<std::size_t>(track)].read() : LevelMeter::Reading{};
}

void ChannelMixer::setSend(int track, int bus, float gain)
{
    if (track >= 0 && track < trackCount && bus >= 0 && bus < busCount)
        impl->sends[static_cast<std::size_t>(track)][static_cast<std::size_t>(bus)].target.store(gain, std::memory_order_relaxed);
}

void ChannelMixer::setSendPre(int track, int bus, bool pre)
{
    if (track >= 0 && track < trackCount && bus >= 0 && bus < busCount)
        impl->sendPre[static_cast<std::size_t>(track)][static_cast<std::size_t>(bus)].store(pre, std::memory_order_relaxed);
}

void ChannelMixer::setTrackGroup(int track, int group)
{
    if (track < 0 || track >= trackCount || isGroupTrack(track)) return;
    impl->trackGroup[static_cast<std::size_t>(track)].store(group >= 0 && group < groupTracks ? group : -1, std::memory_order_relaxed);
}

void ChannelMixer::setBusLevel(int bus, float gain)
{
    if (bus >= 0 && bus < busCount)
        impl->busGain[static_cast<std::size_t>(bus)].target.store(gain, std::memory_order_relaxed);
}

LevelMeter::Reading ChannelMixer::busLevel(int bus) const
{
    return bus >= 0 && bus < busCount ? impl->busMeters[static_cast<std::size_t>(bus)].read() : LevelMeter::Reading{};
}

void ChannelMixer::setInputMix(float gainLeft, float gainRight)
{
    impl->inputGainLeft.target.store(gainLeft, std::memory_order_relaxed);
    impl->inputGainRight.target.store(gainRight, std::memory_order_relaxed);
}

void ChannelMixer::setInputSend(int bus, float gain)
{
    if (bus >= 0 && bus < busCount)
        impl->inputSends[static_cast<std::size_t>(bus)].target.store(gain, std::memory_order_relaxed);
}

void ChannelMixer::setMasterLevel(float gain)
{
    impl->masterGain.target.store(gain, std::memory_order_relaxed);
}

void ChannelMixer::addInput(float* output, unsigned int frames, unsigned int channels)
{
    const unsigned int n = std::min(frames, impl->blockFrames);
    const auto silent = [](const Gain& g) {
        return g.current == 0.0f && g.target.load(std::memory_order_relaxed) == 0.0f;
    };
    bool anything = !silent(impl->inputGainLeft) || !silent(impl->inputGainRight);
    for (const Gain& g : impl->inputSends)
        anything = anything || !silent(g);
    if (!anything) {   // the usual case: the input is only metered
        return;
    }
    const float* inL = impl->inLeft.data();
    const float* inR = impl->inRight.data();

    // the fader and pan, ramped across the block so moving them does not click
    Gain& gl = impl->inputGainLeft;
    Gain& gr = impl->inputGainRight;
    const float stepL = gl.begin(n), stepR = gr.begin(n);
    float l = gl.current, r = gr.current;
    for (unsigned int i = 0; i < n; ++i) {
        l += stepL;
        r += stepR;
        float* out = output + static_cast<std::size_t>(i) * channels;
        out[0] += inL[i] * l;
        if (channels > 1)
            out[1] += inR[i] * r;
    }
    gl.end();
    gr.end();

    // the sends take the input as it comes, before its fader, so a bus can carry it alone
    for (int b = 0; b < busCount; ++b) {
        Gain& send = impl->inputSends[static_cast<std::size_t>(b)];
        if (silent(send))
            continue;
        const float step = send.begin(n);
        float g = send.current;
        float* busL = impl->busLeft[static_cast<std::size_t>(b)].data();
        float* busR = impl->busRight[static_cast<std::size_t>(b)].data();
        for (unsigned int i = 0; i < n; ++i) {
            g += step;
            busL[i] += inL[i] * g;
            busR[i] += inR[i] * g;
        }
        send.end();
        impl->busFed[static_cast<std::size_t>(b)] = true;
    }
}

void ChannelMixer::setInsertType(int slot, int type)
{
    if (slot < 0 || slot >= slotCount) return;
    if (type != fx::external) {
        impl->slots[static_cast<std::size_t>(slot)].setType(type);
        for (std::atomic<int>& s : impl->loopSlot)
            if (s.load() == slot) s.store(-1, std::memory_order_release);
        return;
    }
    const bool input = slot >= inputSlot(0) && slot < inputSlot(0) + insertCount;
    if (!input && !externalLoop(slot))
        for (std::size_t k = 0; k < impl->loops.size(); ++k)
            if (impl->loopSlot[k].load() < 0) {
                for (int f = 0; f < external::fieldCount; ++f) impl->loops[k].set(f, external::info(f).def);
                impl->loops[k].clear();
                impl->loopSlot[k].store(slot, std::memory_order_release);
                break;
            }
    impl->slots[static_cast<std::size_t>(slot)].setType(type);
}

external::Loop* ChannelMixer::externalLoop(int slot)
{
    for (std::size_t k = 0; k < impl->loops.size(); ++k)
        if (slot >= 0 && impl->loopSlot[k].load(std::memory_order_acquire) == slot) return &impl->loops[k];
    return nullptr;
}

void ChannelMixer::keepLinkInput(int channel, const float* data, unsigned int frames)
{
    if (channel < 0 || channel >= mxrTracks) return;
    std::copy_n(data, std::min<std::size_t>(frames, scratchFrames), impl->linkIn[static_cast<std::size_t>(channel)].begin());
    impl->linkSeen = true;
}

void ChannelMixer::setInsertParam(int slot, int param, float value)
{
    if (slot >= 0 && slot < slotCount)
        impl->slots[static_cast<std::size_t>(slot)].setParam(param, value);
}

void ChannelMixer::setSlotMod(int slot, int param, float depth, const float* source)
{
    if (slot >= 0 && slot < slotCount)
        impl->slots[static_cast<std::size_t>(slot)].setMod(param, depth, source);
}

void ChannelMixer::beginBlock(unsigned int frames)
{
    impl->blockFrames = std::min<unsigned int>(frames, scratchFrames);
    ++impl->block;
    impl->watchSeen = false;
    impl->linkFresh = impl->linkSeen;
    impl->linkSeen = false;

    // this block's share of the input: little latency, and never an unbounded lag between the
    // two devices' clocks (the excess is dropped, a shortage is filled with silence)
    Impl::InputRing& ring = impl->ring;
    const std::size_t written = ring.written.load(std::memory_order_acquire);
    std::size_t read = ring.read.load(std::memory_order_relaxed);
    const std::size_t n = impl->blockFrames;
    const std::size_t maxLag = n + 1024;
    if (written - read > maxLag)
        read = written - n - 256;
    const int channels = std::max(1, impl->inputChannels.load(std::memory_order_relaxed));
    for (std::size_t i = 0; i < n; ++i) {
        if (read != written) {
            const std::size_t at = (read & (Impl::InputRing::capacity - 1)) * Impl::InputRing::width;
            for (int c = 0; c < maxInputChannels; ++c) impl->inChannels[static_cast<std::size_t>(c)][i] = ring.data[at + static_cast<std::size_t>(c)];
            impl->inDryLeft[i] = ring.data[at + maxInputChannels];
            impl->inDryRight[i] = ring.data[at + maxInputChannels + 1];
            ++read;
        } else {
            for (int c = 0; c < maxInputChannels; ++c) impl->inChannels[static_cast<std::size_t>(c)][i] = 0.0f;
            impl->inDryLeft[i] = impl->inDryRight[i] = 0.0f;
        }
        // the first two, as the steps' modulation, the looper and the 303s' FILTER IN take it
        impl->inLeft[i] = impl->inChannels[0][i];
        impl->inRight[i] = impl->inChannels[channels > 1 ? 1 : 0][i];
    }
    ring.read.store(read, std::memory_order_release);
    if (impl->capture.load(std::memory_order_relaxed) >= 0) {   // the looper's strip: silence until it plays
        std::fill_n(impl->captureL.begin(), impl->blockFrames, 0.0f);
        std::fill_n(impl->captureR.begin(), impl->blockFrames, 0.0f);
        std::fill_n(impl->captureDryL.begin(), impl->blockFrames, 0.0f);
        std::fill_n(impl->captureDryR.begin(), impl->blockFrames, 0.0f);
    }
    if (impl->directUsed || impl->directClear) {   // last block's direct outputs away
        std::fill_n(impl->direct.begin(), static_cast<std::size_t>(scratchFrames) * maxOutputs, 0.0f);
        impl->directUsed = false;
        impl->directClear = false;
    }
    if (impl->mxrUsed) {
        std::fill_n(impl->mxr.begin(), static_cast<std::size_t>(impl->mxrFrames) * mxrOutputs, 0.0f);
        impl->mxrUsed = false;
        impl->mxrFrames = 0;
    }
    for (int b = 0; b < busCount; ++b) {
        std::fill_n(impl->busLeft[static_cast<std::size_t>(b)].begin(), impl->blockFrames, 0.0f);
        std::fill_n(impl->busRight[static_cast<std::size_t>(b)].begin(), impl->blockFrames, 0.0f);
    }
}

const float* ChannelMixer::inputLeft() const { return impl->inLeft.data(); }
const float* ChannelMixer::inputRight() const { return impl->inRight.data(); }
const float* ChannelMixer::inputDryLeft() const { return impl->inDryLeft.data(); }
const float* ChannelMixer::inputDryRight() const { return impl->inDryRight.data(); }
const float* ChannelMixer::inputChannel(int channel) const
{
    return impl->inChannels[static_cast<std::size_t>(std::clamp(channel, 0, maxInputChannels - 1))].data();
}
int ChannelMixer::inputChannels() const { return impl->inputChannels.load(std::memory_order_relaxed); }

bool ChannelMixer::restsWhenSilent(int track) const
{
    if (track < 0 || track >= trackCount)
        return false;
    const std::size_t t = static_cast<std::size_t>(track);
    const Impl::Mod& mod = impl->mods[t];
    if (mod.eventCount != 0 || mod.depth != 0.0f)
        return false;
    for (int i = 0; i < insertCount; ++i)
        if (impl->slots[static_cast<std::size_t>(trackSlot(track, i))].currentType() != fx::none)
            return false;
    for (int stage = 0; stage < 2; ++stage)
        if (impl->slots[static_cast<std::size_t>(stripSlot(trackStripOwner(track), stage))].currentType() != fx::none)
            return false;
    const LevelMeter::Reading reading = impl->meters[t].read();
    return reading.peak[0] < 1e-6f && reading.peak[1] < 1e-6f && reading.rms[0] < 1e-6f && reading.rms[1] < 1e-6f;
}

void ChannelMixer::addTrack(int track, float* left, float* right, unsigned int frames, float* output, unsigned int channels)
{
    if (track < 0 || track >= trackCount)
        return;
    const std::size_t t = static_cast<std::size_t>(track);

    // a silent track with no effect running and a meter already at rest has nothing to add: skip
    // it (a drum synth voice between hits, an empty sampler slot)
    Impl::Mod& mod = impl->mods[t];
    if (restsWhenSilent(track)) {
        bool silent = true;
        for (unsigned int i = 0; i < frames && silent; ++i)
            silent = left[i] == 0.0f && right[i] == 0.0f;
        if (silent)
            return;
    }

    // IN TRIM and phase, ramped like the fader; left alone at unity, which is most tracks
    {
        Gain& g = impl->trim[t];
        if (g.current != 1.0f || g.target.load(std::memory_order_relaxed) != 1.0f) {
            const float step = g.begin(frames);
            float v = g.current;
            for (unsigned int i = 0; i < frames; ++i) {
                v += step;
                left[i] *= v;
                right[i] *= v;
            }
            g.end();
        }
    }

    // the step's input modulation, before the inserts
    if (mod.eventCount > 0 || mod.mode != 0 || mod.depth > 0.0f) {
        std::size_t next = 0;
        const unsigned int n = std::min(frames, impl->blockFrames);
        for (unsigned int i = 0; i < n; ++i) {
            while (next < mod.eventCount && mod.events[next].frame <= i) {
                const Impl::Mod::Event& e = mod.events[next++];
                if (e.on) {
                    mod.mode = e.mode;
                    mod.target = e.depth;
                    mod.id = e.id;
                } else if (e.id == mod.id) {
                    mod.target = 0.0f;  // the mode stays until the depth has faded out
                }
            }
            mod.depth += (mod.target - mod.depth) * impl->modRamp;
            if (mod.target == 0.0f && mod.depth < 1e-4f) {
                mod.depth = 0.0f;
                mod.mode = 0;
            }
            if (mod.mode == 0)
                continue;
            const float in = mod.mode == 1 || mod.mode == 3 ? impl->inLeft[i] : impl->inRight[i];
            const float factor = mod.mode <= 2 ? in : 0.5f + 0.5f * in;  // ring: times the input; AM: input lifted to 0..1
            const float gain = 1.0f + mod.depth * (factor - 1.0f);
            left[i] *= gain;
            right[i] *= gain;
        }
        mod.eventCount = 0;
    }

    const bool watched = impl->watch.load(std::memory_order_relaxed) == track;
    if (impl->capture.load(std::memory_order_relaxed) == track) {   // the looper's source, before its inserts too
        const unsigned int n = std::min(frames, impl->blockFrames);
        std::copy_n(left, n, impl->captureDryL.begin());
        std::copy_n(right, n, impl->captureDryR.begin());
    }
    if (watched)
        impl->watchPre.process(left, right, frames, 1);
    for (int i = 0; i < insertCount; ++i)
        impl->slots[static_cast<std::size_t>(trackSlot(track, i))].process(left, right, frames);
    if (watched) {
        impl->watchPost.process(left, right, frames, 1);
        impl->watchSeen = true;
    }
    // its channel strip: EQ, then compressor - each nothing at all while switched off
    for (int stage = 0; stage < 2; ++stage)
        impl->slots[static_cast<std::size_t>(stripSlot(trackStripOwner(track), stage))].process(left, right, frames);
    if (impl->capture.load(std::memory_order_relaxed) == track) {   // the looper's source: before the fader too
        const unsigned int n = std::min(frames, impl->blockFrames);
        std::copy_n(left, n, impl->captureL.begin());
        std::copy_n(right, n, impl->captureR.begin());
    }
    if (impl->tapWanted[t]) {   // a sidechain: kept before the fader, so a track faded down still modulates
        const unsigned int n = std::min(frames, impl->blockFrames);
        float* tap = impl->tap[t].data();
        for (unsigned int i = 0; i < n; ++i) tap[i] = 0.5f * (left[i] + right[i]);
        impl->tapBlock[t] = impl->block;
    }

    // the sends: PRE ones before the fader, POST ones after it
    const unsigned int busFrames = std::min(frames, impl->blockFrames);
    const auto sendTo = [&](bool pre) {
        for (int b = 0; b < busCount; ++b) {
            if (impl->sendPre[t][static_cast<std::size_t>(b)].load(std::memory_order_relaxed) != pre) continue;
            Gain& send = impl->sends[t][static_cast<std::size_t>(b)];
            if (send.current == 0.0f && send.target.load(std::memory_order_relaxed) == 0.0f)
                continue;
            impl->busFed[static_cast<std::size_t>(b)] = true;
            const float step = send.begin(busFrames);
            float g = send.current;
            float* bl = impl->busLeft[static_cast<std::size_t>(b)].data();
            float* br = impl->busRight[static_cast<std::size_t>(b)].data();
            for (unsigned int i = 0; i < busFrames; ++i) {
                g += step;
                bl[i] += left[i] * g;
                br[i] += right[i] * g;
            }
            send.end();
        }
    };
    sendTo(true);

    // the fader, ramped across the block so a moving fader does not click
    Gain& gl = impl->left[t];
    Gain& gr = impl->right[t];
    const float stepLeft = gl.begin(frames);
    const float stepRight = gr.begin(frames);
    float l = gl.current, r = gr.current;
    for (unsigned int i = 0; i < frames; ++i) {
        l += stepLeft;
        r += stepRight;
        left[i] *= l;
        right[i] *= r;
    }
    gl.end();
    gr.end();
    impl->meters[t].process(left, right, frames, 1);
    sendTo(false);

    // in a group: summed into it, which goes on to the output in its place
    if (const int group = impl->trackGroup[t].load(std::memory_order_relaxed); group >= 0) {
        const std::size_t g = static_cast<std::size_t>(group);
        float* gl2 = impl->groupLeft[g].data();
        float* gr2 = impl->groupRight[g].data();
        for (unsigned int i = 0; i < busFrames; ++i) {
            gl2[i] += left[i];
            gr2[i] += right[i];
        }
        impl->groupFed[g] = true;
        return;
    }

    if (const int code = impl->trackOut[t].load(std::memory_order_relaxed); code > 0) {   // straight to an output
        impl->toDirect(code, left, right, frames);
        return;
    }
    for (unsigned int i = 0; i < frames; ++i) {
        float* out = output + static_cast<std::size_t>(i) * channels;
        out[0] += left[i];
        if (channels > 1)
            out[1] += right[i];
    }
}

void ChannelMixer::setTrackOut(int track, int code)
{
    if (track >= 0 && track < trackCount) impl->trackOut[static_cast<std::size_t>(track)].store(std::clamp(code, 0, outCodes - 1));
}

void ChannelMixer::setBusOut(int bus, int code)
{
    if (bus >= 0 && bus < busCount) impl->busOut[static_cast<std::size_t>(bus)].store(std::clamp(code, 0, outCodes - 1));
}

void ChannelMixer::setCapture(int target) { impl->capture.store(target, std::memory_order_relaxed); }
void ChannelMixer::setWatch(int target) { impl->watch.store(target, std::memory_order_relaxed); }
LevelMeter::Reading ChannelMixer::watchLevel(bool post) const { return post ? impl->watchPost.read() : impl->watchPre.read(); }
const float* ChannelMixer::captureLeft() const { return impl->captureL.data(); }
const float* ChannelMixer::captureDryLeft() const { return impl->captureDryL.data(); }
const float* ChannelMixer::captureDryRight() const { return impl->captureDryR.data(); }
const float* ChannelMixer::captureRight() const { return impl->captureR.data(); }

const float* ChannelMixer::directOut() const { return impl->directUsed ? impl->direct.data() : nullptr; }

const float* ChannelMixer::mxrOut() const { return impl->mxrUsed ? impl->mxr.data() : nullptr; }

const char* ChannelMixer::outName(int code)
{
    static const char* names[outCodes] = {"MASTER", "OUT 1", "OUT 2", "OUT 3", "OUT 4", "OUT 5", "OUT 6", "OUT 7", "OUT 8",
                                          "OUT 1/2", "OUT 3/4", "OUT 5/6", "OUT 7/8",
                                          "MXR 1", "MXR 2", "MXR 3", "MXR 4", "MXR 5", "MXR 6", "MXR 7", "MXR 8",
                                          "MXR 9", "MXR 10", "MXR 11", "MXR 12", "MXR 13", "MXR 14", "MXR 15", "MXR 16",
                                          "MXR 1/2", "MXR 3/4", "MXR 5/6", "MXR 7/8", "MXR 9/10", "MXR 11/12", "MXR 13/14", "MXR 15/16"};
    return names[std::clamp(code, 0, outCodes - 1)];
}

void ChannelMixer::endBlock(float* output, unsigned int frames, unsigned int channels)
{
    const unsigned int n = std::min(frames, impl->blockFrames);
    std::uint32_t ran = 0;
    // the groups first: each a track of its own over what its tracks summed into it (before the
    // buses, which its sends feed)
    for (int g = 0; g < groupTracks; ++g) {
        const std::size_t gi = static_cast<std::size_t>(g);
        // nothing summed into it for two seconds and only silence out of its inserts for as long:
        // skipped, as a bus is (an insert in another process, a cell, would be waited on each block)
        const unsigned int rest = impl->restAfter(trackSlot(groupTrack(g), 0));
        impl->groupQuiet[gi] = impl->groupFed[gi] ? 0u : std::min(impl->groupQuiet[gi] + n, 1u << 30);
        if (!impl->groupFed[gi] && (restsWhenSilent(groupTrack(g)) || (impl->groupQuiet[gi] > rest && impl->groupSilent[gi] > rest))) continue;
        ran |= 1u << (8 + g);
        addTrack(groupTrack(g), impl->groupLeft[gi].data(), impl->groupRight[gi].data(), n, output, channels);
        {
            float peak = 0.0f;
            for (unsigned int i = 0; i < n; ++i) peak = std::max(peak, std::max(std::fabs(impl->groupLeft[gi][i]), std::fabs(impl->groupRight[gi][i])));
            impl->groupSilent[gi] = peak >= 1e-6f ? 0u : std::min(impl->groupSilent[gi] + n, 1u << 30);
        }
        std::fill_n(impl->groupLeft[gi].begin(), n, 0.0f);   // what its inserts left in it too
        std::fill_n(impl->groupRight[gi].begin(), n, 0.0f);
        impl->groupFed[gi] = false;
    }
    for (int b = 0; b < busCount; ++b) {
        // a bus nothing was sent to for two seconds, that has put out only silence for as long, is
        // skipped: a reverb's or a delay's tail has died away, while an insert sounding on its own
        // (the ladder self-oscillating, a hiss) is never silent, so it keeps its bus running
        const std::size_t bi = static_cast<std::size_t>(b);
        impl->busQuiet[bi] = impl->busFed[bi] ? 0u : std::min(impl->busQuiet[bi] + n, 1u << 30);
        impl->busFed[bi] = false;
        if (const unsigned int rest = impl->restAfter(busSlot(b, 0)); impl->busQuiet[bi] > rest && impl->busSilent[bi] > rest) continue;
        ran |= 1u << b;
        float* left = impl->busLeft[static_cast<std::size_t>(b)].data();
        float* right = impl->busRight[static_cast<std::size_t>(b)].data();
        const bool watched = impl->watch.load(std::memory_order_relaxed) == trackCount + b;
        if (impl->capture.load(std::memory_order_relaxed) == trackCount + b) {   // the looper's source, before its inserts too
            std::copy_n(left, n, impl->captureDryL.begin());
            std::copy_n(right, n, impl->captureDryR.begin());
        }
        if (watched)
            impl->watchPre.process(left, right, n, 1);
        for (int i = 0; i < insertCount; ++i)
            impl->slots[static_cast<std::size_t>(busSlot(b, i))].process(left, right, n);
        if (watched) {
            impl->watchPost.process(left, right, n, 1);
            impl->watchSeen = true;
        }
        for (int stage = 0; stage < 2; ++stage)  // the bus's EQ, then its compressor
            impl->slots[static_cast<std::size_t>(stripSlot(b, stage))].process(left, right, n);
        if (impl->capture.load(std::memory_order_relaxed) == trackCount + b) {   // the looper's source
            std::copy_n(left, n, impl->captureL.begin());
            std::copy_n(right, n, impl->captureR.begin());
        }
        Gain& gain = impl->busGain[static_cast<std::size_t>(b)];
        const float step = gain.begin(n);
        float g = gain.current;
        for (unsigned int i = 0; i < n; ++i) {
            g += step;
            left[i] *= g;
            right[i] *= g;
        }
        gain.end();
        impl->busMeters[static_cast<std::size_t>(b)].process(left, right, n, 1);
        {
            float peak = 0.0f;
            for (unsigned int i = 0; i < n; ++i) peak = std::max(peak, std::max(std::fabs(left[i]), std::fabs(right[i])));
            impl->busSilent[bi] = peak >= 1e-6f ? 0u : std::min(impl->busSilent[bi] + n, 1u << 30);
        }
        if (const int code = impl->busOut[static_cast<std::size_t>(b)].load(std::memory_order_relaxed); code > 0) {
            impl->toDirect(code, left, right, n);
            continue;
        }
        for (unsigned int i = 0; i < n; ++i) {
            float* out = output + static_cast<std::size_t>(i) * channels;
            out[0] += left[i];
            if (channels > 1)
                out[1] += right[i];
        }
    }
    impl->lastRun.store(ran, std::memory_order_relaxed);
    // a watched track or bus that played nothing this block: its meters fall as the strip's do
    const int w = impl->watch.load(std::memory_order_relaxed);
    if (w >= 0 && w < trackCount + busCount && !impl->watchSeen) {
        impl->watchPre.process(impl->silence.data(), impl->silence.data(), n, 1);
        impl->watchPost.process(impl->silence.data(), impl->silence.data(), n, 1);
    }
}

std::uint32_t ChannelMixer::lastRun() const
{
    return impl->lastRun.load(std::memory_order_relaxed);
}

int ChannelMixer::stripType(int slot)
{
    return (slot - stripBase) % 2 == 0 ? fx::eq : fx::comp;
}

float ChannelMixer::reduction(int slot) const
{
    return slot >= 0 && slot < slotCount ? impl->slots[static_cast<std::size_t>(slot)].reduction() : 0.0f;
}

namespace {

/// @brief Run the slots @p ids over an interleaved block, through stereo scratch.
/// @param pre,post  When not null, metered before the slots and after the first @p split of them.
/// @param slots  Every effect slot of the mixer.
/// @param ids    The slots to run, in order.
/// @param in     Interleaved input, @p channels per frame.
/// @param out    Interleaved output, @p channels per frame (may be @p in).
/// @param frames The block's length (at most the scratch's).
/// @param channels Channels per frame; the first two are processed.
/// @param left,right Stereo scratch, @p frames long.
/// @param split  How many of @p ids run before @p post is metered.
template <std::size_t N>
void processInterleaved(std::array<fx::Slot, ChannelMixer::slotCount>& slots, const std::array<int, N>& ids, const float* in, float* out,
                        unsigned int frames, unsigned int channels, float* left, float* right, LevelMeter* pre = nullptr,
                        LevelMeter* post = nullptr, std::size_t split = N)
{
    for (unsigned int i = 0; i < frames; ++i) {
        left[i] = in[static_cast<std::size_t>(i) * channels];
        right[i] = channels > 1 ? in[static_cast<std::size_t>(i) * channels + 1] : left[i];
    }
    if (pre)
        pre->process(left, right, frames, 1);
    for (std::size_t k = 0; k < N; ++k) {
        if (k == split && post)
            post->process(left, right, frames, 1);
        slots[static_cast<std::size_t>(ids[k])].process(left, right, frames);
    }
    if (split >= N && post)
        post->process(left, right, frames, 1);
    for (unsigned int i = 0; i < frames; ++i) {
        float* o = out + static_cast<std::size_t>(i) * channels;
        o[0] = left[i];
        if (channels > 1)
            o[1] = right[i];
    }
}

/// @brief Whether any of the slots @p ids holds an effect.
template <std::size_t N>
bool anyEffect(const std::array<fx::Slot, ChannelMixer::slotCount>& slots, const std::array<int, N>& ids)
{
    for (int id : ids)
        if (slots[static_cast<std::size_t>(id)].currentType() != fx::none)
            return true;
    return false;
}

}  // namespace

void ChannelMixer::processMaster(float* output, unsigned int frames, unsigned int channels)
{
    // inserts, then the master's EQ and compressor
    static const std::array<int, insertCount + 2> ids = [] {
        std::array<int, insertCount + 2> list{};
        for (int i = 0; i < insertCount; ++i)
            list[static_cast<std::size_t>(i)] = masterSlot(i);
        list[insertCount] = stripSlot(busCount, 0);
        list[insertCount + 1] = stripSlot(busCount, 1);
        return list;
    }();
    const bool watched = impl->watch.load(std::memory_order_relaxed) == trackCount + busCount;
    if (anyEffect(impl->slots, ids)) {
        for (unsigned int done = 0; done < frames;) {
            const unsigned int n = std::min<unsigned int>(frames - done, scratchFrames);
            float* block = output + static_cast<std::size_t>(done) * channels;
            processInterleaved(impl->slots, ids, block, block, n, channels, impl->masterLeft.data(), impl->masterRight.data(),
                               watched ? &impl->watchPre : nullptr, watched ? &impl->watchPost : nullptr, insertCount);
            done += n;
        }
    } else if (watched) {
        impl->watchPre.process(output, channels > 1 ? output + 1 : output, frames, channels);
        impl->watchPost.process(output, channels > 1 ? output + 1 : output, frames, channels);
    }

    // the master fader, last, so the mix meters read what leaves the box
    Gain& gain = impl->masterGain;
    if (gain.current == 1.0f && gain.target.load(std::memory_order_relaxed) == 1.0f)
        return;
    const float step = gain.begin(frames);
    float g = gain.current;
    const std::size_t samples = static_cast<std::size_t>(frames) * channels;
    for (std::size_t i = 0; i < samples; i += channels) {
        g += step;
        for (unsigned int c = 0; c < channels; ++c)
            output[i + c] *= g;
    }
    gain.end();
}

bool ChannelMixer::processInput(const float* input, float* output, unsigned int frames, unsigned int channels)
{
    static const std::array<int, insertCount> ids = [] {
        std::array<int, insertCount> list{};
        for (int i = 0; i < insertCount; ++i)
            list[static_cast<std::size_t>(i)] = inputSlot(i);
        return list;
    }();
    const bool watched = impl->watch.load(std::memory_order_relaxed) == trackCount + busCount + 1;
    if (!anyEffect(impl->slots, ids)) {
        if (watched) {
            impl->watchPre.process(input, channels > 1 ? input + 1 : input, frames, channels);
            impl->watchPost.process(input, channels > 1 ? input + 1 : input, frames, channels);
        }
        return false;
    }
    // the channels past the first two go through as they are
    std::copy(input, input + static_cast<std::size_t>(frames) * channels, output);
    for (unsigned int done = 0; done < frames;) {
        const unsigned int n = std::min<unsigned int>(frames - done, scratchFrames);
        const std::size_t offset = static_cast<std::size_t>(done) * channels;
        processInterleaved(impl->slots, ids, input + offset, output + offset, n, channels, impl->inputLeft.data(), impl->inputRight.data(),
                           watched ? &impl->watchPre : nullptr, watched ? &impl->watchPost : nullptr);
        done += n;
    }
    return true;
}

void ChannelMixer::pushInput(const float* input, const float* dry, unsigned int frames, unsigned int channels)
{
    Impl::InputRing& ring = impl->ring;
    impl->inputChannels.store(static_cast<int>(std::min<unsigned int>(channels, maxInputChannels)), std::memory_order_relaxed);
    std::size_t written = ring.written.load(std::memory_order_relaxed);
    const std::size_t read = ring.read.load(std::memory_order_acquire);
    const unsigned int carried = std::min<unsigned int>(channels, maxInputChannels);
    for (unsigned int i = 0; i < frames; ++i) {
        if (written - read >= Impl::InputRing::capacity)
            break;  // the playback side is not reading: drop rather than overwrite what it may be reading
        const std::size_t at = (written & (Impl::InputRing::capacity - 1)) * Impl::InputRing::width;
        const float* frame = input + static_cast<std::size_t>(i) * channels;
        for (unsigned int c = 0; c < maxInputChannels; ++c) ring.data[at + c] = c < carried ? frame[c] : 0.0f;
        const float* raw = (dry ? dry : input) + static_cast<std::size_t>(i) * channels;   // the first two, before the input's effects
        ring.data[at + maxInputChannels] = raw[0];
        ring.data[at + maxInputChannels + 1] = raw[channels > 1 ? 1 : 0];
        ++written;
    }
    ring.written.store(written, std::memory_order_release);
}

void ChannelMixer::inputMod(int track, bool on, int mode, float depth, unsigned int id, unsigned int frame)
{
    if (track < 0 || track >= trackCount)
        return;
    Impl::Mod& mod = impl->mods[static_cast<std::size_t>(track)];
    if (mod.eventCount < mod.events.size())
        mod.events[mod.eventCount++] = Impl::Mod::Event{frame, on, mode, std::clamp(depth, 0.0f, 1.0f), id};
}
