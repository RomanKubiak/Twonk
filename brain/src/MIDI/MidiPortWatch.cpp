#include "MidiPortWatch.hpp"

#include "MidiNames.hpp"

#include <alsa/asoundlib.h>

#include <cctype>
#include <cerrno>
#include <chrono>
#include <fstream>
#include <map>
#include <utility>

/// @file MidiPortWatch.cpp
/// @brief The sequencer's announcements, turned into plugged in / unplugged.

struct MidiPortWatch::Impl {
    using Clock = std::chrono::steady_clock;
    using Address = std::pair<int, int>;   ///< client, port

    snd_seq_t* seq = nullptr;
    Clock::time_point nextTry{};
    bool listed = false;                   ///< the ports there at the start are known
    std::map<Address, Event> ports;        ///< what is there: an announcement of an exit has no name

    ~Impl() { close(); }

    void close()
    {
        if (seq) snd_seq_close(seq);
        seq = nullptr;
    }

    bool open()
    {
        if (seq) return true;
        if (Clock::now() < nextTry) return false;
        nextTry = Clock::now() + std::chrono::seconds(5);
        if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) {
            seq = nullptr;
            return false;
        }
        snd_seq_set_client_name(seq, "twonk port watch");
        const int port = snd_seq_create_simple_port(seq, "twonk port watch", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_NO_EXPORT,
                                                    SND_SEQ_PORT_TYPE_APPLICATION);
        if (port < 0 || snd_seq_connect_from(seq, port, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE) < 0) {
            close();
            return false;
        }
        return true;
    }

    /// @brief What is at @p at; false when it is gone again, is no MIDI port, or is our own.
    bool look(Address at, Event& found) const
    {
        snd_seq_client_info_t* client;
        snd_seq_port_info_t* port;
        snd_seq_client_info_alloca(&client);
        snd_seq_port_info_alloca(&port);
        if (at.first == SND_SEQ_CLIENT_SYSTEM || snd_seq_get_any_client_info(seq, at.first, client) < 0 ||
            snd_seq_get_any_port_info(seq, at.first, at.second, port) < 0)
            return false;
        // the ports RtMidi lists, by its own rule
        const unsigned type = snd_seq_port_info_get_type(port), caps = snd_seq_port_info_get_capability(port);
        if (!(type & (SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_SYNTH | SND_SEQ_PORT_TYPE_APPLICATION))) return false;
        constexpr unsigned reads = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
        constexpr unsigned writes = SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE;
        found.in = (caps & reads) == reads;
        found.out = (caps & writes) == writes;
        if (!found.in && !found.out) return false;
        found.name = std::string(snd_seq_client_info_get_name(client)) + ":" + snd_seq_port_info_get_name(port) + " " +
                     std::to_string(at.first) + ":" + std::to_string(at.second);
        std::string lowered = found.name;
        for (char& c : lowered) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (lowered.find("midi through") != std::string::npos) return false;
        // our own programs' ports; a board of ours on USB (a kernel client) is a device like any other
        const bool program = snd_seq_client_info_get_type(client) == SND_SEQ_USER_CLIENT;
        if (program && (isOwnName(lowered) || lowered.find("rtmidi") != std::string::npos)) return false;
        found.device.clear();
        if (const int card = program ? -1 : snd_seq_client_info_get_card(client); card >= 0) {
            std::ifstream file("/proc/asound/card" + std::to_string(card) + "/usbid");
            std::string id;
            if (file >> id) found.device = "USB " + id;
        }
        return true;
    }

    std::map<Address, Event> list() const
    {
        std::map<Address, Event> out;
        snd_seq_client_info_t* client;
        snd_seq_port_info_t* port;
        snd_seq_client_info_alloca(&client);
        snd_seq_port_info_alloca(&port);
        snd_seq_client_info_set_client(client, -1);
        while (snd_seq_query_next_client(seq, client) >= 0) {
            snd_seq_port_info_set_client(port, snd_seq_client_info_get_client(client));
            snd_seq_port_info_set_port(port, -1);
            while (snd_seq_query_next_port(seq, port) >= 0) {
                const Address at{snd_seq_port_info_get_client(port), snd_seq_port_info_get_port(port)};
                Event e;
                if (look(at, e)) out[at] = e;
            }
        }
        return out;
    }

    std::map<Address, Event>::iterator gone(std::map<Address, Event>::iterator it, std::vector<Event>& events)
    {
        Event e = it->second;
        e.plugged = false;
        events.push_back(std::move(e));
        return ports.erase(it);
    }

    void came(Address at, Event e, std::vector<Event>& events)
    {
        if (const auto it = ports.find(at); it != ports.end()) {
            if (it->second.name == e.name && it->second.in == e.in && it->second.out == e.out) return;
            gone(it, events);   // renamed, or another thing at its address
        }
        ports[at] = e;
        e.plugged = true;
        events.push_back(std::move(e));
    }

    /// @brief Announcements were lost: the difference between what was known and what is there.
    void compare(std::vector<Event>& events)
    {
        const auto now = list();
        for (auto it = ports.begin(); it != ports.end();) it = now.count(it->first) ? std::next(it) : gone(it, events);
        for (const auto& [at, e] : now) came(at, e, events);
    }
};

MidiPortWatch::MidiPortWatch() : impl(std::make_unique<Impl>()) {}
MidiPortWatch::~MidiPortWatch() = default;

std::vector<MidiPortWatch::Event> MidiPortWatch::poll()
{
    std::vector<Event> events;
    const bool fresh = impl->seq == nullptr;
    if (!impl->open()) return events;
    if (fresh) {   // connected first, then listed: nothing falls between the two
        if (impl->listed) impl->compare(events);
        else impl->ports = impl->list();
        impl->listed = true;
    }
    for (;;) {
        snd_seq_event_t* ev = nullptr;
        const int got = snd_seq_event_input(impl->seq, &ev);
        if (got == -EAGAIN) break;
        if (got == -EINTR) continue;
        if (got == -ENOSPC) {   // more came than the queue holds (a long stall): some are lost
            impl->compare(events);
            continue;
        }
        if (got < 0 || !ev) {
            impl->close();      // opened again on a later call, and compared then
            break;
        }
        const Impl::Address at{ev->data.addr.client, ev->data.addr.port};
        switch (ev->type) {
        case SND_SEQ_EVENT_PORT_START:
        case SND_SEQ_EVENT_PORT_CHANGE: {
            Event e;
            if (impl->look(at, e)) impl->came(at, e, events);
            break;
        }
        case SND_SEQ_EVENT_PORT_EXIT:
            if (const auto it = impl->ports.find(at); it != impl->ports.end()) impl->gone(it, events);
            break;
        case SND_SEQ_EVENT_CLIENT_EXIT:
            for (auto it = impl->ports.lower_bound({at.first, 0}); it != impl->ports.end() && it->first.first == at.first;)
                it = impl->gone(it, events);
            break;
        default: break;
        }
    }
    return events;
}

std::string MidiPortWatch::describe(const Event& e)
{
    std::string text = e.plugged ? "PLUGGED IN   " : "UNPLUGGED    ";
    text += e.in && e.out ? "IN + OUT" : e.in ? "IN" : "OUT";
    if (!e.device.empty()) text += "  " + e.device;
    const std::string key = midiPortKey(e.name);
    if (key.size() + 1 < e.name.size()) text += "  (" + e.name.substr(key.size() + 1) + ")";
    return text;
}
