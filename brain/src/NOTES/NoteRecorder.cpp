#include "NoteRecorder.hpp"

#include "CORE/Parameters.hpp"
#include "StepSeq.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

/// @file NoteRecorder.cpp
/// @brief Recording notes into the sequencers: see NoteRecorder.hpp.

namespace rec {

Recorder& Recorder::get()
{
    static Recorder one;
    return one;
}

double Recorder::now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void Recorder::arm(const std::string& owner, Mode mode)
{
    if (mode == off && owner != armed) return;
    if (owner != armed || mode == off) {
        at = 0;
        lastStep = -1;
        first = owner != armed ? 0 : first;
    }
    armed = mode == off ? std::string() : owner;
    how = mode;
    ready = false;
    queue.clear();
    take.clear();
    lastTake.clear();
    down.clear();
    voice.fill(Voice{});
    waiting.clear();
    early.clear();
    heardStep = -1;
    interval = 0.0;
    seen = now();
}

void Recorder::push(const Event& e)
{
    if (how == off) return;
    if (queue.size() < 1024) queue.push_back(e);
}

void Recorder::idle(double now)
{
    if (how != off && now - seen > 0.6) arm(armed, off);
}

int Recorder::voices(const Target& target) const
{
    if (wanted == poly && target.chords() > 2) return std::min(target.chords(), most);
    return duo() && target.lanes() > 1 ? 2 : 1;
}

int Recorder::laneOf(const Target& target, int v) const
{
    if (voices(target) > 2) return v;   // polyphonic: a voice is only which of the notes held it is
    const int lanes = std::max(1, target.lanes());
    const int from = voices(target) == 2 ? std::min(first, lanes - 2) : std::min(first, lanes - 1);
    return std::clamp(from + v, 0, lanes - 1);
}

double Recorder::secondsAStep(const Target& target) const { return target.exact() ? target.stepSeconds() : interval; }

int Recorder::nearest(const Target& target, double time, double now) const
{
    const int n = std::max(1, target.steps());
    if (target.exact()) {
        const double h = target.heard(), len = target.stepSeconds();
        if (h < 0.0 || len <= 0.0) return -1;
        const long long s = std::llround(h - (now - time) / len);
        return static_cast<int>(((s % n) + n) % n);
    }
    if (heardStep < 0) return -1;
    // past the middle of the step, by the length the last ones had: it was meant for the next
    if (interval > 0.0 && time - heardAt > interval * 0.5) return target.after(heardStep);
    return heardStep;
}

void Recorder::run(const std::string& owner, Target& target, double now)
{
    if (owner != armed || how == off) return;
    seen = now;
    target.setPoly(voices(target) > 2);
    if (!ready) {
        target.prepare(how, laneOf(target, 0), voices(target) >= 2);
        ready = true;
    }
    if (!target.exact()) {
        const int h = static_cast<int>(target.heard());
        if (h != heardStep) {
            if (heardStep >= 0 && h >= 0 && now - heardAt < 8.0) {   // a step's length: smoothed, the frames are coarse
                const double d = now - heardAt;
                interval = interval > 0.0 && std::fabs(d - interval) < interval * 0.6 ? interval * 0.7 + d * 0.3 : d;
            }
            heardStep = h;
            heardAt = now;
        }
    }
    at = std::clamp(at, 0, std::max(0, target.steps() - 1));
    std::vector<Event> events;
    events.swap(queue);
    if (how == live && !early.empty()) {
        const double h = target.heard();
        if (h >= 0.0) {   // it has started: what was struck for it is on this step
            for (Event e : early) {
                e.at = std::max(e.at, now);
                e.on ? liveOn(target, e, now, static_cast<int>(h)) : liveOff(target, e, now);
            }
            early.clear();
        } else if (now - earlyAt > 2.0) {
            early.clear();   // it did not start
        }
    }
    for (const Event& e : events) {
        if (how == step) {
            e.on ? stepOn(target, e) : stepOff(target, e);
        } else if (target.heard() < 0.0) {   // it stands: the first key starts it
            if (early.empty()) {
                if (!e.on || !start) continue;
                earlyAt = now;
                start();
            }
            early.push_back(e);
        } else {
            e.on ? liveOn(target, e, now, nearest(target, e.at, now)) : liveOff(target, e, now);
        }
    }
    if (how == live && target.lengths()) {   // a note held grows as it is held
        const double len = secondsAStep(target);
        for (int v = 0; v < voices(target); ++v) {
            const Voice& o = voice[static_cast<std::size_t>(v)];
            if (o.held && o.step >= 0 && len > 0.0)
                stretch(target, laneOf(target, v), o.step, std::max(1, static_cast<int>(std::lround((now - o.from) / len))));
        }
    }
    flush(target, now);
}

// ---------------------------------------------------------------- step by step

void Recorder::writeTake(Target& target)
{
    // the lowest to the first lane, the highest to the second
    std::vector<Event> notes = take;
    std::sort(notes.begin(), notes.end(), [](const Event& a, const Event& b) { return a.note < b.note; });
    if (notes.empty()) return;
    if (voices(target) > 2) {   // a chord, in place of what was there
        if (take.size() == 1) target.rest(0, at);
        for (std::size_t k = 0; k < take.size(); ++k) target.write(static_cast<int>(k), at, take[k].note, take[k].velocity);
        return;
    }
    if (voices(target) == 1) {
        const Event& e = take.back();
        target.write(laneOf(target, 0), at, e.note, e.velocity);
        return;
    }
    target.write(laneOf(target, 0), at, notes.front().note, notes.front().velocity);
    if (notes.size() > 1) target.write(laneOf(target, 1), at, notes.back().note, notes.back().velocity);
    else if (target.sharedGate()) target.write(laneOf(target, 1), at, notes.front().note, notes.front().velocity);
    else target.rest(laneOf(target, 1), at);
}

void Recorder::stepOn(Target& target, const Event& e)
{
    const std::size_t most = static_cast<std::size_t>(voices(target));
    if (take.size() >= most) {   // played over the notes before: the next step
        lastTake = take;
        lastStep = at;
        lastLength = 1;
        take.clear();
        at = target.after(at);
    }
    if (std::find(down.begin(), down.end(), e.note) == down.end()) down.push_back(e.note);
    take.push_back(e);
    writeTake(target);
}

void Recorder::stepOff(Target& target, const Event& e)
{
    down.erase(std::remove(down.begin(), down.end(), e.note), down.end());
    if (!down.empty() || take.empty()) return;
    lastTake = take;   // all the keys up: on to the next
    lastStep = at;
    lastLength = 1;
    take.clear();
    at = target.after(at);
}

void Recorder::rest(Target& target)
{
    for (int v = 0; v < voices(target); ++v) target.rest(laneOf(target, v), at);
    take.clear();
    lastStep = -1;
    at = target.after(at);
}

void Recorder::tie(Target& target)
{
    if (lastStep < 0 || lastTake.empty()) return;
    if (target.lengths()) {
        ++lastLength;
        for (int v = 0; v < voices(target); ++v) target.setLength(laneOf(target, v), lastStep, lastLength);
    } else {   // no lengths: the same notes again
        take = lastTake;
        writeTake(target);
        take.clear();
    }
    at = target.after(at);
}

void Recorder::back(Target& target)
{
    const int n = std::max(1, target.steps());
    take.clear();
    lastStep = -1;
    at = (at + n - 1) % n;
}

void Recorder::clear(Target& target)
{
    target.clear(laneOf(target, 0), voices(target) >= 2);
    at = 0;
    lastStep = -1;
    take.clear();
    waiting.clear();
}

// ---------------------------------------------------------------- in realtime

void Recorder::liveOn(Target& target, const Event& e, double now, int s)
{
    if (s < 0) return;   // nothing to record into yet
    if (voices(target) > 2) {   // polyphonic: any voice with nothing on this step
        Voice* free = nullptr;
        for (Voice& o : voice)
            if (!o.held && o.step != s) { free = &o; break; }
        if (!free) free = &*std::min_element(voice.begin(), voice.end(), [](const Voice& a, const Voice& b) { return a.from < b.from; });
        *free = {e.note, s, e.velocity, true, e.at};
        put(target, static_cast<int>(free - voice.data()), s, e.note, e.velocity);
        return;
    }
    int v = 0;
    if (voices(target) == 2) {   // the voice that is free; both busy: the one struck first
        const bool busy0 = voice[0].held || (voice[0].step == s && now - voice[0].from < 2.0 * std::max(0.05, secondsAStep(target)));
        if (busy0) v = voice[1].held && voice[0].from < voice[1].from ? 0 : 1;
    }
    Voice& o = voice[static_cast<std::size_t>(v)];
    o = {e.note, s, e.velocity, true, e.at};
    const Voice& other = voice[static_cast<std::size_t>(1 - v)];
    if (v == 1 && other.step == s && other.held && other.note > o.note) {   // struck together: the lower first
        std::swap(voice[0], voice[1]);
        put(target, laneOf(target, 0), s, voice[0].note, voice[0].velocity);
        put(target, laneOf(target, 1), s, voice[1].note, voice[1].velocity);
        return;
    }
    put(target, laneOf(target, v), s, o.note, o.velocity);
    if (voices(target) == 2 && target.sharedGate() && !(other.held && other.step == s)) {
        // one gate for both: the other voice goes on with its note while it is held, else it doubles this one
        const bool on = other.held && other.note >= 0;
        put(target, laneOf(target, 1 - v), s, on ? other.note : o.note, on ? other.velocity : o.velocity);
    }
}

void Recorder::liveOff(Target& target, const Event& e, double now)
{
    (void)now;
    const double len = secondsAStep(target);
    for (int v = 0; v < voices(target); ++v) {
        Voice& o = voice[static_cast<std::size_t>(v)];
        if (!o.held || o.note != e.note) continue;
        o.held = false;
        if (target.lengths() && o.step >= 0 && len > 0.0)
            stretch(target, laneOf(target, v), o.step, std::max(1, static_cast<int>(std::lround((e.at - o.from) / len))));
    }
}

void Recorder::put(Target&, int lane, int st, int note, int velocity)
{
    waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [&](const Waiting& w) { return w.lane == lane && w.step == st; }), waiting.end());
    waiting.push_back({lane, st, note, velocity, 1, seen});
}

