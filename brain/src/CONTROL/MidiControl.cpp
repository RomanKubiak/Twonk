#include "MidiControl.hpp"

#include "MIDI/MidiNames.hpp"
#include "CORE/Parameters.hpp"

#include "RtMidi.h"

#include <cstdio>
#include <unordered_map>
#include <vector>

/// @file MidiControl.cpp
/// @brief RtMidi input drained each frame; CC messages mapped to parameters.

struct MidiControl::Impl {
    std::unique_ptr<RtMidiIn> midiIn;        ///< Input port (nullptr until open()).
    std::unique_ptr<RtMidiOut> midiOut;      ///< Output port for parameter feedback.
    std::unordered_map<int, std::string> bindings;  ///< CC number -> parameter id (input).
    std::unordered_map<std::string, int> reverse;   ///< parameter id -> CC number (feedback).
    std::vector<unsigned char> message;      ///< Scratch for getMessage().
    std::string port;                        ///< Hardware input listened to; "" = the virtual port.
    std::vector<std::unique_ptr<RtMidiIn>> extra;   ///< the devices marked CONTROL
};

MidiControl::MidiControl() : impl(std::make_unique<Impl>()) {}

MidiControl::~MidiControl() = default;

bool MidiControl::open(int port)
{
    try {
        impl->midiIn = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk");
        if (port < 0)
            impl->midiIn->openVirtualPort("twonk in");
        else
            impl->midiIn->openPort(static_cast<unsigned int>(port), "twonk in");
        impl->midiIn->ignoreTypes(true, true, true);  // drop sysex/timing/active-sense
        impl->midiOut = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "twonk");
        impl->midiOut->openVirtualPort("twonk feedback");  // parameter -> controller
        return true;
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "midi: open failed: %s\n", error.getMessage().c_str());
        impl->midiIn.reset();
        impl->midiOut.reset();
        return false;
    }
}

std::vector<std::string> MidiControl::inputPorts() const
{
    std::vector<std::string> result;
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk probe");
        for (unsigned i = 0; i < probe.getPortCount(); ++i) {
            const std::string name = probe.getPortName(i);
            if (name.rfind("twonk", 0) != 0 && name.rfind("groovecan", 0) != 0)   // our own ports would only loop back
                result.push_back(name);
        }
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "midi: listing inputs failed: %s\n", error.getMessage().c_str());
    }
    return result;
}

bool MidiControl::openNamed(const std::string& port)
{
    if (port.empty()) {
        impl->port.clear();
        return open(-1);
    }
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk probe");
        for (unsigned i = 0; i < probe.getPortCount(); ++i)
            if (samePort(probe.getPortName(i), port) && open(static_cast<int>(i))) {
                impl->port = port;
                return true;
            }
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "midi: %s\n", error.getMessage().c_str());
    }
    std::fprintf(stderr, "midi: input %s is not there, listening on the virtual port\n", port.c_str());
    impl->port.clear();
    open(-1);
    return false;
}

void MidiControl::listen(const std::vector<std::string>& ports)
{
    impl->extra.clear();
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk probe");
        for (const std::string& want : ports)
            for (unsigned i = 0; i < probe.getPortCount(); ++i)
                if (samePort(probe.getPortName(i), want)) {
                    auto in = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk");
                    in->openPort(i, "twonk control");
                    in->ignoreTypes(true, true, true);
                    impl->extra.push_back(std::move(in));
                    std::printf("midi: control from %s\n", want.c_str());
                    break;
                }
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "midi: %s\n", error.getMessage().c_str());
    }
}

const std::string& MidiControl::portName() const
{
    return impl->port;
}

void MidiControl::bind(int cc, const std::string& paramId)
{
    impl->bindings[cc] = paramId;
    impl->reverse[paramId] = cc;
}

void MidiControl::sync(const Parameter& param)
{
    if (!impl->midiOut)
        return;
    const auto it = impl->reverse.find(param.id());
    if (it == impl->reverse.end())
        return;
    try {
        const unsigned char cc = static_cast<unsigned char>(it->second);
        const unsigned char value = static_cast<unsigned char>(param.normalized() * 127.0f + 0.5f);
        std::vector<unsigned char> out{0xB0, cc, value};
        impl->midiOut->sendMessage(&out);
    } catch (const RtMidiError&) {
    }
}

void MidiControl::poll(Parameters& params)
{
    std::vector<RtMidiIn*> inputs;
    if (impl->midiIn) inputs.push_back(impl->midiIn.get());
    for (const auto& in : impl->extra) inputs.push_back(in.get());
    for (RtMidiIn* input : inputs) try {
        while (true) {
            input->getMessage(&impl->message);
            if (impl->message.empty())
                break;
            const unsigned char status = impl->message[0] & 0xF0;
            if (status == 0xB0 && impl->message.size() >= 3) {  // Control Change
                const auto it = impl->bindings.find(impl->message[1]);
                if (it != impl->bindings.end())
                    if (Parameter* param = params.find(it->second))
                        param->setNormalized(impl->message[2] / 127.0f);
            }
        }
    } catch (const RtMidiError&) {
    }
}
