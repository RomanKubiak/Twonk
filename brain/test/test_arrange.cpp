// The ARRANGE page's song: clips, events, sounds and curves along the transport, from any place, round and round, held back,
// written and read again.
#include "ARRANGE/Arrange.hpp"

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
constexpr double rate = 48000.0, bar = Arrange::bar;
using A = Arrange;

/// The instrument: a transport at 120, what is played on it by the tick.
struct Desk : A::Ports {
    struct E { char what; std::string to; int note; double tick; };
    struct S { A::Sound s; double tick, end = -1.0; };
    std::vector<E> list;
    std::multiset<std::string> open;
    std::vector<S> sounds;
    std::vector<std::string> told;
    int doubled = 0, late = 0, overs = 0;
    bool loaded = true;
    double knob = 0.3;
    TransportLine::Snapshot line{false, 0, 0.0, 120.0, rate};
    std::int64_t frame = 4800;
    A a;
    Desk() { a.connect(*this); a.turn(true); }
    double tickOf(std::uint64_t f) const { return line.tickAt(static_cast<double>(f ? static_cast<std::int64_t>(f) : frame)); }
    void on(const A::Target& to, int note, int, std::uint64_t f) override
    {
        const std::string k = to.save() + "/" + std::to_string(note);
        if (open.count(k)) ++doubled;
        open.insert(k);
        if (static_cast<std::int64_t>(f) < frame) ++late;
        list.push_back({'+', to.save(), note, tickOf(f)});
    }
    void off(const A::Target& to, int note, std::uint64_t f) override
    {
        if (const auto it = open.find(to.save() + "/" + std::to_string(note)); it != open.end()) open.erase(it);
        list.push_back({'-', to.save(), note, tickOf(f)});
    }
    void turn(const std::string&, float v) override { knob = static_cast<double>(v); }
    std::optional<float> stands(const std::string& key) override { return key.rfind("cc:", 0) == 0 ? std::nullopt : std::optional<float>(static_cast<float>(knob)); }
    void putBack(const std::string&, float v) override { knob = static_cast<double>(v); }
    void start() override {}
    void message(const A::Target& to, const std::vector<unsigned char>& b, std::uint64_t f) override { list.push_back({'m', to.save(), b[0] * 256 + (b.size() > 1 ? b[1] : 0), tickOf(f)}); }
    void clips(int what, int x, int y) override { told.push_back(std::to_string(what) + ":" + std::to_string(x) + ":" + std::to_string(y) + "@" + std::to_string(static_cast<int>(line.tickAt(frame) / bar))); }
    double seconds(const std::string&) override { return loaded ? 4.0 : 0.0; }   // two bars at 120
    bool play(const A::Sound& s) override { sounds.push_back({s, tickOf(s.frame)}); return true; }
    void stop(std::uint64_t key, std::uint64_t f) override { for (S& s : sounds) if (s.s.key == key) s.end = tickOf(f); }
    void ended() override { ++overs; }
    void play(double from = 0.0) { line = {true, frame + 480, from, 120.0, rate}; }
    void halt(bool stop = true) { line.anchorTick = stop ? 0.0 : line.tickAt(frame), line.running = false, line.anchorFrame = frame; a.pump(frame, frame, line, stop); }
    double tick() const { return line.tickAt(frame); }
    void to(double tick)
    {
        for (int k = 0; this->tick() < tick; ++k) a.pump(frame, frame + 2880, line, false), frame += 700 + k % 3 * 90;
    }
    std::vector<double> ons(int note = -1, char what = '+') const
    {
        std::vector<double> out;
        for (const E& e : list)
            if (e.what == what && (note < 0 || e.note == note)) out.push_back(e.tick);
        return out;
    }
    void forget() { list.clear(), sounds.clear(), told.clear(); }
};
static A::Target engine(int n) { A::Target t; t.where = A::Target::engine, t.number = n; return t; }
static bool near(double x, double y) { return std::fabs(x - y) < 0.02; }
static bool are(const std::vector<double>& v, std::vector<double> want)
{
    bool ok = v.size() == want.size();
    for (std::size_t i = 0; ok && i < v.size(); ++i) ok = near(v[i], want[i]);
    if (!ok) { std::printf("      got"); for (double x : v) std::printf(" %.2f", x); std::printf("\n"); }
    return ok;
}
/// A clip of a bar's content with a note on each of its beats, up from @p pitch.
static A::Clip beats(double from, double length, int pitch)
{
    A::Clip c;
    c.from = from, c.length = length, c.content = bar;
    for (int k = 0; k < 4; ++k) c.list.push_back({24.0 * k, 12.0, pitch + k, 100});
    return c;
}

