// The TON4BLE page's clips: started on the line, sets, what follows them, sources held back, curves, songs, the session.
#include "TON4BLE/Ton4ble.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

static int failures = 0;
static void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}

constexpr double rate = 48000.0;
using T = Ton4ble;

/// The instrument: a transport at 120, what is played on it by the frame.
struct Desk : T::Ports {
    struct E { bool on; std::string to; int note; double tick; };
    std::vector<E> list;
    std::multiset<std::string> open;
    int doubled = 0, starts = 0, late = 0;
    double knob = 0.3, knobMost = 0.0;
    int turns = 0;
    TransportLine::Snapshot line{false, 0, 0.0, 120.0, rate};
    std::int64_t frame = 4800;
    T t;
    Desk() { t.connect(*this); }
    static std::string name(const T::Target& to, int note) { return to.save() + "/" + std::to_string(note); }
    void on(const T::Target& to, int note, int, std::uint64_t f) override
    {
        if (open.count(name(to, note))) ++doubled;
        open.insert(name(to, note));
        if (static_cast<std::int64_t>(f) < frame) ++late;
        list.push_back({true, to.save(), note, line.tickAt(static_cast<double>(f))});
    }
    void off(const T::Target& to, int note, std::uint64_t f) override
    {
        if (const auto it = open.find(name(to, note)); it != open.end()) open.erase(it);
        list.push_back({false, to.save(), note, line.tickAt(static_cast<double>(f ? static_cast<std::int64_t>(f) : frame))});
    }
    void turn(const std::string&, float v) override { knob = v, knobMost = std::max(knobMost, knob), ++turns; }
    std::optional<float> stands(const std::string& key) override { return key.rfind("cc:", 0) == 0 ? std::nullopt : std::optional<float>(static_cast<float>(knob)); }
    void putBack(const std::string&, float v) override { knob = v; }
    void start() override { ++starts, play(); }
    void play() { line = {true, frame, 0.0, 120.0, rate}; }
    void halt() { line.running = false, line.anchorTick = 0.0, line.anchorFrame = frame; }
    double tick() const { return line.tickAt(frame); }
    /// Frames of the screen up to a tick, each a little uneven.
    void to(double tick)
    {
        for (int k = 0; this->tick() < tick; ++k) {
            t.pump(frame, frame + 2880, line);
            frame += 700 + k % 3 * 90;
        }
    }
    void frames(int n) { for (int k = 0; k < n; ++k) t.pump(frame, frame + 2880, line), frame += 800; }
    std::vector<double> ons(const std::string& to, int note = -1) const
    {
        std::vector<double> out;
        for (const E& e : list)
            if (e.on && e.to == to && (note < 0 || e.note == note)) out.push_back(e.tick);
        return out;
    }
};
static T::Target engine(int n) { T::Target t; t.where = T::Target::engine, t.number = n; return t; }
/// Four quarter notes in a bar of sixteenths, or @p length steps with one at each fourth.
static T::Clip& beat(T& t, int c, int r, int target, int pitch, int length = 16)
{
    T::Clip& k = t.make(c, r, T::notes);
    k.to = engine(target), k.seq.length = length;
    for (int s = 0; s < length; s += 4) k.seq.put(s, pitch, 2, 100);
    return k;
}
static bool near(double a, double b) { return std::fabs(a - b) < 0.02; }
static bool grid(const std::vector<double>& v, double from, double step)
{
    for (std::size_t i = 0; i < v.size(); ++i)
        if (!near(v[i], from + step * static_cast<double>(i))) return false;
    return !v.empty();
}