void Recorder::stretch(Target& target, int lane, int st, int length)
{
    for (Waiting& w : waiting)
        if (w.lane == lane && w.step == st) {
            w.length = length;
            return;
        }
    target.setLength(lane, st, length);
}

void Recorder::flush(Target& target, double now)
{
    if (waiting.empty()) return;
    const double h = target.heard();
    const double most = std::max(0.1, 1.5 * secondsAStep(target));
    std::vector<Waiting> left;
    for (const Waiting& w : waiting) {
        if (h >= 0.0 && static_cast<int>(h) != w.step && now - w.since < most) {
            left.push_back(w);
            continue;
        }
        target.write(w.lane, w.step, w.note, w.velocity);
        if (target.lengths() && w.length > 1) target.setLength(w.lane, w.step, w.length);
    }
    waiting.swap(left);
}

// ---------------------------------------------------------------- the synths' step sequencer

namespace {
constexpr float octaves[3] = {1.0f, 2.0f, 5.0f};
constexpr int shiftOctave[3] = {12, 0, -12};
}  // namespace

StepSeqTarget::StepSeqTarget(std::function<Parameter*(int)> c, std::function<int()> s, int b, int sec)
    : control(std::move(c)), shown(std::move(s)), base(b), second(sec)
{
}

int StepSeqTarget::get(int c) const
{
    const Parameter* p = control(c);
    return p ? p->intValue() : 0;
}

