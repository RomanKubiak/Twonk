#include "MidiClockIn.hpp"

#include "MidiNames.hpp"
#include "SeqInputs.hpp"

#include <cstdio>
#include <mutex>

/// @file MidiClockIn.cpp
/// @brief One device's realtime messages, handed to the follower as they come.

struct MidiClockIn::Impl {
    std::string wanted;
    mutable std::mutex lock;
    ClockFollower follower;
    SeqInputs inputs{"twonk clock in", [this](const std::string&, const unsigned char* bytes, std::size_t count, ClockFollower::Time at) {
                         std::lock_guard<std::mutex> guard(lock);
                         follower.message(bytes, count, at);
                     }, true};

    void connect()
    {
        if (wanted.empty() || !inputs.open().empty()) return;
        for (const std::string& name : inputs.list())
            if (samePort(name, wanted)) {
                inputs.set({name});
                std::printf("midi: clock from %s\n", name.c_str());
                return;
            }
    }
    void restart()
    {
        std::lock_guard<std::mutex> guard(lock);
        follower.reset();
    }
};

MidiClockIn::MidiClockIn() : impl(std::make_unique<Impl>()) {}
MidiClockIn::~MidiClockIn() = default;

void MidiClockIn::setDevice(const std::string& port)
{
    if (port != impl->wanted) {
        impl->inputs.set({});
        impl->restart();
        impl->wanted = port;
    }
    impl->connect();
}

const std::string& MidiClockIn::device() const { return impl->wanted; }
bool MidiClockIn::connected() const { return !impl->inputs.open().empty(); }

void MidiClockIn::portGone(const std::string& alsaName)
{
    if (impl->inputs.open().empty() || impl->inputs.open().front() != alsaName) return;
    impl->inputs.forget(alsaName);
    impl->restart();
}

void MidiClockIn::portCame(const std::string& alsaName)
{
    if (!impl->wanted.empty() && samePort(alsaName, impl->wanted)) impl->connect();
}

ClockFollower::Line MidiClockIn::line() const
{
    std::lock_guard<std::mutex> guard(impl->lock);
    return impl->follower.line(std::chrono::steady_clock::now());
}
