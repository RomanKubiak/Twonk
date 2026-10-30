#include "MidiControl.hpp"

#include "Parameters.hpp"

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
};

MidiControl::MidiControl() : impl(std::make_unique<Impl>()) {}

MidiControl::~MidiControl() = default;

bool MidiControl::open(int port)
{
    try {
        impl->midiIn = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "groovecan");
        if (port < 0)
            impl->midiIn->openVirtualPort("groovecan in");
        else
            impl->midiIn->openPort(static_cast<unsigned int>(port), "groovecan in");
        impl->midiIn->ignoreTypes(true, true, true);  // drop sysex/timing/active-sense
        impl->midiOut = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "groovecan");
        impl->midiOut->openVirtualPort("groovecan feedback");  // parameter -> controller
        return true;
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "midi: open failed: %s\n", error.getMessage().c_str());
        impl->midiIn.reset();
        impl->midiOut.reset();
        return false;
    }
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
    if (!impl->midiIn)
        return;
    try {
        while (true) {
            impl->midiIn->getMessage(&impl->message);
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
