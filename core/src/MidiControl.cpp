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
    std::unordered_map<int, std::string> bindings;  ///< CC number -> parameter id.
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
        return true;
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "midi: open failed: %s\n", error.getMessage().c_str());
        impl->midiIn.reset();
        return false;
    }
}

void MidiControl::bind(int cc, const std::string& paramId)
{
    impl->bindings[cc] = paramId;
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
