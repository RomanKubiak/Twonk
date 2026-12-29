#include "MxrControl.hpp"

#include "../../mixer/include/Protocol.hpp"   // the mixer firmware's own (mixer/include)

#include "RtMidi.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

/// @file MxrControl.cpp
/// @brief The mixer's SysEx, both ways.

namespace {
constexpr int targets = 0x60, indices = 32;
constexpr const char* portName = "twonk mixer";
constexpr int holdMs = 400;       ///< after a change here, an echo of an older value is not taken
constexpr int sendsPerFrame = 24; ///< SysEx a frame at most: the port is not flooded

std::int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::size_t at(std::uint8_t target, std::uint8_t index) { return static_cast<std::size_t>(target) * indices + index; }

/// @brief What the mixer starts with, shown until it has said.
int defaultRaw(std::uint8_t target, std::uint8_t index)
{
    const gmix::ParamSpec* s = gmix::spec(target, index);
    if (!s) return 0;
    if (target < gmix::stripCount) return gmix::toRaw(*s, gmix::stripDefault(target, index));
    if (target >= gmix::targetOutput && index == gmix::outSource) return gmix::toRaw(*s, gmix::defaultSource[target - gmix::targetOutput]);
    return gmix::toRaw(*s, s->def);
}

template <typename F> void eachParam(F f)
{
    for (int t = 0; t < targets; ++t)
        for (int i = 0; i < indices; ++i)
            if (gmix::spec(static_cast<std::uint8_t>(t), static_cast<std::uint8_t>(i))) f(static_cast<std::uint8_t>(t), static_cast<std::uint8_t>(i));
}
}  // namespace

struct MxrControl::Impl {
    std::string outName;
    std::int64_t nextLook = 0, nextHello = 0, nextDump = 0, lastShown = -10000;
    int dumps = 0;

    std::array<std::atomic<int>, targets * indices> value{};
    std::array<std::atomic<bool>, targets * indices> seen{};   ///< the mixer has said it since it was connected
    std::array<std::atomic<std::int64_t>, targets * indices> held{};
    std::vector<std::size_t> dirty;                            ///< to send, in the order first touched
    std::array<bool, targets * indices> isDirty{};
    std::array<std::atomic<std::uint8_t>, gmix::stripCount> inPeak{}, reduction{};
    std::array<std::atomic<std::uint8_t>, gmix::outputCount> outPeak{};
    std::atomic<int> sVersion{0}, sBoards{0}, sKHz{0}, sCpu{0}, sPsram{0}, sStored{0};
    std::atomic<int> unanswered{0};   ///< hellos since the mixer last said anything
    bool ready = false, unsaved = false, failed = false;

    // last, so they go first: the input's thread writes what is above
    std::unique_ptr<RtMidiOut> out;
    std::unique_ptr<RtMidiIn> in;

    Impl()
    {
        eachParam([this](std::uint8_t t, std::uint8_t i) { value[at(t, i)].store(defaultRaw(t, i)); });
    }

    bool open() const { return out && out->isPortOpen() && in && in->isPortOpen(); }

    void send(const std::uint8_t* bytes, std::size_t n)
    {
        if (!open()) return;
        try {
            out->sendMessage(bytes, n);
        } catch (const RtMidiError&) {
            shut();
        }
    }
    void command(gmix::proto::Command c)
    {
        std::uint8_t buf[16];
        send(buf, gmix::proto::buildCommand(buf, c));
    }

    void shut()
    {
        try {
            if (out) out->closePort();
            if (in) in->closePort();
        } catch (const RtMidiError&) {
        }
        outName.clear();
        ready = false;
        for (std::size_t k : dirty) isDirty[k] = false;
        dirty.clear();
    }

    /// @brief Open the port when it is there, close it when it has gone. Once a second.
    void look()
    {
        const auto find = [](RtMidi& midi) {
            for (unsigned int i = 0, n = midi.getPortCount(); i < n; ++i)
                {
                    const std::string name = midi.getPortName(i);
                    if (name.rfind(portName, 0) == 0 || name.rfind("groovecan mixer", 0) == 0)   // (or firmware from before the rename)
                        return static_cast<int>(i);
                }
            return -1;
        };
        try {
            if (!out) out = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "twonk mxr");
            if (!in) {
                in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk mxr");
                in->ignoreTypes(false, true, true);   // SysEx is all there is
                in->setCallback([](double, std::vector<unsigned char>* m, void* self) {
                    if (m && !m->empty()) static_cast<Impl*>(self)->take(m->data(), m->size());
                }, this);
            }
            const int o = find(*out);
            if (out->isPortOpen() && (o < 0 || out->getPortName(static_cast<unsigned int>(o)) != outName)) {
                std::printf("mixer: its MIDI port has gone\n");
                shut();
            }
            if (o >= 0 && !open()) {
                const int i = find(*in);
                if (i < 0) return;
                for (auto& s : seen) s.store(false);
                if (!in->isPortOpen()) in->openPort(static_cast<unsigned int>(i), "twonk mxr in");
                if (!out->isPortOpen()) out->openPort(static_cast<unsigned int>(o), "twonk mxr out");
                outName = out->getPortName(static_cast<unsigned int>(o));
                unanswered = 0;
                dumps = 0;
                nextDump = 0;
                std::printf("mixer: MIDI -> %s\n", outName.c_str());
            }
        } catch (const RtMidiError& error) {
            if (!failed) std::fprintf(stderr, "mixer: MIDI: %s\n", error.getMessage().c_str());
            failed = true;
        }
    }

    /// @brief A message from the mixer. The MIDI input's thread.
    void take(const unsigned char* bytes, std::size_t n)
    {
        gmix::proto::Message m;
        if (!gmix::proto::parse(bytes, n, m)) return;
        unanswered.store(0, std::memory_order_relaxed);
        if (m.command == gmix::proto::set) {
            if (!gmix::spec(m.target, m.index)) return;
            const std::size_t k = at(m.target, m.index);
            if (nowMs() >= held[k].load(std::memory_order_relaxed)) value[k].store(m.raw, std::memory_order_relaxed);
            seen[k].store(true, std::memory_order_release);
        } else if (m.command == gmix::proto::meters) {
            if (m.bodyLength < gmix::stripCount * 2 + gmix::outputCount) return;
            for (int i = 0; i < gmix::stripCount; ++i) {
                inPeak[static_cast<std::size_t>(i)].store(m.body[i], std::memory_order_relaxed);
                reduction[static_cast<std::size_t>(i)].store(m.body[gmix::stripCount + gmix::outputCount + i], std::memory_order_relaxed);
            }
            for (int o = 0; o < gmix::outputCount; ++o)
                outPeak[static_cast<std::size_t>(o)].store(m.body[gmix::stripCount + o], std::memory_order_relaxed);
        } else if (gmix::proto::Status s; gmix::proto::readStatus(m, s)) {
            sVersion = s.version;
            sBoards = s.boards;
            sKHz = s.kHz;
            sCpu = s.cpu;
            sPsram = s.psramMb;
            sStored = s.stored;
        }
    }
};

