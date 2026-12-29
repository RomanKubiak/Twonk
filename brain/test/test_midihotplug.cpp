// A MIDI device plugged in and out, and the clock that goes to it, through ALSA itself: a second
// program ("bench synth") stands in for the device, as its port comes and goes the way a USB one's
// does. Checks that MidiPortWatch reports each time, that the hub's notes and clock find the port
// again (the same name AND numbers included, which a list of names cannot tell apart), that a
// device back mid-song is told where it is, and that a STOP survives allNotesOff. Prints the
// clock's tempo and jitter as a device would see them. Needs /dev/snd/seq; skipped without it.
#include "MIDI/MidiHub.hpp"
#include "MIDI/MidiPortWatch.hpp"
#include "SESSION/Prefs.hpp"

#include <alsa/asoundlib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

// the device: one client whose port is made and deleted, so it comes back under the same numbers
struct Bench {
    struct Got { Clock::time_point at; int type; int value; };
    snd_seq_t* seq = nullptr;
    int port = -1;
    std::atomic<bool> quit{false};
    std::mutex lock;
    std::vector<Got> got;
    std::thread reader;

    bool open()
    {
        if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) return false;
        snd_seq_set_client_name(seq, "bench synth");
        reader = std::thread([this] {
            std::vector<pollfd> fds(static_cast<std::size_t>(snd_seq_poll_descriptors_count(seq, POLLIN)));
            snd_seq_poll_descriptors(seq, fds.data(), static_cast<unsigned>(fds.size()), POLLIN);
            while (!quit) {
                poll(fds.data(), fds.size(), 20);
                snd_seq_event_t* ev = nullptr;
                while (snd_seq_event_input(seq, &ev) >= 0 && ev) {
                    std::lock_guard<std::mutex> g(lock);
                    got.push_back({Clock::now(), ev->type, ev->type == SND_SEQ_EVENT_NOTEON ? ev->data.note.note : ev->data.control.value});
                }
            }
        });
        return true;
    }
    void plug()
    {
        port = snd_seq_create_simple_port(seq, "bench synth MIDI 1", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                          SND_SEQ_PORT_TYPE_MIDI_GENERIC);
    }
    void unplug() { snd_seq_delete_simple_port(seq, port); }
    std::vector<Got> take()
    {
        std::lock_guard<std::mutex> g(lock);
        std::vector<Got> out;
        out.swap(got);
        return out;
    }
    ~Bench()
    {
        quit = true;
        if (reader.joinable()) reader.join();
        if (seq) snd_seq_close(seq);
    }
};

static long count(const std::vector<Bench::Got>& got, int type)
{
    return std::count_if(got.begin(), got.end(), [&](const Bench::Got& g) { return g.type == type; });
}

