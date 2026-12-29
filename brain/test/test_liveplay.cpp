// A keyboard that drops off USB with keys down (LivePlay, MidiThru): a second program ("bench keys") stands in for it
// through ALSA's own sequencer. Whatever it held is let go: the notes where each began, the pedal, the bend. Needs
// /dev/snd/seq; skipped without it.
#include "MIDI/LivePlay.hpp"
#include "MIDI/MidiHub.hpp"
#include "MIDI/MidiPortWatch.hpp"
#include "MIDI/MidiThru.hpp"
#include "SESSION/Prefs.hpp"

#include <alsa/asoundlib.h>

#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using Bytes = std::vector<unsigned char>;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

struct Keys {
    snd_seq_t* seq = nullptr;
    int port = -1;
    bool open() { return snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, 0) >= 0 && snd_seq_set_client_name(seq, "bench keys") >= 0; }
    void plug() { port = snd_seq_create_simple_port(seq, "bench keys MIDI 1", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ, SND_SEQ_PORT_TYPE_MIDI_GENERIC); }
    void unplug() { snd_seq_delete_simple_port(seq, port); }
    void send(int status, int a, int b)
    {
        snd_seq_event_t e;
        snd_seq_ev_clear(&e);
        snd_seq_ev_set_source(&e, port), snd_seq_ev_set_subs(&e), snd_seq_ev_set_direct(&e);
        if (status == 0x90) snd_seq_ev_set_noteon(&e, 0, a, b);
        else if (status == 0x80) snd_seq_ev_set_noteoff(&e, 0, a, b);
        else if (status == 0xb0) snd_seq_ev_set_controller(&e, 0, a, b);
        else snd_seq_ev_set_pitchbend(&e, 0, (b << 7 | a) - 8192);
        snd_seq_event_output_direct(seq, &e);
        std::this_thread::sleep_for(3ms);
    }
    ~Keys() { if (seq) snd_seq_close(seq); }
};

int main()
{
    Keys keys;
    if (!keys.open()) {
        std::printf("no ALSA sequencer here: skipped\n");
        return 0;
    }
    Prefs prefs;
    MidiHub hub(prefs);
    std::mutex lock;
    std::vector<Bytes> poly, drone;
    hub.setInternal(MidiHub::polyOut, [&](const unsigned char* b, std::size_t n) { const std::lock_guard<std::mutex> g(lock); poly.emplace_back(b, b + n); });
    hub.setInternal(MidiHub::droneOut, [&](const unsigned char* b, std::size_t n) { const std::lock_guard<std::mutex> g(lock); drone.emplace_back(b, b + n); });
    const auto take = [&](std::vector<Bytes>& from) {
        std::this_thread::sleep_for(60ms);
        const std::lock_guard<std::mutex> g(lock);
        std::vector<Bytes> out;
        out.swap(from);
        return out;
    };
    MidiPortWatch watch;
    watch.poll();
    LivePlay live(hub, {});
    MidiThru thru(hub, prefs);
    const LivePlay::Route toPoly{LivePlay::Route::hub, MidiHub::polyOut, 0, 0}, toDrone{LivePlay::Route::hub, MidiHub::droneOut, 0, 0};
    live.setRoute(toPoly);
    // what the app does every frame
    const auto frame = [&] {
        for (const MidiPortWatch::Event& e : watch.poll())
            if (!e.plugged) thru.portGone(e.name), live.portGone(e.name);
    };
    std::vector<std::string> others;   // what else is plugged in here is left alone
    live.listen({}, {});
    others = live.ports();

    keys.plug();
    std::this_thread::sleep_for(50ms), frame();
    live.listen(others, {});
    keys.send(0x90, 48, 100), keys.send(0x90, 55, 90);
    ck("two keys: two notes", take(poly) == std::vector<Bytes>{{0x90, 48, 100}, {0x90, 55, 90}});
    keys.send(0xb0, 64, 127), keys.send(0xe0, 0, 96);
    live.setRoute(toDrone);   // another page
    keys.send(0x90, 60, 80);
    take(poly), take(drone);
    keys.unplug();
    std::this_thread::sleep_for(50ms), frame();
    ck("unplugged with them down: each ends where it began, pedal and bend too", take(poly) == std::vector<Bytes>{{0x80, 48, 0}, {0x80, 55, 0}, {0xb0, 64, 0}, {0xe0, 0, 64}});
    ck("... and the one on the other page there", take(drone) == std::vector<Bytes>{{0x80, 60, 0}});

    live.setRoute(toPoly);
    keys.plug();
    std::this_thread::sleep_for(50ms), frame();
    live.listen(others, {});
    keys.send(0x90, 50, 100), keys.send(0x80, 50, 0);
    ck("back again: it plays", take(poly) == std::vector<Bytes>{{0x90, 50, 100}, {0x80, 50, 0}});
    keys.unplug();
    std::this_thread::sleep_for(50ms), frame();
    ck("unplugged with nothing down: nothing is sent", take(poly).empty());

    // given to the ROUTING page while a key is down, then patched elsewhere, then unplugged
    keys.plug();
    std::this_thread::sleep_for(50ms), frame();
    live.listen(others, {});
    keys.send(0x90, 40, 100);
    take(poly);
    std::vector<std::string> all = others;
    all.push_back("bench keys MIDI 1");
    live.listen(all, {});
    ck("patched on ROUTING with a key down: that note ends", take(poly) == std::vector<Bytes>{{0x80, 40, 0}});
    thru.patch("bench keys MIDI 1", MidiHub::polyOut);
    keys.send(0x90, 41, 100);
    ck("through ROUTING", take(poly) == std::vector<Bytes>{{0x90, 41, 100}});
    thru.patch("bench keys MIDI 1", MidiHub::droneOut);
    keys.send(0x80, 41, 0), keys.send(0x90, 43, 100), keys.send(0xb0, 64, 100);
    ck("patched to another: the end goes where the start went", take(poly) == std::vector<Bytes>{{0x80, 41, 0}});
    take(drone);
    keys.unplug();
    std::this_thread::sleep_for(50ms), frame();
    ck("unplugged: the note and the pedal are let go", take(drone) == std::vector<Bytes>{{0x80, 43, 0}, {0xb0, 64, 0}});
    std::printf(fails ? "%d FAILED\n" : "test_liveplay: all good\n", fails);
    return fails != 0;
}
