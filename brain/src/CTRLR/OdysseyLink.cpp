#include "OdysseyLink.hpp"

#include "CORE/LinkWatch.hpp"
#include "MIDI/MidiNames.hpp"
#include "RtMidi.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <vector>

/// @file OdysseyLink.cpp
/// @brief The board's MIDI ports, found again when lost, and its telemetry.

namespace {

/// How long to wait before looking for the board again.
constexpr double retrySeconds = 2.0;

/// The board's status channel, where its telemetry CCs arrive (MIDI channel 16).
constexpr unsigned char statusChannel = 15;

/// @brief Case-insensitive substring match, for finding the port by name.
bool contains(const std::string& haystack, const char* needle)
{
    std::string a = haystack, b = needle;
    std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c) { return std::tolower(c); });
    std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return std::tolower(c); });
    return a.find(b) != std::string::npos;
}

}  // namespace

struct OdysseyLink::Impl {
    NoteRoute route;   ///< see setNoteRoute
    std::unique_ptr<RtMidiOut> out;
    std::unique_ptr<RtMidiIn> in;
    std::string port;
    Telemetry tel;
    double lastTry = -1000.0;
    LinkWatch watch;
    std::string outChoice;   ///< port chosen in the settings for notes and parameters; "" = find by name
    std::string inChoice;    ///< port chosen for telemetry; "" = find by name
    /// Keys we have pressed, so @ref allNotesOff can release exactly those: the board
    /// keeps a held-key set per voice and a stuck note there sounds forever.
    std::array<std::array<bool, 128>, voiceCount> pressed{};

    /// @brief Send a raw MIDI message, swallowing errors so a yanked cable cannot throw
    /// out of the UI thread.
    /// @return @c true if it went out.
    bool send(const unsigned char* bytes, std::size_t n)
    {
        if (!out) return false;
        try {
            out->sendMessage(bytes, n);
            return true;
        } catch (const RtMidiError&) {
            out.reset();
            in.reset();
            port.clear();
            return false;
        }
    }

    /// @brief Whether the exact port we opened is still listed. ALSA names carry the
    /// client number, so a board that came back elsewhere does not count.
    bool portStillListed()
    {
        if (!out) return false;
        try {
            const unsigned count = out->getPortCount();
            for (unsigned i = 0; i < count; ++i)
                if (out->getPortName(i) == port) return true;
        } catch (const RtMidiError&) {
        }
        return false;
    }
};

OdysseyLink::OdysseyLink() : impl(std::make_unique<Impl>()) {}
OdysseyLink::~OdysseyLink() = default;

bool OdysseyLink::isOpen() const { return impl->out != nullptr; }
const std::string& OdysseyLink::portName() const { return impl->port; }
const OdysseyLink::Telemetry& OdysseyLink::telemetry() const { return impl->tel; }

bool OdysseyLink::open()
{
    close();
    try {
        auto out = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "twonk");
        const unsigned count = out->getPortCount();
        // A port chosen in the settings, or else the first that calls itself odyssey.
        const auto wanted = [](const std::string& name, const std::string& chosen) {
            return chosen.empty() ? contains(name, "odyssey") : samePort(name, chosen);
        };
        int found = -1;
        for (unsigned i = 0; i < count; ++i) {
            const std::string name = out->getPortName(i);
            if (wanted(name, impl->outChoice)) { found = static_cast<int>(i); break; }
        }
        if (found < 0) return false;

        const std::string name = out->getPortName(static_cast<unsigned>(found));
        out->openPort(static_cast<unsigned>(found), "twonk synth out");
        impl->out = std::move(out);
        impl->port = name;

        // The same device also sends telemetry back, on its own port of the same name.
        auto in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk");
        for (unsigned i = 0; i < in->getPortCount(); ++i) {
            if (wanted(in->getPortName(i), impl->inChoice)) {
                in->openPort(i, "twonk synth in");
                in->ignoreTypes(true, true, true);   // we only want the CCs
                impl->in = std::move(in);
                break;
            }
        }
        return true;
    } catch (const RtMidiError&) {
        close();
        return false;
    }
}

void OdysseyLink::choosePorts(const std::string& out, const std::string& in)
{
    if (out == impl->outChoice && in == impl->inChoice)
        return;
    impl->outChoice = out;
    impl->inChoice = in;
    close();                     // reopened on the next poll, on the new ports
    impl->lastTry = -1000.0;
}

std::vector<std::string> OdysseyLink::outputPorts()
{
    std::vector<std::string> result;
    try {
        RtMidiOut probe(RtMidi::LINUX_ALSA, "twonk probe");
        for (unsigned i = 0; i < probe.getPortCount(); ++i) {
            const std::string name = probe.getPortName(i);
            if (name.rfind("twonk", 0) != 0 && name.rfind("groovecan", 0) != 0) result.push_back(name);
        }
    } catch (const RtMidiError&) {
    }
    return result;
}

std::vector<std::string> OdysseyLink::inputPorts()
{
    std::vector<std::string> result;
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk probe");
        for (unsigned i = 0; i < probe.getPortCount(); ++i) {
            const std::string name = probe.getPortName(i);
            if (name.rfind("twonk", 0) != 0 && name.rfind("groovecan", 0) != 0) result.push_back(name);
        }
    } catch (const RtMidiError&) {
    }
    return result;
}

