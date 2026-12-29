// The MIDI clock against the transport: START at the anchor from the top; from mid-song SONG
// POSITION + CONTINUE on the next 16th, the ticks then on the transport's grid; STOP; and the
// clock carrying on while stopped. Needs ALSA (RtMidi): built and run on the core -
//   g++ -std=c++17 -D__LINUX_ALSA__ -I../src -I../src/CELLS -I../third_party/rtmidi test_midiclock.cpp ../src/MIDI/MidiHub.cpp \n//       ../src/SESSION/Prefs.cpp ../third_party/rtmidi/RtMidi.cpp -lasound -lpthread
#include "MIDI/MidiHub.hpp"
#include "SESSION/Prefs.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;
static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

struct Got { Clock::time_point at; std::vector<unsigned char> bytes; };
static std::mutex lock;
static std::vector<Got> got;

int main()
{
    Prefs prefs;
    MidiHub hub(prefs);
    hub.setInternal(MidiHub::droneOut, [](const unsigned char* b, std::size_t n) {
        std::lock_guard<std::mutex> g(lock);
        got.push_back({Clock::now(), std::vector<unsigned char>(b, b + n)});
    });
    hub.setClock(MidiHub::droneOut, true);
    const double bpm = 120.0, perTick = 60.0 / (bpm * 24.0);   // 20.8 ms

    // stopped: the clock runs on its own
    hub.setClockWhileStopped(true);
    hub.follow(false, false, bpm, 0.0, Clock::now());
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    int freeTicks = 0;
    {
        std::lock_guard<std::mutex> g(lock);
        for (const Got& x : got) freeTicks += x.bytes.size() == 1 && x.bytes[0] == 0xF8;
        got.clear();
    }
    std::printf("stopped, 300 ms: %d ticks (about %d expected)\n", freeTicks, static_cast<int>(0.3 / perTick));
    ck("the clock runs while stopped", freeTicks >= 12 && freeTicks <= 16);

    // from the top: START at the anchor, then tick 0 with it
    hub.setClockWhileStopped(false);
    const auto anchor = Clock::now() + std::chrono::milliseconds(100);
    hub.follow(true, false, bpm, 0.0, anchor);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    hub.follow(false, false, bpm, 0.0, anchor);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    {
        std::lock_guard<std::mutex> g(lock);
        const Got* start = nullptr;
        for (const Got& x : got) if (x.bytes[0] == 0xFA && !start) start = &x;
        const double late = start ? std::chrono::duration<double>(start->at - anchor).count() * 1000.0 : 999.0;
        std::printf("START %.2f ms after the anchor\n", late);
        ck("START from the top, at the anchor (within 3 ms)", start && std::fabs(late) < 3.0);
        bool stop = false;
        for (const Got& x : got) stop = stop || x.bytes[0] == 0xFC;
        ck("STOP when it stops", stop);
        got.clear();
    }

    // resumed at tick 13: SONG POSITION 3 (the 16th at tick 18), CONTINUE when tick 18 is heard
    const auto anchor2 = Clock::now() + std::chrono::milliseconds(100);
    hub.follow(true, true, bpm, 13.0, anchor2);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    hub.follow(false, false, bpm, 0.0, anchor2);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    {
        std::lock_guard<std::mutex> g(lock);
        int spp = -1;
        const Got* cont = nullptr;
        const Got* firstTick = nullptr;
        bool sppFirst = false;
        for (const Got& x : got) {
            if (x.bytes[0] == 0xF2 && x.bytes.size() == 3) { spp = x.bytes[1] | (x.bytes[2] << 7); sppFirst = !cont; }
            if (x.bytes[0] == 0xFB && !cont) cont = &x;
            if (x.bytes[0] == 0xF8 && cont && !firstTick) firstTick = &x;
        }
        const auto due = anchor2 + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(5.0 * perTick));
        const double late = cont ? std::chrono::duration<double>(cont->at - due).count() * 1000.0 : 999.0;
        std::printf("resume at tick 13: SONG POSITION %d, CONTINUE %.2f ms from tick 18's time\n", spp, late);
        ck("SONG POSITION 3 (tick 18), before the CONTINUE", spp == 3 && sppFirst);
        ck("CONTINUE when tick 18 is heard (within 3 ms)", cont && std::fabs(late) < 3.0);
        ck("the ticks go on with it", firstTick != nullptr);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