int main()
{
    {
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        t.to = engine(5);
        d.a.place(t, beats(bar, 1.5 * bar, 60));
        d.play(), d.to(4 * bar);
        check(are(d.ons(), {96, 120, 144, 168, 192, 216}), "a clip's notes on their ticks, its content going round, up to its end");
        check(are(d.ons(-1, '-'), {107.95, 131.95, 155.95, 179.95, 203.95, 227.95}) && d.open.empty() && !d.doubled && !d.late, "each let go of after its length");
        check(d.overs > 0 && near(d.a.length(), 3 * bar), "the song ends with the bar its last clip ends in");

        d.halt(), d.forget();
        d.play(1.5 * bar), d.to(2.1 * bar);
        check(are(d.ons(), {144, 168, 192}), "from the middle: what comes after that place");
        check(near(d.a.heard(), d.a.songAt(d.tick() - 0.0)) || d.a.heard() > 2 * bar, "the place heard is the transport's");
        d.halt(false);
        check(d.open.empty(), "a pause lets go of everything");
        const double at = d.tick();
        d.forget(), d.play(at), d.to(at + 30);
        check(near(d.a.songAt(at + 20), at + 20), "on from a pause where it was");
    }
    {
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        t.to = engine(1);
        A::Clip c;
        c.from = 0.0, c.length = c.content = 4 * bar;
        c.list = {{0.0, 3 * bar, 40, 100}, {2.5 * bar, 12.0, 41, 100}};
        d.a.place(t, c);
        t.events = {{0.0, A::Event::controller, 7, 20, "", 0.0f}, {bar, A::Event::controller, 7, 90, "", 0.0f}, {bar, A::Event::program, 0, 5, "", 0.0f}, {3 * bar, A::Event::controller, 7, 10, "", 0.0f}};
        d.play(2 * bar), d.to(2.6 * bar);
        check(are(d.ons(40), {192}) && are(d.ons(41), {240}), "a long note under way at that place is struck there");
        check(are(d.ons(0xB007, 'm'), {192}) && are(d.ons(0xC005, 'm'), {192}), "the last controller and program before it are sent, once each");
    }
    {   // round and round
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        t.to = engine(1);
        d.a.place(t, beats(0.0, 4 * bar, 60));
        A::Clip held;
        held.from = 4 * bar, held.length = held.content = 2 * bar, held.list = {{0.0, 2 * bar, 30, 100}};
        d.a.place(t, held);
        d.a.cycle = true, d.a.cycleFrom = 4 * bar, d.a.cycleTo = 5 * bar;
        d.play(3.5 * bar), d.to(7.1 * bar);
        check(are(d.ons(30), {384, 480, 576, 672}) && are(d.ons(62), {336}), "the cycle: back without a gap, its note struck each time");
        check(d.ons(30, '-').size() == 3 && !d.doubled && !d.overs, "a note over its end is cut there, and the song does not end");
        check(near(d.a.songAt(7.0 * bar), 4 * bar) && near(d.a.songAt(7.0 * bar + 10), 4 * bar + 10), "songAt goes round with it");
        d.a.cycle = false;
        d.to(7.9 * bar), d.forget(), d.to(9.3 * bar);
        check(near(d.a.songAt(9.0 * bar), 6 * bar), "switched off it goes straight on");
    }
    {   // the cycle switched on under a sounding note does not cut it
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        t.to = engine(1);
        A::Clip c;
        c.length = c.content = 8 * bar, c.list = {{0.0, 3 * bar, 50, 100}};
        d.a.place(t, c);
        d.play(), d.to(bar);
        d.a.cycle = true, d.a.cycleFrom = 0.0, d.a.cycleTo = 4 * bar;
        d.to(2 * bar);
        d.a.cycleTo = 5 * bar;
        d.to(3.5 * bar);
        check(are(d.ons(50), {0}) && are(d.ons(50, '-'), {287.95}), "the cycle moved about while a note sounds: it sounds on");
    }
    {   // switched on while the transport runs
        Desk d;
        d.a.turn(false);
        A::Track& t = d.a.add(A::Track::instrument);
        t.to = engine(1);
        d.a.place(t, beats(2 * bar, bar, 60));
        d.a.cursor = 2 * bar;
        d.play(), d.to(3.4 * bar);
        check(d.list.empty() && d.a.passes("seq:poly.1", d.tick()), "LOOP: the song is silent, all else heard");
        d.a.turn(true), d.to(5.5 * bar);
        check(are(d.ons(), {384, 408, 432, 456}), "SONG, switched on: from the cursor at the next bar");
        d.a.turn(false);
        check(d.open.empty() && d.a.heard() < 0.0, "and off again");
    }
    {   // held back
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        A::Clip c;
        c.kind = A::Clip::pattern, c.key = "seq:poly.1", c.from = bar, c.length = bar;
        d.a.place(t, c);
        check(!d.a.willPass("seq:poly.1", 90.0) && d.a.willPass("seq:poly.1", 96.0), "known before it plays");
        d.play(), d.to(10.0);
        check(!d.a.passes("seq:poly.1", 90.0) && d.a.passes("seq:poly.1", 96.0) && d.a.passes("seq:poly.1", 191.0) && !d.a.passes("seq:poly.1", 192.0), "a sequencer is heard in its clips only");
        check(d.a.passes("seq:poly.2", 90.0) && d.a.holds(), "one without a clip plays on");
        d.a.othersRest = true;
        check(!d.a.passes("seq:poly.2", 90.0), "or rests, if the others are to");
        t.mute = true;
        check(!d.a.passes("seq:poly.1", 120.0), "a muted track holds it back");
    }
    {   // audio
        Desk d;
        A::Track& t = d.a.add(A::Track::audio);
        t.strip = 3;
        A::Clip c;
        c.kind = A::Clip::audio, c.key = "a.wav", c.from = bar, c.length = 1.5 * bar, c.gain = -6.0f;
        const unsigned id = d.a.place(t, c).id;
        d.play(), d.to(3 * bar);
        check(d.sounds.size() == 1 && near(d.sounds[0].tick, 96) && near(d.sounds[0].end, 240) && d.sounds[0].s.strip == 3 && near(static_cast<double>(d.sounds[0].s.gain), 0.501) && near(d.sounds[0].s.speed, 1.0), "a file from its clip's start to its end, as it was recorded");
        d.halt(), d.forget(), d.play(1.5 * bar), d.to(2 * bar);
        check(d.sounds.size() == 1 && near(d.sounds[0].s.into, 1.0), "from the middle of it: as far in");
        d.a.clip(id)->gain = 0.0f, d.to(2.1 * bar);
        check(d.sounds.size() == 2 && d.sounds[1].s.into > 1.99 && d.sounds[1].s.into < 2.1, "changed while it sounds it is taken up again at its place");
        d.halt(), d.forget();
        A::Clip& k = *d.a.clip(id);
        k.beats = 4.0, k.around = true, k.length = 2.5 * bar;   // a bar instead of two, and again
        d.play(), d.to(4 * bar);
        check(d.sounds.size() == 3 && near(d.sounds[1].tick, 192) && near(d.sounds[2].end, 336) && near(d.sounds[0].s.speed, 2.0), "fitted to its beats, and round");
        d.halt(), d.forget(), d.loaded = false, d.play(), d.to(1.25 * bar), d.loaded = true, d.to(1.5 * bar);
        check(d.sounds.size() == 1 && d.sounds[0].s.into > 1.0 && d.sounds[0].s.into < 1.15, "a file loaded late joins where it would be");
        d.halt(), d.forget();
        d.a.cycle = true, d.a.cycleFrom = bar, d.a.cycleTo = 2 * bar;
        d.play(bar), d.to(3.5 * bar);
        check(d.sounds.size() == 3 && near(d.sounds[0].end, 192) && near(d.sounds[1].tick, 192) && near(d.sounds[2].tick, 288), "round with the cycle, each time anew");
    }
    {   // cut, covered
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        d.a.place(t, beats(0.0, 4 * bar, 60));
        d.a.cut(t, 30.0);
        check(t.clips.size() == 2 && near(t.clips[1].from, 30) && near(t.clips[1].offset, 30) && near(t.clips[1].length, 354), "cut in two: the second goes on where the first ends");
        t.to = engine(1);
        d.play(), d.to(0.9 * bar);
        check(are(d.ons(), {0, 24, 48, 72}), "and sounds as before");
        d.a.place(t, beats(bar, bar, 40));
        check(t.clips.size() == 4 && near(t.clips[1].to(), bar) && near(t.clips[3].from, 2 * bar) && t.clips[3].id != t.clips[1].id, "one put on top takes its place only");
        A::Track& s = d.a.add(A::Track::audio);
        A::Clip c;
        c.kind = A::Clip::audio, c.key = "a", c.length = 2 * bar;
        d.a.place(s, c), d.a.cut(s, bar);
        check(near(s.clips[1].into, 2.0), "a sound cut goes on in its file");
    }
    {   // time put in, taken out, again
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        d.a.place(t, beats(0.0, 4 * bar, 60));
        t.events = {{2.5 * bar, A::Event::program, 0, 5, "", 0.0f}};
        d.a.song.markers = {{3 * bar, "B"}};
        d.a.insertTime(2 * bar, bar);
        check(t.clips.size() == 2 && near(t.clips[1].from, 3 * bar) && near(t.events[0].at, 3.5 * bar) && near(d.a.song.markers[0].at, 4 * bar), "a bar put in: the clip over it is cut, the rest later");
        d.a.removeTime(2 * bar, 3 * bar);
        check(near(t.clips[1].from, 2 * bar) && near(t.events[0].at, 2.5 * bar) && near(d.a.length(), 4 * bar), "and taken out again");
        d.a.repeat(2 * bar, 3 * bar);
        check(near(d.a.length(), 5 * bar) && t.events.size() == 2 && near(t.events[1].at, 3.5 * bar) && near(d.a.song.markers[0].at, 4 * bar), "a stretch repeated");
        A::Clip c = beats(2 * bar, bar, 60);
        const A::Clip longer = d.a.pulled(c, bar + 72.0), shorter = d.a.pulled(c, 2 * bar + 24.0);
        check(near(longer.from, 168) && near(longer.length, 120) && near(longer.offset, 72) && near(shorter.offset, 24) && near(shorter.to(), 3 * bar), "a clip's beginning pulled: its notes stay where they are");
    }
    {   // curves and single things
        Desk d;
        A::Track& t = d.a.add(A::Track::curve);
        t.key = "param:x";
        t.points = {{0.0, 0.0f, 0.0f, false}, {bar, 1.0f, 0.0f, true}, {2 * bar, 0.5f, 0.0f, false}};
        check(near(static_cast<double>(A::curveAt(t.points, 48)), 0.5) && near(static_cast<double>(A::curveAt(t.points, 150)), 1.0) && near(static_cast<double>(A::curveAt(t.points, 500)), 0.5), "a curve: straight, held, and as its last point after it");
        t.points[0].bent = 1.0f;
        check(A::curveAt(t.points, 48) < 0.1f, "bent: late");
        t.points[0].bent = 0.0f;
        A::Track& e = d.a.add(A::Track::instrument);
        e.to.where = A::Target::midi, e.to.number = 9;
        e.events = {{bar, A::Event::message, 0, 0, "F0 7E 7F 09 01 F7", 0.0f}, {bar, A::Event::set, 3, 0, "", 0.0f}, {1.5 * bar, A::Event::message, 0, 0, "90 3C", 0.0f}};
        d.play(), d.to(0.5 * bar);
        check(std::fabs(d.knob - 0.5) < 0.05 && d.a.standing("x") && near(static_cast<double>(*d.a.standing("x")), 0.3), "it turns the knob, whose own value is kept");
        d.to(1.6 * bar);
        check(are(d.ons(0xF07E, 'm'), {96}) && d.ons(-1, 'm').size() == 1, "a message on its tick; half a one is not sent");
        check(d.told.size() == 1 && d.told[0] == "6:3:0@1", "a set started");
        d.halt();
        check(near(d.knob, 0.3), "stopped: the knob is back");
        check(A::bytesOf("B0 07 40").size() == 3 && A::bytesOf("FA").size() == 1 && A::bytesOf("C0 01 02").empty() && A::bytesOf("F0 80 F7").empty(), "what a message is");
    }
    {   // solo and mute while it plays
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        t.to = engine(1);
        A::Clip c;
        c.length = c.content = 4 * bar, c.list = {{0.0, 4 * bar, 50, 100}};
        d.a.place(t, c);
        const unsigned first = t.id;
        d.a.add(A::Track::instrument);
        d.play(), d.to(bar);
        d.a.song.tracks[1].solo = true, d.to(1.1 * bar);
        check(d.open.empty() && !d.a.audible(*d.a.track(first)), "another soloed: its note ends");
    }
    {   // the session
        Desk d;
        A::Track& t = d.a.add(A::Track::instrument);
        t.to.where = A::Target::kit, t.to.name = "TR 909", t.draws = "drums:TR 909", t.mute = true;
        d.a.place(t, beats(0.0, 2 * bar, 36));
        A::Clip p;
        p.kind = A::Clip::pattern, p.key = "drums:TR 909", p.from = 2 * bar;
        d.a.place(t, p);
        t.events = {{10.5, A::Event::message, 1, 64, "F0 01 F7", 0.5f}};
        A::Track& s = d.a.add(A::Track::audio);
        A::Clip c;
        c.kind = A::Clip::audio, c.key = "@/loops/my take.wav", c.beats = 8, c.gain = -3.5f, c.fadeOut = 0.25f, c.around = true;
        d.a.place(s, c), s.strip = 2;
        A::Track& k = d.a.add(A::Track::curve);
        k.key = "param:transport.tempo", k.points = {{0, 0.25f, -0.5f, false}, {33.25, 1.0f, 0, true}};
        d.a.song.markers = {{bar, "DROP"}};
        d.a.cycle = true, d.a.cursor = bar, d.a.othersRest = true;
        const std::string was = d.a.capture();
        Desk o;
        o.a.apply("track 1\n" + was + "arrange clip kind=9 from=nan len=-3\narrange points x:y\nwhatever\n");
        o.a.song.tracks.back().clips.clear();
        check(o.a.capture() == was, "written and read again the same, rubbish left out");
        if (o.a.capture() != was) std::printf("%s---\n%s", was.c_str(), o.a.capture().c_str());
        o.a.apply("");
        check(o.a.capture().empty(), "an empty one says nothing");
    }
    std::printf("test_arrange: %s\n", failures ? "FAILED" : "all passed");
    return failures != 0;
}