MxrControl::MxrControl() : impl(std::make_unique<Impl>()) {}
MxrControl::~MxrControl() = default;

void MxrControl::poll()
{
    const std::int64_t now = nowMs();
    if (now >= impl->nextLook) {
        impl->nextLook = now + 1000;
        impl->look();
    }
    if (!impl->open()) return;
    if (!impl->ready) {   // every parameter, asked for again while any is missing
        bool all = true;
        eachParam([&](std::uint8_t t, std::uint8_t i) { all = all && impl->seen[at(t, i)].load(std::memory_order_acquire); });
        if (all) {
            impl->ready = true;
            std::printf("mixer: settings read\n");
        } else if (now >= impl->nextDump) {
            impl->nextDump = now + (++impl->dumps < 5 ? 1500 : 10000);
            impl->command(gmix::proto::dump);
        }
    }
    int sent = 0;
    while (!impl->dirty.empty() && sent < sendsPerFrame) {
        const std::size_t k = impl->dirty.front();
        impl->dirty.erase(impl->dirty.begin());
        impl->isDirty[k] = false;
        std::uint8_t buf[16];
        impl->send(buf, gmix::proto::buildSet(buf, static_cast<std::uint8_t>(k / indices), static_cast<std::uint8_t>(k % indices),
                                              impl->value[k].load(std::memory_order_relaxed)));
        ++sent;
    }
    if (now - impl->lastShown < 500 && now >= impl->nextHello) {
        impl->nextHello = now + 1000;
        // silent: its USB has been reset too quickly for the port to be missed, and the
        // connection to it went (the port's name is there again)
        if (impl->unanswered.fetch_add(1, std::memory_order_relaxed) >= 3) {
            std::printf("mixer: no answer over MIDI - connecting again\n");
            impl->shut();
            impl->nextLook = 0;
            return;
        }
        impl->command(gmix::proto::hello);
    }
}

void MxrControl::shown() { impl->lastShown = nowMs(); }

bool MxrControl::connected() const { return impl->open() && impl->ready; }

int MxrControl::raw(std::uint8_t target, std::uint8_t index) const
{
    return target < targets && index < indices ? impl->value[at(target, index)].load(std::memory_order_relaxed) : 0;
}

void MxrControl::setRaw(std::uint8_t target, std::uint8_t index, int raw)
{
    if (!gmix::spec(target, index) || !connected()) return;
    raw = raw < 0 ? 0 : raw > gmix::rawMax ? gmix::rawMax : raw;
    const std::size_t k = at(target, index);
    if (impl->value[k].load(std::memory_order_relaxed) == raw) return;
    impl->held[k].store(nowMs() + holdMs, std::memory_order_relaxed);
    impl->value[k].store(raw, std::memory_order_relaxed);
    impl->unsaved = true;
    if (!impl->isDirty[k]) {
        impl->isDirty[k] = true;
        impl->dirty.push_back(k);
    }
}

float MxrControl::value(std::uint8_t target, std::uint8_t index) const
{
    const gmix::ParamSpec* s = gmix::spec(target, index);
    return s ? gmix::toValue(*s, raw(target, index)) : 0.0f;
}

void MxrControl::set(std::uint8_t target, std::uint8_t index, float value)
{
    if (const gmix::ParamSpec* s = gmix::spec(target, index)) setRaw(target, index, gmix::toRaw(*s, value));
}

float MxrControl::inputDb(int strip) const { return gmix::proto::peakDb(impl->inPeak[static_cast<std::size_t>(strip)].load(std::memory_order_relaxed)); }
float MxrControl::outputDb(int output) const { return gmix::proto::peakDb(impl->outPeak[static_cast<std::size_t>(output)].load(std::memory_order_relaxed)); }
float MxrControl::reductionDb(int strip) const { return static_cast<float>(impl->reduction[static_cast<std::size_t>(strip)].load(std::memory_order_relaxed)) * 0.25f; }

MxrControl::Status MxrControl::status() const
{
    return {impl->sVersion, impl->sBoards, impl->sKHz, impl->sCpu, impl->sPsram, impl->sStored != 0};
}

void MxrControl::store()
{
    if (!connected()) return;
    impl->command(gmix::proto::store);
    impl->unsaved = false;
}

bool MxrControl::unsaved() const { return impl->unsaved; }