void StepSeqTarget::set(int c, float v)
{
    if (Parameter* p = control(c)) p->set(v);
}

int StepSeqTarget::steps() const { return std::clamp(get(StepSeq::length) + 1, 1, StepSeq::steps); }

int StepSeqTarget::pageOf(int lane) const
{
    const int want = lane == 1 ? second : 1;
    for (int pg = 0; pg < StepSeq::pages; ++pg)
        if (get(StepSeq::dest + pg) == want) return pg;
    return -1;
}

std::string StepSeqTarget::laneName(int lane) const { return lane == 0 ? "PITCH 1" : "PITCH 2"; }

int StepSeqTarget::after(int st) const
{
    const int n = steps(), by = get(StepSeq::dir) == 1 ? n - 1 : 1;
    for (int k = 0, s = st; k < n; ++k) {
        s = (s + by) % n;
        if (get(StepSeq::gates + s) != 0) return s;   // a SKIP is passed over
    }
    return (st + by) % n;
}

int StepSeqTarget::noteAt(int page, int st) const
{
    const Parameter* k = control(StepSeq::knob(page, st));
    const Parameter* a = control(StepSeq::amount + page);
    const float semis = (a ? a->value() * 2.0f - 1.0f : 1.0f) * (k ? k->value() : 0.0f) * octaves[std::clamp(get(StepSeq::range), 0, 2)] * 12.0f;
    return base + static_cast<int>(std::lround(semis)) + shiftOctave[std::clamp(get(StepSeq::transpose), 0, 2)];
}