void OdysseyLink::close()
{
    impl->out.reset();
    impl->in.reset();
    impl->port.clear();
    for (auto& voice : impl->pressed) voice.fill(false);
}

void OdysseyLink::poll(double nowSeconds)
{
    if (!isOpen()) {
        if (nowSeconds - impl->lastTry < retrySeconds) return;
        impl->lastTry = nowSeconds;
        if (open()) impl->watch.reset(nowSeconds);
        return;
    }

    drainTelemetry(nowSeconds);
    if (!isOpen()) return;

    // A replugged board leaves this link sending into nothing without any error, so
    // drop it when the board is gone and let the retry above find it again. Closing
    // also makes SynthPatches::syncTo push every patch once the board is back.
    const bool gone = impl->watch.silent(nowSeconds) ||
                      (impl->watch.portCheckDue(nowSeconds) && !impl->portStillListed());
    if (gone) {
        close();
        impl->lastTry = nowSeconds - retrySeconds + 0.5;   // look again shortly, not in 2 s
    }
}

void OdysseyLink::drainTelemetry(double nowSeconds)
{
    if (!impl->in) return;
    std::vector<unsigned char> msg;
    try {
        while (true) {
            impl->in->getMessage(&msg);
            if (msg.size() < 3) break;
            if ((msg[0] & 0xF0) != 0xB0 || (msg[0] & 0x0F) != statusChannel) continue;

            impl->watch.heard(nowSeconds);
            Telemetry& t = impl->tel;
            t.everSeen = true;
            const int v = msg[2];
            switch (msg[1]) {
                case 20: t.loadPercent = v; break;
                case 21: t.voicesActive = v; break;
                case 22: t.psramMb = v; break;
                case 23: t.clockMhz = v * 2; break;   // sent halved to fit 7 bits
                case 24: t.voiceLoad = v; break;
                case 25: t.chorusLoad = v; break;
                case 26: t.delayLoad = v; break;
                case 27: t.blocksPer100ms = v; break;
                case 29: t.outputPeak = static_cast<float>(v) / 127.0f; break;
                default: break;
            }
        }
    } catch (const RtMidiError&) {
        close();
    }
}

void OdysseyLink::noteOn(int voice, int note, int velocity)
{
    if (voice < 0 || voice >= voiceCount || note < 0 || note > 127) return;
    if (velocity <= 0) { noteOff(voice, note); return; }
    if (impl->route && impl->route(voice, note, std::min(velocity, 127))) return;   // played elsewhere
    const unsigned char msg[3] = {static_cast<unsigned char>(0x90 | voice),
                                  static_cast<unsigned char>(note),
                                  static_cast<unsigned char>(std::min(velocity, 127))};
    if (impl->send(msg, 3)) impl->pressed[static_cast<std::size_t>(voice)][static_cast<std::size_t>(note)] = true;
}

void OdysseyLink::setNoteRoute(NoteRoute route)
{
    impl->route = std::move(route);
}

void OdysseyLink::noteOff(int voice, int note)
{
    if (voice < 0 || voice >= voiceCount || note < 0 || note > 127) return;
    if (impl->route && impl->route(voice, note, 0)) return;
    const unsigned char msg[3] = {static_cast<unsigned char>(0x80 | voice),
                                  static_cast<unsigned char>(note), 0};
    impl->send(msg, 3);
    impl->pressed[static_cast<std::size_t>(voice)][static_cast<std::size_t>(note)] = false;
}

void OdysseyLink::allNotesOff()
{
    // Released key by key rather than with CC 123, which the firmware does not handle,
    // and only the ones we actually pressed.
    for (int voice = 0; voice < voiceCount; ++voice)
        for (int note = 0; note < 128; ++note)
            if (impl->pressed[static_cast<std::size_t>(voice)][static_cast<std::size_t>(note)])
                noteOff(voice, note);
}

void OdysseyLink::setParam(int voice, odyssey::Param param, std::uint16_t raw)
{
    const bool global = static_cast<std::uint16_t>(param) >= static_cast<std::uint16_t>(odyssey::Param::chorusRate);
    const std::uint8_t target = global ? odyssey::globalVoice
                                       : static_cast<std::uint8_t>(voice < 0 ? 0 : voice);
    unsigned char msg[odyssey::sysexSetLength];
    const std::size_t n = odyssey::sysexSet(msg, target, static_cast<std::uint16_t>(param), raw);
    impl->send(msg, n);
}

void OdysseyLink::setParamValue(int voice, odyssey::Param param, float value)
{
    const odyssey::ParamInfo* info = odyssey::paramInfo(param);
    if (info == nullptr) return;
    setParam(voice, param, odyssey::paramFromValue(*info, value));
}

void OdysseyLink::sendPatch(int voice, const std::uint16_t* raws, std::size_t count)
{
    const bool wantGlobals = voice == odyssey::globalVoice;
    const std::size_t n = std::min(count, odyssey::paramInfoCount);
    for (std::size_t i = 0; i < n; ++i) {
        const odyssey::Param id = odyssey::paramInfoTable[i].id;
        const bool global = static_cast<std::uint16_t>(id) >= static_cast<std::uint16_t>(odyssey::Param::chorusRate);
        if (global != wantGlobals) continue;
        setParam(voice, id, raws[i]);
    }
}
