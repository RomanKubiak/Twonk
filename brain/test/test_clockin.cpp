// SYNC: MIDI. A clock with jitter goes through the follower, and the app's own transport is kept to
// it a frame at a time: the tempo, the phase, START / CONTINUE / STOP, a tempo turned, a clock lost.
#include "TRANSPORT/ClockFollower.hpp"
#include "MIDI/MidiSync.hpp"
#include "TRANSPORT/Transport.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

using Time = ClockFollower::Time;
static Time at(double seconds) { return Time{} + std::chrono::duration_cast<Time::duration>(std::chrono::duration<double>(1000.0 + seconds)); }

/// A drum machine with a clock, and the app beside it: 60 frames a second, 25 ms of audio latency.
struct Bench {
    static constexpr double rate = 48000.0, latency = 0.025;
    ClockFollower follower;
    Transport transport;
    MidiSync sync;
    std::mt19937 random{7};
    double jitter = 0.001;          // seconds, one sigma
    double now = 0.0, nextTick = 0.0, bpm = 120.0, nextFrame = 0.0;
    double masterTick = -1.0;       // its position at the last tick, while it runs
    bool ticking = true, running = false;
    bool leads = false;
    double frameTime = 1.0 / 60.0;  // of the screen
    double began = -1.0;            // the tick the transport last started on
    bool wasPlaying = false;
    double worst = 0.0;             // |transport - master| in ms, while both run
    int tempoChanges = 0;
    double lastBpm = 0.0;

    Bench()
    {
        transport.setFrameSource([this] { return static_cast<std::int64_t>(now * rate); }, [] { return rate; });
        transport.update();
    }
    void send(std::initializer_list<unsigned char> m) { const std::vector<unsigned char> v(m); follower.message(v.data(), v.size(), at(now)); }
    void start() { send({0xFA}); running = true; masterTick = -1.0; }
    void resume(int sixteenth) { send({0xF2, static_cast<unsigned char>(sixteenth & 127), static_cast<unsigned char>(sixteenth >> 7)}); send({0xFB}); running = true; masterTick = sixteenth * 6.0 - 1.0; }
    void stop() { send({0xFC}); running = false; }
    /// ms the transport is ahead of the machine, as heard now
    double ahead() const
    {
        const double master = masterTick + (now - (nextTick - period())) / period();
        const double heard = transport.snapshot().tickAt((now - latency) * rate);
        return (heard - master) * period() * 1000.0;
    }
    double period() const { return 60.0 / (24.0 * bpm); }
    void run(double seconds)
    {
        std::normal_distribution<double> noise(0.0, 1.0);
        const double end = now + seconds;
        while (now < end) {
            if (ticking && nextTick <= nextFrame) {
                now = std::max(now, nextTick);
                const unsigned char f8 = 0xF8;
                follower.message(&f8, 1, at(nextTick + std::min(0.004, std::fabs(noise(random)) * jitter)));
                if (running) masterTick += 1.0;
                nextTick += period();
            } else {
                now = nextFrame;
                nextFrame += frameTime;
                transport.update();
                leads = sync.follow(transport, follower.line(at(now)), [](Time t) { return (std::chrono::duration<double>(t - at(0)).count() - latency) * rate; });
                if (transport.isPlaying() && !wasPlaying) began = transport.snapshot().anchorTick;
                wasPlaying = transport.isPlaying();
                if (transport.tempo() != lastBpm) ++tempoChanges, lastBpm = transport.tempo();
                if (running && transport.isPlaying()) worst = std::max(worst, std::fabs(ahead()));
            }
        }
    }
};

