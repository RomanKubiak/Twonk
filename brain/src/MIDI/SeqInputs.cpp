#include "SeqInputs.hpp"

#include "CORE/Realtime.hpp"

#include <alsa/asoundlib.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

/// @file SeqInputs.cpp
/// @brief One sequencer client, subscribed to every input asked for.

struct SeqInputs::Impl {
    using Address = std::pair<int, int>;   ///< client, port
    static constexpr std::size_t longest = 65536;   ///< of a SysEx put together

    std::string name;
    Handler handler;
    bool realtime = false;
    snd_seq_t* seq = nullptr;
    int port = -1;
    int wake = -1;
    std::atomic<bool> stopping{false};
    std::thread worker;
    std::vector<std::string> opened;
    std::map<std::string, Address> at;          ///< of the opened ones (control thread)
    std::mutex lock;
    std::map<Address, std::string> names;       ///< the same, for the listening thread

    bool start()
    {
        if (seq) return true;
        if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) {
            seq = nullptr;
            return false;
        }
        snd_seq_set_client_name(seq, name.c_str());
        snd_seq_set_client_pool_input(seq, 1000);
        port = snd_seq_create_simple_port(seq, (name + " in").c_str(), SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                          SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
        wake = ::eventfd(0, EFD_CLOEXEC);
        if (port < 0 || wake < 0) {
            if (wake >= 0) ::close(wake);
            wake = -1;
            snd_seq_close(seq);
            seq = nullptr;
            return false;
        }
        worker = std::thread([this] { run(); });
        return true;
    }

    ~Impl()
    {
        stopping = true;
        if (wake >= 0) {
            const std::uint64_t one = 1;
            if (::write(wake, &one, sizeof one) < 0) { /* it can only be full: then it is awake */ }
        }
        if (worker.joinable()) worker.join();
        if (wake >= 0) ::close(wake);
        if (seq) snd_seq_close(seq);
    }

    void run()
    {
        if (realtime) realtime::promote(realtime::midiPriority, name.c_str());
        snd_midi_event_t* coder = nullptr;
        if (snd_midi_event_new(64, &coder) < 0) return;
        snd_midi_event_no_status(coder, 1);   // every message with its status byte
        std::map<Address, std::vector<unsigned char>> sysex;   // ALSA hands a long one over in pieces
        std::vector<pollfd> fds(static_cast<std::size_t>(snd_seq_poll_descriptors_count(seq, POLLIN)) + 1);
        while (!stopping) {
            snd_seq_poll_descriptors(seq, fds.data(), static_cast<unsigned>(fds.size() - 1), POLLIN);
            fds.back() = {wake, POLLIN, 0};
            if (::poll(fds.data(), fds.size(), -1) < 0 && errno != EINTR) break;
            const auto now = std::chrono::steady_clock::now();
            snd_seq_event_t* ev = nullptr;
            for (int got; !stopping && (got = snd_seq_event_input(seq, &ev)) != -EAGAIN;) {
                if (got == -ENOSPC || got == -EINTR) continue;   // some were lost: go on with the rest
                if (got < 0 || !ev) break;
                const Address from{ev->source.client, ev->source.port};
                std::string source;
                {
                    std::lock_guard<std::mutex> guard(lock);
                    if (const auto it = names.find(from); it != names.end()) source = it->second;
                }
                if (source.empty()) continue;
                if (ev->type == SND_SEQ_EVENT_SYSEX) {
                    std::vector<unsigned char>& whole = sysex[from];
                    const auto* bytes = static_cast<const unsigned char*>(ev->data.ext.ptr);
                    const std::size_t count = ev->data.ext.len;
                    if (count == 0) continue;
                    if (bytes[0] == 0xF0) whole.clear();
                    if (whole.size() + count <= longest) whole.insert(whole.end(), bytes, bytes + count);
                    if (bytes[count - 1] == 0xF7) {
                        handler(source, whole.data(), whole.size(), now);
                        whole.clear();
                    }
                    continue;
                }
                unsigned char bytes[64];
                snd_midi_event_reset_decode(coder);
                const long count = snd_midi_event_decode(coder, bytes, sizeof bytes, ev);
                if (count > 0) handler(source, bytes, static_cast<std::size_t>(count), now);
            }
        }
        snd_midi_event_free(coder);
    }