int StepSeqTarget::takePage(int lane)
{
    if (const int pg = pageOf(lane); pg >= 0) return pg;
    // one that is OFF, else the last that does not play the other voice
    int pick = -1;
    for (int pg = StepSeq::pages - 1; pg >= 0; --pg)
        if (get(StepSeq::dest + pg) == 0) pick = pg;
    for (int pg = StepSeq::pages - 1; pg >= 0 && pick < 0; --pg)
        if (pg != pageOf(1 - lane)) pick = pg;
    set(StepSeq::dest + pick, static_cast<float>(lane == 1 ? second : 1));
    set(StepSeq::amount + pick, 1.0f);
    return pick;
}

void StepSeqTarget::prepare(Mode mode, int lane, bool duo)
{
    // the pages, and one of each pitch only: two would add up
    int pages[2] = {-1, -1};
    if (lane == 0 || duo) pages[0] = takePage(0);
    if ((lane == 1 || duo) && second > 0) pages[1] = takePage(1);
    for (int pg = 0; pg < StepSeq::pages; ++pg)
        for (int l = 0; l < 2; ++l)
            if (pages[l] >= 0 && pg != pages[l] && get(StepSeq::dest + pg) == (l == 1 ? second : 1)) set(StepSeq::dest + pg, 0.0f);
    // room for any note: every page on a pitch read as it plays, then written again so it plays the same
    std::array<std::array<int, StepSeq::steps>, StepSeq::pages> kept{};
    std::array<bool, StepSeq::pages> pitched{};
    for (int pg = 0; pg < StepSeq::pages; ++pg) {
        const int d = get(StepSeq::dest + pg);
        pitched[static_cast<std::size_t>(pg)] = d == 1 || (second > 0 && d == second);
        for (int st = 0; st < StepSeq::steps; ++st) kept[static_cast<std::size_t>(pg)][static_cast<std::size_t>(st)] = noteAt(pg, st);
    }
    set(StepSeq::range, 2.0f);       // 5 OCT
    set(StepSeq::transpose, 2.0f);   // -1 OCT
    set(StepSeq::quant, 1.0f);       // SEMI
    for (int pg = 0; pg < StepSeq::pages; ++pg) {
        if (!pitched[static_cast<std::size_t>(pg)]) continue;
        set(StepSeq::amount + pg, 1.0f);
        for (int st = 0; st < StepSeq::steps; ++st) {
            int n = kept[static_cast<std::size_t>(pg)][static_cast<std::size_t>(st)] - (base - 12);
            while (n < 0) n += 12;
            while (n > 60) n -= 12;
            set(StepSeq::knob(pg, st), static_cast<float>(n) / 60.0f);
        }
    }
    if (mode == live) set(StepSeq::run, 1.0f);   // in realtime it has to be going round
}