int main()
{
    {
        Bench b;
        b.bpm = 97.3;
        b.run(0.5);
        ck("half a second in: the tempo within 1 BPM", b.leads && std::fabs(b.transport.tempo() - 97.3) < 1.0);
        b.run(4.0);
        std::printf("  97.3 BPM is taken as %.2f\n", b.transport.tempo());
        ck("after four beats: within 0.1 BPM, not playing", std::fabs(b.transport.tempo() - 97.3) < 0.11 && !b.transport.isPlaying());
        b.tempoChanges = 0;
        b.run(60.0);
        std::printf("  %d tempo changes in a minute of a steady clock with 1 ms of jitter\n", b.tempoChanges);
        ck("a steady clock is a steady tempo", b.tempoChanges <= 3);

        b.start();
        b.run(0.05);
        ck("START: playing, from the top", b.transport.isPlaying() && b.transport.snapshot().tickAt(static_cast<std::int64_t>(b.now * Bench::rate)) < 4.0);
        b.run(1.0);
        b.worst = 0.0;
        b.run(60.0);
        std::printf("  a minute of playing: at most %.2f ms from the clock\n", b.worst);
        ck("... then within 2 ms of it for a minute", b.worst < 2.0);
        const double before = b.transport.snapshot().tickAt(static_cast<std::int64_t>(b.now * Bench::rate));
        b.stop();
        b.run(0.5);
        ck("STOP: paused, not rewound", b.transport.state() == Transport::State::paused && std::fabs(static_cast<double>(b.transport.tick()) - before) < 4.0);
        b.resume(33);
        b.run(1.5);
        b.worst = 0.0;
        b.run(3.0);
        ck("SONG POSITION + CONTINUE: from there, in time", b.transport.isPlaying() && b.worst < 2.0 && b.masterTick > 33 * 6);
        b.start();   // over again, with no STOP
        b.run(0.1);
        ck("START while playing: from the top again", b.transport.isPlaying() && b.transport.tick() < 10);
        b.run(2.0);
        b.worst = 0.0;
        b.run(5.0);
        ck("... in time", b.worst < 2.0);

        b.bpm = 131.0;   // turned, at once, while playing
        b.run(2.0);
        std::printf("  97.3 -> 131 BPM: %.2f after two seconds\n", b.transport.tempo());
        b.worst = 0.0;
        b.run(10.0);
        std::printf("  and at most %.2f ms off after that\n", b.worst);
        ck("the tempo turned: followed, and no tick lost", std::fabs(b.transport.tempo() - 131.0) < 0.11 && b.worst < 2.0);
        for (int i = 0; i < 200; ++i) b.bpm += 0.1, b.run(0.05);   // turned slowly: 20 BPM in ten seconds
        b.worst = 0.0;
        b.run(5.0);
        ck("... slowly too", std::fabs(b.transport.tempo() - b.bpm) < 0.11 && b.worst < 3.0);

        b.transport.stop();   // STOP pressed here
        b.run(1.0);
        ck("STOP pressed here holds while the clock runs", !b.transport.isPlaying());
        b.transport.play();   // PLAY pressed here
        b.run(1.0);
        b.worst = 0.0;
        b.run(2.0);
        ck("PLAY pressed here joins it where it is", b.transport.isPlaying() && b.worst < 2.0);

        b.ticking = false;    // the cable is pulled
        b.run(2.0);
        ck("the clock lost: playing on at the last tempo, which is free again", b.transport.isPlaying() && !b.leads && std::fabs(b.transport.tempo() - b.bpm) < 0.11);
        b.ticking = true;
        b.nextTick = b.now;
        b.running = false;    // where it is, nobody said
        const double held = b.transport.tempo();
        b.run(3.0);
        ck("back: followed again, playing on", b.leads && b.transport.isPlaying() && std::fabs(b.transport.tempo() - held) < 0.11);
    }
    {   // a machine that only ticks while it plays, and one with a bad cable driver
        Bench b;
        b.ticking = false;
        b.run(1.0);
        b.ticking = true;
        b.nextTick = b.now + 0.001;
        b.bpm = 90.0;
        b.start();
        b.run(2.5);
        b.worst = 0.0;
        b.run(10.0);
        std::printf("  a clock that begins with START: %.2f BPM, at most %.2f ms off\n", b.transport.tempo(), b.worst);
        ck("a clock that only ticks while playing", b.transport.isPlaying() && std::fabs(b.transport.tempo() - 90.0) < 0.11 && b.worst < 2.0);
        b.jitter = 0.003;
        b.run(4.0);
        b.worst = 0.0;
        b.run(30.0);
        std::printf("  with 3 ms of jitter: at most %.2f ms off\n", b.worst);
        ck("a rough one (3 ms): within 4 ms", b.worst < 4.0);
    }
    {   // a screen that draws seven frames a second
        Bench b;
        b.frameTime = 0.14;
        b.run(3.0);
        b.start();
        b.run(0.5);
        ck("a slow screen: START is still from the top", b.began == 0.0);
        b.run(1.0);
        b.worst = 0.0;
        b.run(5.0);
        ck("... and in time", b.worst < 2.0);
        b.stop();
        b.run(0.5);
        b.resume(7);
        b.run(0.5);
        ck("... CONTINUE from its own position", b.began == 42.0);
    }
    {   // a song played from here on a clock that never starts
        Bench b;
        b.run(3.0);
        b.transport.play();
        b.run(3.0);
        double off = 0.0;
        for (int i = 0; i < 300; ++i) {
            b.run(1.0 / 60.0);
            const double heard = b.transport.snapshot().tickAt((b.now - Bench::latency) * Bench::rate);
            const double phase = (b.now - (b.nextTick - b.period())) / b.period();
            double d = heard - phase;
            d -= std::round(d);
            off = std::max(off, std::fabs(d) * b.period() * 1000.0);
        }
        std::printf("  played here: at most %.2f ms from its ticks\n", off);
        ck("a clock that only ticks: PLAY here stays on its ticks", b.transport.isPlaying() && off < 2.0);
    }
    std::printf("\n%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