    std::map<std::string, Address> inputs()
    {
        std::map<std::string, Address> out;
        if (!start()) return out;
        snd_seq_client_info_t* client;
        snd_seq_port_info_t* info;
        snd_seq_client_info_alloca(&client);
        snd_seq_port_info_alloca(&info);
        snd_seq_client_info_set_client(client, -1);
        constexpr unsigned reads = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
        while (snd_seq_query_next_client(seq, client) >= 0) {
            const int c = snd_seq_client_info_get_client(client);
            if (c == SND_SEQ_CLIENT_SYSTEM) continue;
            snd_seq_port_info_set_client(info, c);
            snd_seq_port_info_set_port(info, -1);
            while (snd_seq_query_next_port(seq, info) >= 0) {
                const unsigned type = snd_seq_port_info_get_type(info);
                if (!(type & (SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_SYNTH | SND_SEQ_PORT_TYPE_APPLICATION))) continue;
                if ((snd_seq_port_info_get_capability(info) & reads) != reads) continue;
                const int p = snd_seq_port_info_get_port(info);
                out[std::string(snd_seq_client_info_get_name(client)) + ":" + snd_seq_port_info_get_name(info) + " " + std::to_string(c) + ":" +
                    std::to_string(p)] = {c, p};
            }
        }
        return out;
    }

    void drop(const std::string& which, bool unsubscribe)
    {
        const auto it = at.find(which);
        if (it == at.end()) return;
        const Address a = it->second;
        if (unsubscribe) snd_seq_disconnect_from(seq, port, a.first, a.second);
        {
            std::lock_guard<std::mutex> guard(lock);
            if (const auto n = names.find(a); n != names.end() && n->second == which) names.erase(n);
        }
        at.erase(it);
        opened.erase(std::remove(opened.begin(), opened.end(), which), opened.end());
    }
};

SeqInputs::SeqInputs(std::string clientName, Handler handler, bool realtime) : impl(std::make_unique<Impl>())
{
    impl->name = std::move(clientName);
    impl->handler = std::move(handler);
    impl->realtime = realtime;
}

SeqInputs::~SeqInputs() = default;

std::vector<std::string> SeqInputs::list()
{
    std::vector<std::pair<Impl::Address, std::string>> found;
    for (const auto& [name, at] : impl->inputs()) found.push_back({at, name});
    std::sort(found.begin(), found.end());
    std::vector<std::string> out;
    for (auto& f : found) out.push_back(std::move(f.second));
    return out;
}

void SeqInputs::set(const std::vector<std::string>& ports)
{
    if (ports.empty() && impl->opened.empty()) return;
    const std::vector<std::string> before = impl->opened;
    for (const std::string& p : before)
        if (std::find(ports.begin(), ports.end(), p) == ports.end()) impl->drop(p, true);
    if (std::all_of(ports.begin(), ports.end(), [&](const std::string& p) { return impl->at.count(p) > 0; })) return;
    const auto there = impl->inputs();
    for (const std::string& p : ports) {
        const auto it = there.find(p);
        if (it == there.end() || impl->at.count(p)) continue;
        {
            std::lock_guard<std::mutex> guard(impl->lock);   // named first: its first message may come at once
            impl->names[it->second] = p;
        }
        if (const int err = snd_seq_connect_from(impl->seq, impl->port, it->second.first, it->second.second); err < 0) {
            std::fprintf(stderr, "midi: %s: %s: %s\n", impl->name.c_str(), p.c_str(), snd_strerror(err));
            std::lock_guard<std::mutex> guard(impl->lock);
            impl->names.erase(it->second);
            continue;
        }
        impl->at[p] = it->second;
        impl->opened.push_back(p);
    }
}

void SeqInputs::forget(const std::string& port) { impl->drop(port, false); }

const std::vector<std::string>& SeqInputs::open() const { return impl->opened; }