void StepSeqTarget::write(int lane, int st, int note, int)
{
    if (st < 0 || st >= StepSeq::steps) return;
    const int pg = takePage(lane);
    int n = note - (base - 12);
    while (n < 0) n += 12;
    while (n > 60) n -= 12;
    set(StepSeq::knob(pg, st), static_cast<float>(n) / 60.0f);
    set(StepSeq::gates + st, 2.0f);   // ON
}

void StepSeqTarget::rest(int, int st)
{
    if (st >= 0 && st < StepSeq::steps) set(StepSeq::gates + st, 1.0f);   // OFF
}

void StepSeqTarget::clear(int, bool)
{
    for (int st = 0; st < StepSeq::steps; ++st) set(StepSeq::gates + st, 1.0f);
}

// ---------------------------------------------------------------- the piano roll

std::array<RollTarget::Kept, Recorder::most> RollTarget::kept{};

RollTarget::RollTarget(SynthPattern& r, std::function<double()> pos, double spt, bool duo)
    : roll(r), position(std::move(pos)), secondsPerTick(spt), duophonic(duo)
{
}

int RollTarget::steps() const { return std::max(1, roll.length()); }

double RollTarget::heard() const
{
    const double tick = position();
    if (tick < 0.0) return -1.0;
    return std::fmod(tick / roll.ticksPerStep(), static_cast<double>(steps()));
}

double RollTarget::stepSeconds() const { return secondsPerTick * roll.ticksPerStep(); }

void RollTarget::write(int lane, int st, int note, int velocity)
{
    if (poly) {   // with what is there
        roll.add(st, note, 1, velocity);
        kept[static_cast<std::size_t>(std::clamp(lane, 0, Recorder::most - 1))] = {st, note};
        return;
    }
    Kept& mine = kept[static_cast<std::size_t>(std::clamp(lane, 0, 1))];
    if (mine.step == st && mine.pitch != note) roll.removeAt(st, mine.pitch);   // played again: in its place
    // two voices at most: what was there goes, but the other lane's; one held into the step ends here
    const Kept other = kept[static_cast<std::size_t>(1 - std::clamp(lane, 0, 1))];
    clearStep(st, [&](const SynthPattern::Note& n) { return n.start() == other.step && n.pitch == other.pitch && other.pitch != note; });
    roll.add(st, note, 1, velocity);
    mine = {st, note};
}

void RollTarget::setLength(int lane, int st, int length)
{
    const Kept& mine = kept[static_cast<std::size_t>(std::clamp(lane, 0, Recorder::most - 1))];
    if (mine.step != st) return;
    const int at = roll.findAt(st, mine.pitch);
    if (at < 0) return;
    // up to the next note on its pitch, and to the roll's end
    int most = steps() - st;
    for (const SynthPattern::Note& n : roll.notes())
        if (n.pitch == mine.pitch && n.start() > st) most = std::min(most, n.start() - st);
    roll.setNoteLength(at, std::clamp(length, 1, std::max(1, most)));
}

void RollTarget::clearStep(int st, const std::function<bool(const SynthPattern::Note&)>& keep)
{
    for (int i = static_cast<int>(roll.notes().size()) - 1; i >= 0; --i) {
        const SynthPattern::Note& n = roll.notes()[static_cast<std::size_t>(i)];
        if (st < n.start() || st >= n.end() || keep(n)) continue;
        if (n.start() == st || n.glides()) roll.removeAt(i);
        else roll.setNoteLength(i, st - n.start());
    }
}

void RollTarget::rest(int, int st)
{
    clearStep(st, [](const SynthPattern::Note&) { return false; });
}

void RollTarget::clear(int, bool)
{
    roll.clear();
    kept = {};
}

}  // namespace rec
