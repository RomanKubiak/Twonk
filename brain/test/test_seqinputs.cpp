// Many MIDI inputs on one ALSA client, and the clock from one of them, against the real sequencer.
#include "MIDI/MidiClockIn.hpp"
#include "MIDI/SeqInputs.hpp"

#include <alsa/asoundlib.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}
static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

/// A device: one client with @p count ports.
struct Synth {
    snd_seq_t* seq = nullptr;
    std::vector<int> ports;
    explicit Synth(const std::string& name, int count = 1)
    {
        if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, 0) < 0) return;
        snd_seq_set_client_name(seq, name.c_str());
        for (int i = 0; i < count; ++i)
            ports.push_back(snd_seq_create_simple_port(seq, (name + " MIDI " + std::to_string(i + 1)).c_str(),
                                                       SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ, SND_SEQ_PORT_TYPE_MIDI_GENERIC));
    }
    ~Synth() { if (seq) snd_seq_close(seq); }
    void send(int port, snd_seq_event_t& ev)
    {
        snd_seq_ev_set_source(&ev, static_cast<unsigned char>(ports[static_cast<std::size_t>(port)]));
        snd_seq_ev_set_subs(&ev);
        snd_seq_ev_set_direct(&ev);
        snd_seq_event_output_direct(seq, &ev);
    }
    void note(int port, int key) { snd_seq_event_t ev; snd_seq_ev_clear(&ev); snd_seq_ev_set_noteon(&ev, 2, key, 99); send(port, ev); }
    void plain(int type) { snd_seq_event_t ev; snd_seq_ev_clear(&ev); ev.type = static_cast<snd_seq_event_type_t>(type); send(0, ev); }
};

static int clients()
{
    snd_seq_t* seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, 0) < 0) return -1;
    snd_seq_system_info_t* info;
    snd_seq_system_info_alloca(&info);
    snd_seq_system_info(seq, info);
    const int n = snd_seq_system_info_get_cur_clients(info);
    snd_seq_close(seq);
    return n;
}

int main()
{
    {
        snd_seq_t* probe = nullptr;
        if (snd_seq_open(&probe, "default", SND_SEQ_OPEN_DUPLEX, 0) < 0) {
            std::printf("no ALSA sequencer here: skipped\n");
            return 0;
        }
        snd_seq_close(probe);
    }
    constexpr int many = 40;
    {
        auto synth = std::make_unique<Synth>("bench rack", many);
        std::mutex lock;
        std::map<std::string, std::vector<unsigned char>> got;
        std::vector<std::vector<unsigned char>> sysex;
        SeqInputs in("twonk bench", [&](const std::string& port, const unsigned char* b, std::size_t n, std::chrono::steady_clock::time_point) {
            std::lock_guard<std::mutex> g(lock);
            if (b[0] == 0xF0) sysex.emplace_back(b, b + n);
            else got[port].assign(b, b + n);
        });
        const int before = clients();
        std::vector<std::string> racks;
        for (const std::string& p : in.list())
            if (p.rfind("bench rack:", 0) == 0) racks.push_back(p);
        ck("40 inputs are listed", racks.size() == many);
        in.set(racks);
        ck("... and listened to with one client", in.open().size() == many && clients() == before + 1);
        for (int i = 0; i < many; ++i) synth->note(i, 20 + i);
        wait(100);
        bool right = got.size() == many;
        for (int i = 0; i < many && right; ++i) right = got[racks[static_cast<std::size_t>(i)]] == std::vector<unsigned char>{0x92, static_cast<unsigned char>(20 + i), 99};
        ck("each note comes from its own port, whole", right);
        std::vector<unsigned char> dump(3000, 0x11);
        dump.front() = 0xF0;
        dump.back() = 0xF7;
        for (std::size_t from = 0; from < dump.size(); from += 256) {   // as a USB driver hands it over
            snd_seq_event_t ev;
            snd_seq_ev_clear(&ev);
            snd_seq_ev_set_sysex(&ev, static_cast<unsigned>(std::min<std::size_t>(256, dump.size() - from)), dump.data() + from);
            synth->send(3, ev);
        }
        wait(100);
        ck("a long SysEx comes in one piece", sysex.size() == 1 && sysex[0] == dump);
        in.set({racks[1]});
        got.clear();
        for (int i = 0; i < 3; ++i) synth->note(i, 60);
        wait(100);
        ck("fewer: only those", got.size() == 1 && got.count(racks[1]) == 1);
        synth.reset();
        in.forget(racks[1]);
        synth = std::make_unique<Synth>("bench rack", many);
        wait(50);
        in.set({racks[1]});
        got.clear();
        synth->note(1, 61);
        wait(100);
        ck("plugged in again under the same name: heard", got.size() == 1);
    }
    {
        auto machine = std::make_unique<Synth>("bench drum");
        MidiClockIn clock;
        clock.setDevice("bench drum:bench drum MIDI 1");
        ck("CLOCK IN: connected by its name", clock.connected());
        std::atomic<bool> quit{false};
        std::atomic<int> sent{0};
        std::thread ticker([&] {
            auto next = std::chrono::steady_clock::now();
            while (!quit) {
                machine->plain(SND_SEQ_EVENT_CLOCK);
                ++sent;
                next += std::chrono::nanoseconds(static_cast<long long>(60e9 / (24.0 * 126.5)));
                std::this_thread::sleep_until(next);
            }
        });
        wait(4200);
        ClockFollower::Line l = clock.line();
        std::printf("  126.5 BPM is heard as %.1f\n", l.bpm);
        ck("its tempo, while it is stopped", l.ticking && !l.running && std::fabs(l.bpm - 126.5) < 0.11);
        machine->plain(SND_SEQ_EVENT_START);
        wait(200);
        l = clock.line();
        ck("START: running, from tick 0", l.running && l.starts == 1 && l.tick >= 8.0 && l.tick <= 11.0);
        machine->plain(SND_SEQ_EVENT_STOP);
        wait(100);
        ck("STOP", !clock.line().running && clock.line().stops == 1);
        quit = true;
        ticker.join();
        machine.reset();
        clock.portGone("bench drum:bench drum MIDI 1 " + std::string("none"));
        wait(600);
        ck("nothing comes: said so", !clock.line().ticking);
    }
    std::printf("\n%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
