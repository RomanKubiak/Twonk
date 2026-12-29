#include "MidiMonitor.hpp"

#include "MidiHub.hpp"
#include "MidiNames.hpp"
#include "SeqInputs.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>

/// @file MidiMonitor.cpp
/// @brief Listening to every input for the monitor.

// ---- listening --------------------------------------------------------------------------------

struct MidiMonitor::Impl {
    MidiMonitor& owner;
    mutable std::mutex lock;
    std::deque<Line> lines;
    std::uint64_t added = 0;
    MidiDecoder decoder;
    double listedAt = -100.0;

    struct Named {
        std::string shown;      // as people say it
        bool odyssey = false;   // the odyssey board: its status heartbeat comes in on it
    };
    std::map<std::string, Named> named;   // by ALSA's name; the listening thread's
    SeqInputs inputs{"twonk monitor", [this](const std::string& port, const unsigned char* bytes, std::size_t count, std::chrono::steady_clock::time_point) {
                         auto it = named.find(port);
                         if (it == named.end()) it = named.emplace(port, Named{MidiHub::displayName(port), lower(port).find("odyssey") != std::string::npos}).first;
                         message(it->second, bytes, count);
                     }};

    static std::string lower(std::string l)
    {
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return l;
    }

    explicit Impl(MidiMonitor& o) : owner(o) {}

    static std::string clockText()
    {
        const auto now = std::chrono::system_clock::now();
        const std::time_t secs = std::chrono::system_clock::to_time_t(now);
        const int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
        std::tm tm{};
        localtime_r(&secs, &tm);
        char t[16];
        std::snprintf(t, sizeof t, "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min, tm.tm_sec, ms);
        return t;
    }

    void message(const Named& port, const unsigned char* m, std::size_t size)
    {
        if (size == 0 || owner.paused) return;
        if (!owner.showClock && (m[0] == 0xf8 || m[0] == 0xfe)) return;
        // the odyssey's status (load, voices, clock, peak...: limbs/odyssey/include/Midi.hpp), for the status bar
        if (!owner.showStatus && size == 8 && m[0] == 0xF0 && m[1] == 0x7D && m[2] == 'P') return;   // the Prophet's (limbs/prophet/src/Main.cpp)
        if (!owner.showStatus && port.odyssey && size >= 3 && m[0] == 0xBF && m[1] >= 20 && m[1] <= 29) return;
        const std::string t = clockText();
        std::lock_guard<std::mutex> g(lock);
        const std::vector<std::string> texts = decoder.feed(port.shown, m, size);
        for (std::size_t i = 0; i < texts.size(); ++i) {
            Line l;
            l.time = t;
            l.source = port.shown;
            l.text = texts[i];
            l.kind = i > 0 ? 1 : m[0] >= 0xf0 ? 2 : 0;
            lines.push_back(std::move(l));
            ++added;
        }
        while (lines.size() > maxLines) lines.pop_front();
    }
};

MidiMonitor::MidiMonitor() : impl(std::make_unique<Impl>(*this)) {}

MidiMonitor::~MidiMonitor() = default;

void MidiMonitor::poll(double now)
{
    if (now - impl->listedAt < 2.0) return;
    impl->listedAt = now;
    std::vector<std::string> there;
    for (const std::string& name : impl->inputs.list()) {
        const std::string l = Impl::lower(name);
        if (!isOwnName(l) && l.find("rtmidi") == std::string::npos && l.find("midi through") == std::string::npos) there.push_back(name);
    }
    impl->inputs.set(there);
}

void MidiMonitor::portChanged(const std::string& alsaName, bool plugged, const std::string& text)
{
    impl->listedAt = -100.0;
    if (!plugged) impl->inputs.forget(alsaName);   // back at once under the same name, it would pass for the old one
    if (paused) return;
    std::lock_guard<std::mutex> g(impl->lock);
    impl->lines.push_back({Impl::clockText(), MidiHub::displayName(alsaName), text, plugged ? 3 : 4});
    ++impl->added;
    while (impl->lines.size() > maxLines) impl->lines.pop_front();
}

std::vector<MidiMonitor::Line> MidiMonitor::lines(std::uint64_t* added) const
{
    std::lock_guard<std::mutex> g(impl->lock);
    if (added) *added = impl->added;
    return {impl->lines.begin(), impl->lines.end()};
}

void MidiMonitor::clear()
{
    std::lock_guard<std::mutex> g(impl->lock);
    impl->lines.clear();
    ++impl->added;
}