int main()
{
    Bench bench;
    if (!bench.open()) {
        std::printf("no ALSA sequencer here: skipped\n");
        return 0;
    }
    MidiPortWatch watch;
    watch.poll();   // what is there already

    Prefs prefs;
    prefs.set(MidiHub::deviceKey(0), "bench synth:bench synth MIDI 1");
    prefs.set(MidiHub::deviceKey(0, ".out"), "1");
    prefs.set(MidiHub::deviceKey(0, ".clock"), "1");
    MidiHub hub(prefs);
    hub.refreshDevices();
    hub.setClockWhileStopped(true);
    const double bpm = 120.0, perTick = 60.0 / (bpm * 24.0);
    hub.follow(false, false, bpm, 0.0, Clock::now());

    // what the app does with the events, every frame
    std::vector<MidiPortWatch::Event> seen;
    const auto frames = [&](std::chrono::milliseconds time) {
        for (const auto until = Clock::now() + time; Clock::now() < until; std::this_thread::sleep_for(5ms))
            for (const MidiPortWatch::Event& e : watch.poll()) {
                if (e.name.rfind("bench synth:", 0) != 0) continue;
                e.plugged ? hub.portCame(e.name) : hub.portGone(e.name);
                seen.push_back(e);
            }
    };
    frames(100ms);
    ck("nothing reported before anything happens", seen.empty());

    bench.plug();
    frames(1000ms);
    ck("plugged in: reported once, as an output", seen.size() == 1 && seen[0].plugged && seen[0].out && !seen[0].in);
    if (!seen.empty()) std::printf("  %s: %s\n", MidiHub::displayName(seen[0].name).c_str(), MidiPortWatch::describe(seen[0]).c_str());
    ck("the clock reaches it while stopped", count(bench.take(), SND_SEQ_EVENT_CLOCK) >= 40);
    hub.clockState();
    frames(1100ms);
    const std::string state = hub.clockState();
    std::printf("  CLOCK NOW: %s\n", state.c_str());
    ck("CLOCK NOW names the device", state.find("BENCH SYNTH") != std::string::npos && state.find("NOT CONNECTED") == std::string::npos);
    bench.take();

    // playing: START, and the ticks as the device gets them
    const auto anchor = Clock::now() + 50ms;
    hub.follow(true, false, bpm, 0.0, anchor);
    frames(5000ms);
    {
        const auto got = bench.take();
        std::vector<Clock::time_point> ticks;
        bool started = false;
        for (const auto& g : got) {
            if (g.type == SND_SEQ_EVENT_START) started = true, ticks.clear();
            if (g.type == SND_SEQ_EVENT_CLOCK) ticks.push_back(g.at);
        }
        ck("START arrives", started);
        double worst = 0.0;
        for (std::size_t i = 0; i < ticks.size(); ++i)
            worst = std::max(worst, std::fabs(std::chrono::duration<double>(ticks[i] - anchor).count() - static_cast<double>(i) * perTick) * 1000.0);
        const double span = ticks.size() > 1 ? std::chrono::duration<double>(ticks.back() - ticks.front()).count() : 1.0;
        const double heard = static_cast<double>(ticks.size() - 1) / span * 60.0 / 24.0;
        std::printf("  %zu ticks: %.2f BPM, the worst %.2f ms from its time\n", ticks.size(), heard, worst);
        ck("the tempo is right (within 0.2 BPM)", std::fabs(heard - bpm) < 0.2);
        ck("no tick is lost or late by more than half a tick", worst < perTick * 500.0);
    }

    // unplugged and back at once: the same name and the same numbers
    seen.clear();
    bench.unplug();
    bench.plug();
    frames(700ms);
    ck("a quick replug: gone, then back", seen.size() == 2 && !seen[0].plugged && seen[1].plugged && seen[0].name == seen[1].name);
    {
        const auto got = bench.take();
        const auto at = std::find_if(got.begin(), got.end(), [](const Bench::Got& g) { return g.type == SND_SEQ_EVENT_SONGPOS; });
        ck("the clock comes back by itself", count(got, SND_SEQ_EVENT_CLOCK) >= 20);
        ck("SONG POSITION, then CONTINUE, then ticks", got.end() - at > 2 && (at + 1)->type == SND_SEQ_EVENT_CONTINUE && (at + 2)->type == SND_SEQ_EVENT_CLOCK);
        if (at != got.end()) {
            const double due = static_cast<double>(at->value) * 6.0 * perTick, was = std::chrono::duration<double>(at->at - anchor).count();
            ck("at the 16th it names (within 5 ms)", std::fabs(due - was) < 0.005);
        }
    }
    hub.noteOn(MidiHub::device0, 1, 64, 100);
    frames(50ms);
    ck("notes come back too", count(bench.take(), SND_SEQ_EVENT_NOTEON) == 1);

    // STOP with allNotesOff right behind it, as the app does it
    int stops = 0;
    for (int i = 0; i < 40; ++i) {
        hub.follow(true, false, bpm, 0.0, Clock::now());
        std::this_thread::sleep_for(8ms);
        hub.follow(false, false, bpm, 0.0, Clock::now());
        hub.allNotesOff();
        std::this_thread::sleep_for(8ms);
        stops += static_cast<int>(count(bench.take(), SND_SEQ_EVENT_STOP));
    }
    std::printf("  %d of 40 STOPs\n", stops);
    ck("every STOP arrives", stops == 40);

    seen.clear();
    bench.unplug();
    frames(1200ms);
    const std::string gone = hub.clockState();
    std::printf("  CLOCK NOW: %s\n", gone.c_str());
    ck("unplugged: reported, and CLOCK NOW says so", seen.size() == 1 && !seen[0].plugged && gone.find("NOT CONNECTED: BENCH SYNTH") != std::string::npos);

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