int main()
{
    {   // started from standing; the next one on the bar
        Desk d;
        beat(d.t, 0, 0, 33, 60), beat(d.t, 0, 1, 34, 72);
        d.frames(3);
        check(d.list.empty() && d.t.state(0, 0) == T::idle, "nothing started, nothing heard");
        d.t.press(0, 0);
        check(d.starts == 1 && d.t.state(0, 0) == T::waiting, "a clip starts the transport");
        d.to(100);
        check(d.t.state(0, 0) == T::playing && grid(d.ons("engine:33"), 0, 24) && d.ons("engine:33").size() == 5, "it plays from the transport's first tick");
        d.t.press(0, 1);
        check(d.t.state(0, 1) == T::waiting && d.t.state(0, 0) == T::ending, "the next waits, the one before is to end");
        d.to(300);
        check(d.ons("engine:33").size() == 8 && grid(d.ons("engine:34"), 192, 24), "they change on the bar, each with its own notes");
        check(d.t.playingRow(0) == 1 && d.t.state(0, 0) == T::idle, "one a column");
        d.t.press(0, 1);
        d.to(500);
        check(d.ons("engine:34").size() == 8 && d.open.empty() && d.t.playingRow(0) == -1, "its button again: it stops at the next bar, nothing hangs");
        check(d.doubled == 0 && d.late == 0, "no note twice, none late");
    }
    {   // a clip starts at its first step wherever the line is; its notes end with it
        Desk d;
        d.t.quant = 1;   // a beat
        T::Clip& k = d.t.make(2, 3, T::notes);
        k.to = engine(33), k.seq.length = 16, k.seq.put(0, 60, 16, 100);
        d.play(), d.to(30);
        d.t.launch(2, 3);
        d.to(60);
        check(near(d.ons("engine:33").at(0), 48), "on the next beat, its first step");
        d.t.stop(2);
        d.to(100);
        double end = 0;
        for (const Desk::E& e : d.list) if (!e.on) end = e.tick;
        check(d.open.empty() && end > 71.8 && end <= 72.0, "stopped in the middle of a note: it ends on the beat");
        d.t.press(2, 3), d.t.press(2, 3);
        d.to(200);
        check(d.ons("engine:33").size() == 1, "started and at once let be: it does not play");
    }
    {   // a set
        Desk d;
        beat(d.t, 0, 0, 33, 60), beat(d.t, 1, 0, 34, 61), beat(d.t, 2, 1, 35, 62), beat(d.t, 0, 1, 36, 63);
        d.t.launchSet(0), d.to(50), d.t.launchSet(1), d.to(150);
        check(d.t.playingRow(0) == 1 && d.t.playingRow(1) == -1 && d.t.playingRow(2) == 1, "a set: its clips, and silence where it has none");
        d.t.emptyStops = false;
        d.t.launchSet(0), d.to(250);
        check(d.t.playingRow(0) == 0 && d.t.playingRow(1) == 0 && d.t.playingRow(2) == 1, "or what is not in it plays on");
        const auto a = d.ons("engine:33"), b = d.ons("engine:34");
        check(a == b, "together to the frame");
        d.halt(), d.frames(2);
        check(d.open.empty() && d.t.state(0, 0) == T::waiting, "the transport stops: silence, the clips ready");
        d.list.clear();
        d.play(), d.to(60);
        check(grid(d.ons("engine:33"), 0, 24) && d.ons("engine:35").size() == d.ons("engine:33").size(), "and all of them from the top");
    }
    {   // what comes after
        Desk d;
        beat(d.t, 0, 0, 33, 60).then = T::next, d.t.clip(0, 0)->times = 2;
        beat(d.t, 0, 1, 34, 60, 8).then = T::next;
        beat(d.t, 0, 2, 35, 60).then = T::next;
        beat(d.t, 1, 0, 36, 60).then = T::once;
        d.t.launchSet(0), d.to(330);
        check(d.ons("engine:33").size() == 8 && grid(d.ons("engine:34"), 192, 24) && d.ons("engine:34").size() == 2 && near(d.ons("engine:35").at(0), 240), "twice through, then the next, then the one after");
        d.to(400);
        check(near(d.ons("engine:33").at(8), 336) && d.t.playingRow(0) == 0, "the last goes on to the first");
        check(d.ons("engine:36").size() == 4 && d.t.playingRow(1) == -1, "once, then silence");
        check(d.doubled == 0, "no note twice");
    }
    {   // an arpeggio
        Desk d;
        T::Clip& k = d.t.make(0, 0, T::arp);
        k.to = engine(40), k.octaves = 2;
        check(k.arpeggio() == std::vector<int>({60, 63, 67, 72, 75, 79}), "the chord over two octaves");
        d.t.launch(0, 0), d.to(95.5);
        bool right = true;
        int i = 0;
        for (const Desk::E& e : d.list) if (e.on) right = right && near(e.tick, 6.0 * i) && e.note == k.arpeggio()[static_cast<std::size_t>(i % 6)], ++i;
        check(right && i >= 16, "a sixteenth each, in order");
        for (const int m : {8, 9}) k.mode = m, d.to(d.tick() + 96);
        d.t.stop(0), d.to(d.tick() + 200);
        check(d.open.empty() && d.doubled == 0 && d.late == 0, "by chance too; nothing hangs");
        k.chord.clear(), d.t.launch(0, 0), d.to(d.tick() + 150);
        check(d.open.empty(), "without a chord it is silent");
    }
    {   // a curve
        Desk d;
        T::Clip& k = d.t.make(0, 0, T::curve);
        k.key = "param:chip.1.p3", k.low = 0.5f, k.high = 1.0f;
        d.play(), d.to(10);
        check(near(d.knob, 0.3) && !d.t.standing("chip.1.p3"), "not started: left alone");
        d.t.launch(0, 0), d.to(144);
        check(near(d.knob, 0.75) && d.t.standing("chip.1.p3") && near(*d.t.standing("chip.1.p3"), 0.3), "half way through the bar, half way up; the session has its own value");
        d.t.stop(0), d.to(200);
        check(near(d.knob, 0.3) && !d.t.standing("chip.1.p3") && d.knobMost > 0.98, "and back when it stops");
        d.t.launch(0, 0), d.to(300);
        k.key = "param:chip.1.p4";
        d.to(310);
        check(d.t.standing("chip.1.p4") && !d.t.standing("chip.1.p3"), "turned to another: the first is let go");
        d.halt(), d.frames(2);
        check(near(d.knob, 0.3), "the transport stops: back too");
    }
    {   // a source
        Desk d;
        check(d.t.passes("roll:1", 5), "a source without a clip is heard");
        d.t.make(3, 0, T::source).from = "roll:1";
        check(!d.t.passes("roll:1", 5) && d.t.passes("roll:2", 5), "with one it waits for it");
        d.play(), d.to(20), d.t.launch(3, 0), d.to(85);
        check(!d.t.passes("roll:1", 95.5) && d.t.passes("roll:1", 96), "heard from the bar on, asked ahead of time");
        d.to(150), d.t.stop(3);
        check(d.t.passes("roll:1", 191.5) && !d.t.passes("roll:1", 192), "to the bar it stops at");
        d.t.erase(3, 0);
        check(d.t.passes("roll:1", 192), "its clip taken away: heard again");
    }
    std::string session;
    {   // a song, recorded
        Desk d;
        beat(d.t, 0, 0, 33, 60), beat(d.t, 0, 1, 34, 72), beat(d.t, 1, 0, 35, 50);
        d.t.record();
        check(d.t.recording() && d.starts == 0, "waiting for the first clip");
        d.t.launch(0, 0), d.to(100), d.t.launch(1, 0), d.to(200), d.t.launch(0, 1), d.to(300), d.t.stop(1), d.to(400);
        d.t.record(), d.to(500);
        const T::Song& s = d.t.songList[0];
        check(!d.t.recording() && s.blocks.size() == 3 && near(s.length, 480), "three clips in five bars");
        const std::vector<T::Block> want = {{0, 0, 0, 288, 0}, {1, 0, 192, 384, 0}, {0, 1, 288, 480, 0}};
        check(s.blocks == want, "each from its bar to its end");
        d.t.stopAll(), d.to(700);
        std::vector<Desk::E> was;   // what was heard in its five bars
        for (const Desk::E& e : d.list) if (e.tick < 480.0) was.push_back(e);
        d.list.clear();
        d.t.playSong();
        d.to(768 + 480 + 100);
        const auto order = [](std::vector<Desk::E>& v) { std::sort(v.begin(), v.end(), [](const Desk::E& a, const Desk::E& b) { return std::fabs(a.tick - b.tick) > 0.02 ? a.tick < b.tick : a.to + (a.on ? "1" : "0") < b.to + (b.on ? "1" : "0"); }); };
        order(was), order(d.list);
        bool same = d.list.size() == was.size();
        for (std::size_t i = 0; same && i < was.size(); ++i) same = d.list[i].on == was[i].on && d.list[i].to == was[i].to && d.list[i].note == was[i].note && near(d.list[i].tick, was[i].tick + 768);
        check(same && !d.t.songPlaying() && d.open.empty(), "played back: the same, five bars, then silence");
        // round and round, and taken over by hand
        d.list.clear(), d.t.songLoops = true, d.t.playSong();
        const double from = std::ceil((d.tick() + 6) / 96) * 96;
        d.to(from + 480 + 200);
        check(near(d.ons("engine:33").at(12), from + 480), "again from its start without a gap");
        d.t.launch(1, 0);   // it is to come in at bar 2: by hand at 3
        d.to(from + 960 + 90);
        check(d.t.playingRow(0) == 0 && d.doubled == 0, "the hand has a column until the song's next clip there");
        d.t.stopSong(), d.to(d.tick() + 200);
        check(d.open.empty() && !d.t.songPlaying(), "stopped");
        d.list.clear(), d.t.songLoops = false, d.t.playSong(240);   // from the middle
        const double start = std::ceil((d.tick() + 6) / 96) * 96;
        d.to(start + 60);
        check(near(d.ons("engine:33").at(0), start) && near(d.ons("engine:33").at(1), start + 24) && near(d.ons("engine:34").at(0), start + 48), "from the middle of it, the clips where they are there");
        // edited
        T::Song e = s;
        d.t.placeBlock(e, {0, 1, 96, 192, 0});
        check(e.blocks.size() == 5 && e.blocks[0].to == 96 && e.blocks[1].from == 96, "one put into another: it makes room");
        bool rest = false;
        for (const T::Block& b : e.blocks) rest = rest || (b.from == 192 && b.to == 288 && b.offset == 192 && b.column == 0);
        check(rest, "and goes on after it where it would have been");
        d.t.placeBlock(e, {4, 0, 960, 1000, 0});
        check(near(e.length, 1056), "past the end: the song is longer");
        T::Clip& arp = d.t.make(5, 31, T::arp);
        arp.to.where = T::Target::kit, arp.to.name = "TR 909 50%", arp.scale = 5, arp.mode = 9;
        d.t.make(6, 2, T::curve).key = "cc:9:3:74";
        d.t.make(7, 2, T::source).from = "drums:MY KIT";
        d.t.quant = 1, d.t.emptyStops = false;
        session = d.t.capture();
    }
    {   // the session
        Desk d;
        d.t.apply("param x 1\n" + session + "ton4ble clip 99 1 kind=notes\nton4ble clip 9 9 kind=arp chord=1,900,x step=7/7 gate=99 to=engine:-4\nton4ble song 2 -4 junk\nton4ble\n");
        check(d.t.clip(8, 8) && d.t.clip(8, 8)->chord.front() == 1 && d.t.clip(8, 8)->to.where == T::Target::none && d.t.songList[1].blocks.empty(), "a damaged line: what can be read");
        d.t.erase(8, 8);
        check(d.t.capture() == session, "written and read back");
        check(d.t.clip(5, 31)->to.name == "TR 909 50%" && d.t.clip(7, 2)->from == "drums:MY KIT" && d.t.clip(6, 2)->key == "cc:9:3:74", "names with spaces too");
        d.t.apply("");
        check(d.t.capture().empty() && !d.t.rowUsed(0), "an empty one: no clips");
    }
    std::printf(failures ? "%d FAILED\n" : "all right\n", failures);
    return failures ? 1 : 0;
}
