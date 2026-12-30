#include "NoteSources.hpp"

#include "SEQ1601/Arp1601View.hpp"
#include "DARKTIME/DarkTime.hpp"
#include "DARKTIME/DarkTimeView.hpp"
#include "HIVE/HivePlayer.hpp"
#include "HIVE/HiveView.hpp"
#include "KeyStrip.hpp"
#include "NoteRecorder.hpp"
#include "CORE/Parameters.hpp"
#include "RecordStrip.hpp"
#include "SCHALTWERK/Schaltwerk.hpp"
#include "SCHALTWERK/SchaltwerkView.hpp"
#include "SeqCell.hpp"
#include "SeqRecord.hpp"
#include "UI/Theme.hpp"
#include "TRANSPORT/Transport.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <sstream>

/// @file NoteSources.cpp
/// @brief The sequencers of the NOTES page: the core's side of each, and all of them together.

const char* NoteSource::kindName(int kind)
{
    static constexpr const char* names[kindCount] = {"ROLL", "1601", "SCHALTWERK", "HIVE", "DARK TIME"};
    return kind >= 0 && kind < kindCount ? names[kind] : "";
}

const char* NoteSource::kindWord(int kind)
{
    static constexpr const char* words[kindCount] = {"roll", "1601", "schaltwerk", "hive", "darktime"};
    return kind >= 0 && kind < kindCount ? words[kind] : "";
}

const char* NoteSource::describe(int kind)
{
    static constexpr const char* texts[kindCount] = {
        "the piano roll of the odyssey voices", "ARP 1601: two rows of eight, three gate buses", "Doepfer Schaltwerk: eight trigger tracks, patterns, songs",
        "rhythm generators on octagons", "Doepfer Dark Time: two rows of eight, SKIP, STOP and JUMP"};
    return kind >= 0 && kind < kindCount ? texts[kind] : "";
}

std::string NoteSource::name() const { return kind == roll ? kindName(kind) : std::string(kindName(kind)) + " " + std::to_string(number); }

namespace {

/// @brief "| 60 62 - 64 |" a lane, @p at(lane, step) its note, under 0 a rest.
template <class F> std::string noteRows(int lanes, int steps, F at)
{
    std::string out = "|";
    for (int l = 0; l < lanes; ++l) {
        for (int s = 0; s < steps; ++s) {
            const int n = at(l, s);
            out += n < 0 ? " -" : " " + std::to_string(n);
        }
        out += " |";
    }
    return out;
}

class RollSource final : public NoteSource {
public:
    explicit RollSource(View& view) : NoteSource(roll, 1), view(view) {}
    void draw(ImVec2 pos, ImVec2 size) override { view.draw(pos, size); }
    View::LiveTarget liveTarget() const override { return view.liveTarget(); }

private:
    View& view;
};

/// @brief A sequencer that is a cell, with its keyboard row and, but for the HIVE, its recording row.
template <class T> class CellSource : public NoteSource {
public:
    template <class... A> CellSource(int kind, int number, const char* program, A... a) : NoteSource(kind, number), cell(program, a...)
    {
        if (std::getenv("TWONK_KEYS_DEMO")) cell.seq.keys.mode = KeyTrigger::latch;   // its row on (screenshots)
    }
    KeyTrigger* keys() override { return &cell.seq.keys; }
    int lanes() const override { return cell.seq.lanes(); }
    void begin(const SeqWindow& w) override
    {
        refresh();
        SeqWindow mine = w;
        mine.keys = pressed;
        pressed.clear();
        // recorded, it plays with the transport, not from the keys: they are the notes
        KeyTrigger& keys = cell.seq.keys;
        keysMode = keys.mode;
        if (keys.active() && rec::Recorder::get().mode(owner()) != rec::off) {
            keys.letGo();
            keys.mode = KeyTrigger::off;
        }
        cell.begin(mine);
    }
    void finish(std::int64_t deadlineNs, Seq1601::NoteSink& out) override
    {
        cell.finish(deadlineNs, out);
        cell.seq.keys.mode = keysMode;
    }
    void show(std::uint64_t frame) override { cell.seq.showUpTo(frame); }
    void silence(Seq1601::NoteSink& out) override { cell.silence(out); }
    const CellHost* host() const override { return cell.host.get(); }
    void restart() override { cell.host->restart(); }
    std::string status() const override
    {
        std::string lanes;
        for (int l = 0; l < cell.seq.lanes(); ++l) lanes += cell.seq.keys.pending(l) ? '?' : (cell.seq.keys.playing() >> l) & 1u ? '#' : '.';
        return "keys " + cell.seq.keys.save() + ", lanes " + lanes + ", " + std::to_string(cell.seq.keys.semitones()) + " semitones, holding " +
               std::to_string(cell.seq.holding.size()) + ", at tick " + std::to_string(cell.seq.nextTick) + ", stretches: its cell " + std::to_string(cell.played) +
               ", the core " + std::to_string(cell.playedHere) + ", notes " + written();
    }
    std::unique_ptr<CellHost> takeHost() override { return std::move(cell.host); }

    void draw(ImVec2 pos, ImVec2 size) override
    {
        const float pad = Theme::px(6.0f), h = widgets::keyStripHeight();
        float bottom = pos.y + size.y - pad;
        if (records()) {
            bottom -= widgets::recordStripHeight();
            recordRow(ImVec2(pos.x + pad, bottom), ImVec2(size.x - 2.0f * pad, widgets::recordStripHeight()));
            bottom -= pad;
        }
        bottom -= h;
        widgets::keyStrip(*this, ImVec2(pos.x + pad, bottom), ImVec2(size.x - 2.0f * pad, h));
        panel(pos, ImVec2(size.x, bottom - pad - pos.y));
    }

    /// @brief What the keyboard plays while its page is shown: it, or the engine it plays.
    View::LiveTarget liveTarget() const override
    {
        View::LiveTarget t;
        if (cell.seq.keys.active() && rec::Recorder::get().mode(owner()) == rec::off) {
            t.kind = View::LiveTarget::taken;
        } else if (const int target = plays(); target != Seq1601::off) {
            t.kind = View::LiveTarget::instrument;
            t.target = target;
        }
        return t;
    }

    void reset() override { cell.seq.keys = KeyTrigger{}; }
    std::vector<std::string> save() const override { return {"keys " + cell.seq.keys.save()}; }
    void load(const std::string& line) override
    {
        if (line.rfind("keys ", 0) == 0) cell.seq.keys.load(line.substr(5));
    }

protected:
    virtual void refresh() {}   ///< its settings, from where they are kept
    virtual void panel(ImVec2 pos, ImVec2 size) = 0;
    virtual int plays() const { return Seq1601::off; }
    virtual bool records() const { return true; }
    virtual void recordRow(ImVec2, ImVec2) {}
    SeqCell<T> cell;

private:
    int keysMode = KeyTrigger::off;   ///< its own, while it is recorded
};

class Source1601 final : public CellSource<Seq1601> {
public:
    Source1601(int number, Parameters& params) : CellSource(arp1601, number, "seq1601"), params(params), view(cell.seq, number)
    {
        // its outputs and gate buses: written every frame, read by the MOD matrix as sources, so
        // that a sequencer can drive any parameter of any engine
        static constexpr const char* names[5] = {"a", "b", "gate1", "gate2", "gate3"};
        const std::string title = "1601 " + std::to_string(number) + " ";
        for (int k = 0; k < 5; ++k) {
            const bool gate = k >= 2;
            const std::string id = "seq1601." + std::to_string(number) + "." + names[k];
            Parameter& q = params.add(id, title + (gate ? "GATE " + std::to_string(k - 1) : k == 0 ? "OUT A" : "OUT B"),
                                      gate ? ParamKind::boolean : ParamKind::real, 0, 1, gate ? 1.0f : 0.01f, gate ? 0.0f : 0.5f, ParamRole::none, 0);
            outs[static_cast<std::size_t>(k)] = &q;
            ids[static_cast<std::size_t>(k)] = id;
        }
    }
    ~Source1601() override
    {
        for (const std::string& id : ids) params.retire(id);
    }
    void show(std::uint64_t frame) override
    {
        Seq1601& s = cell.seq;
        s.showUpTo(frame);
        const float values[5] = {s.output(0), s.output(1), s.gateOpen(0) ? 1.0f : 0.0f, s.gateOpen(1) ? 1.0f : 0.0f, s.gateOpen(2) ? 1.0f : 0.0f};
        for (std::size_t k = 0; k < outs.size(); ++k)
            if (outs[k]->value() != values[k]) outs[k]->set(values[k]);
    }
    std::string laneName(int lane) const override { return lane == 0 ? "A" : "B"; }
    std::vector<std::string> save() const override
    {
        std::vector<std::string> out = cell.seq.save();
        for (std::string& k : CellSource::save()) out.push_back(std::move(k));
        return out;
    }
    void load(const std::string& line) override
    {
        CellSource::load(line);
        cell.seq.load(line);
    }
    void reset() override
    {
        CellSource::reset();
        static_cast<Seq1601&>(cell.seq) = Seq1601{};
    }

    std::string written() const override
    {
        const Seq1601& s = cell.seq;
        return noteRows(2, Seq1601::rowStages, [&](int l, int k) { return s.gate(s.row(l).gateBus, l * Seq1601::rowStages + k) ? s.noteFor(l, k) : -1; });
    }

private:
    void panel(ImVec2 pos, ImVec2 size) override { view.draw(pos, size); }
    int plays() const override { return cell.seq.row(0).target; }
    noteroutes::Route route(int lane) const override { return noteroutes::routeOf(cell.seq.row(lane).target); }
    void setRoute(int lane, const noteroutes::Route& r) override { cell.seq.row(lane).target = noteroutes::targetOf(r); }
    void recordRow(ImVec2 pos, ImVec2 size) override
    {
        rec::Seq1601Target target(cell.seq);
        widgets::recordStrip(owner(), target, pos, size);
    }
    Parameters& params;
    std::array<Parameter*, 5> outs{};
    std::array<std::string, 5> ids;
    Arp1601View view;
};

class SourceSchaltwerk final : public CellSource<Schaltwerk> {
public:
    SourceSchaltwerk(int number, const Transport& transport, const std::function<void(double)>& tempo)
        : CellSource(schaltwerk, number, "schaltwerk"), transport(transport), tempo(tempo), view(cell.seq, number)
    {
        if (const char* m = std::getenv("TWONK_SCHALTWERK_MENU"))   // "4,4": press NOTE twice (screenshots)
            for (const char* c = m; *c;) {
                cell.seq.pressMenu(std::atoi(c));
                while (*c && *c != ',') ++c;
                if (*c == ',') ++c;
            }
    }
    void finish(std::int64_t deadlineNs, Seq1601::NoteSink& out) override
    {
        CellSource::finish(deadlineNs, out);
        askTempo();
    }
    void midiIn(int status, int data1, int data2) override { cell.seq.midiIn(status, data1, data2); }
    std::vector<std::string> save() const override
    {
        if (saved.empty() || savedAt != cell.seq.revision()) {   // long, and asked for often
            saved = "memory " + cell.seq.save();
            savedAt = cell.seq.revision();
        }
        std::vector<std::string> out = CellSource::save();
        out.push_back(saved);
        return out;
    }
    void load(const std::string& line) override
    {
        CellSource::load(line);
        if (line.rfind("memory ", 0) == 0) {
            cell.seq.load(line.substr(7));
            cell.seq.takeTempo();
        }
    }
    std::string written() const override
    {
        return noteRows(2, Schaltwerk::stepCount, [&](int l, int k) {
            const Schaltwerk::Track& t = cell.seq.editView().track[static_cast<std::size_t>(l)];
            return t.step[static_cast<std::size_t>(k)] ? t.note + t.stepNote[static_cast<std::size_t>(k)] : -1;
        });
    }
    // (a session that says nothing of its memory leaves it as it is, as the hardware would)

private:
    void askTempo()
    {
        if (const int bpm = cell.seq.takeTempo(); bpm > 0 && tempo) tempo(bpm);
    }
    void refresh() override
    {
        askTempo();
        cell.seq.tellTempo(transport.tempo());
    }
    void panel(ImVec2 pos, ImVec2 size) override { view.draw(pos, size); }
    noteroutes::Route route(int l) const override { return noteroutes::routeOf(cell.seq.editView().track[static_cast<std::size_t>(l)].target); }
    void setRoute(int l, const noteroutes::Route& r) override { cell.seq.setTarget(l, noteroutes::targetOf(r)); }
    int lane() const { return std::clamp(rec::Recorder::get().lane(), 0, Schaltwerk::trackCount - 1); }
    int plays() const override { return cell.seq.editView().track[static_cast<std::size_t>(lane())].target; }
    void recordRow(ImVec2 pos, ImVec2 size) override
    {
        rec::SchaltwerkTarget target(cell.seq, lane());
        widgets::recordStrip(owner(), target, pos, size);
    }
    const Transport& transport;
    const std::function<void(double)>& tempo;
    mutable std::string saved;
    mutable unsigned savedAt = 0;
    SchaltwerkView view;
};

class SourceHive final : public CellSource<HivePlayer> {
public:
    SourceHive(int number, Engine& engine, Parameters& params, const Transport& transport)
        : CellSource(hive, number, "hive"), params(params), settings(HiveView::registerParameters(params, number)),
          view(engine, params, transport, number, settings, cell.seq)
    {
        cell.seq.keys.each = true;   // a key for each octagon
    }
    ~SourceHive() override
    {
        const std::string prefix = HiveView::prefix(number);
        for (int k = 0; k < params.count(); ++k)
            if (!params.at(k).retired() && params.at(k).id().rfind(prefix, 0) == 0) params.retire(std::string(params.at(k).id()));
    }
    void reset() override
    {
        CellSource::reset();
        cell.seq.keys.each = true;
    }

private:
    void refresh() override { cell.seq.set(HivePlayer::read(settings)); }
    void panel(ImVec2 pos, ImVec2 size) override { view.draw(pos, size); }
    Parameter* target(int lane) const { return params.find(HiveView::prefix(number) + std::to_string(lane + 1) + ".target"); }
    bool routed(int lane) const override
    {
        const Parameter* on = settings.octagon[static_cast<std::size_t>(lane)][HivePlayer::oOn];
        return on && on->boolValue();
    }
    noteroutes::Route route(int lane) const override
    {
        const Parameter* p = target(lane);
        return p ? noteroutes::hiveRouteOf(p->intValue()) : noteroutes::Route{};
    }
    void setRoute(int lane, const noteroutes::Route& r) override
    {
        if (Parameter* p = target(lane)) p->set(static_cast<float>(noteroutes::hiveTargetOf(r)));
    }
    bool records() const override { return false; }   // what it plays is worked out, not written
    Parameters& params;
    HivePlayer::Settings settings;
    HiveView view;
};

class SourceDarkTime final : public CellSource<DarkTime> {
public:
    SourceDarkTime(int number, Parameters& params)
        : CellSource(darkTime, number, "darktime", number - 1), params(params), settings(DarkTime::registerParameters(params, number - 1)), view(params)
    {
    }
    ~SourceDarkTime() override { DarkTime::retireParameters(params, number - 1); }
    std::string laneName(int lane) const override { return lane == 0 ? "A" : "B"; }
    std::string written() const override
    {
        return noteRows(2, DarkTime::rowSteps, [&](int l, int k) {
            const int at = l * DarkTime::rowSteps + k;
            const Parameter* pad = settings[static_cast<std::size_t>(DarkTime::sPad + at)];
            return pad && pad->intValue() == DarkTime::padOn ? cell.seq.noteOf(at) : -1;
        });
    }

private:
    void refresh() override { cell.seq.read(settings); }
    void panel(ImVec2 pos, ImVec2 size) override { view.draw(cell.seq, number - 1, pos, size); }
    int plays() const override { return cell.seq.target(0); }
    bool routed(int lane) const override
    {
        const Parameter* link = settings[DarkTime::sLink];
        return lane == 0 || !link || link->intValue() != DarkTime::sixteen;   // all sixteen in one: they play A's
    }
    noteroutes::Route route(int lane) const override
    {
        const Parameter* p = settings[static_cast<std::size_t>(lane == 0 ? DarkTime::sTargetA : DarkTime::sTargetB)];
        return p ? noteroutes::routeOf(p->intValue()) : noteroutes::Route{};
    }
    void setRoute(int lane, const noteroutes::Route& r) override
    {
        if (Parameter* p = settings[static_cast<std::size_t>(lane == 0 ? DarkTime::sTargetA : DarkTime::sTargetB)]) p->set(static_cast<float>(noteroutes::targetOf(r)));
    }
    void recordRow(ImVec2 pos, ImVec2 size) override
    {
        rec::DarkTimeTarget target(cell.seq, settings, rec::Recorder::get().lane());
        widgets::recordStrip(owner(), target, pos, size);
    }
    Parameters& params;
    DarkTime::Settings settings;
    DarkTimeView view;
};

}  // namespace

NoteSources::NoteSources(Engine& engine, Parameters& params, const Transport& transport, View& roll, Seq1601::NoteSink& notes)
    : engine(engine), params(params), transport(transport), rollPage(roll), notes(notes)
{
}

NoteSources::~NoteSources()
{
    // every cell asked to leave at once, not one after the other
    for (auto& s : list)
        if (auto host = s->takeHost()) leaving.push_back(std::async(std::launch::async, [h = std::move(host)]() mutable { h.reset(); }));
}

std::unique_ptr<NoteSource> NoteSources::make(int kind, int number)
{
    switch (kind) {
    case NoteSource::roll: return std::make_unique<RollSource>(rollPage);
    case NoteSource::arp1601: return std::make_unique<Source1601>(number, params);
    case NoteSource::schaltwerk: return std::make_unique<SourceSchaltwerk>(number, transport, setTempo);
    case NoteSource::hive: return std::make_unique<SourceHive>(number, engine, params, transport);
    case NoteSource::darkTime: return std::make_unique<SourceDarkTime>(number, params);
    default: return nullptr;
    }
}

NoteSource* NoteSources::find(int kind, int number) const
{
    for (const auto& s : list)
        if (s->kind == kind && s->number == number) return s.get();
    return nullptr;
}

bool NoteSources::canAdd(int kind) const { return kind != NoteSource::roll || !find(kind, 1); }

NoteSource* NoteSources::add(int kind)
{
    if (!canAdd(kind)) return nullptr;
    int number = 1;
    while (find(kind, number)) ++number;
    std::unique_ptr<NoteSource> s = make(kind, number);
    if (!s) return nullptr;
    list.push_back(std::move(s));
    if (added) added(*list.back());
    return list.back().get();
}

void NoteSources::addDefaults()
{
    add(NoteSource::roll);   // the rest are cells: none runs until it is asked for
}

void NoteSources::retire(std::unique_ptr<NoteSource> source)
{
    source->silence(notes);
    leaving.erase(std::remove_if(leaving.begin(), leaving.end(),
                                 [](const std::future<void>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }),
                  leaving.end());
    if (auto host = source->takeHost()) leaving.push_back(std::async(std::launch::async, [h = std::move(host)]() mutable { h.reset(); }));
}

void NoteSources::remove(const NoteSource* source)
{
    const auto at = std::find_if(list.begin(), list.end(), [&](const auto& s) { return s.get() == source; });
    if (at == list.end()) return;
    std::unique_ptr<NoteSource> gone = std::move(*at);
    list.erase(at);
    retire(std::move(gone));
}

namespace {
/// @brief What a source plays, as far as it is let: what was started always ends.
struct Gate final : Seq1601::NoteSink {
    Seq1601::NoteSink& to;
    const NoteSource& from;
    const std::function<bool(const NoteSource&, std::uint64_t)>& lets;
    Gate(Seq1601::NoteSink& to, const NoteSource& from, const std::function<bool(const NoteSource&, std::uint64_t)>& lets) : to(to), from(from), lets(lets) {}
    bool open(std::uint64_t frame) const { return !lets || lets(from, frame); }
    void noteOn(int target, int note, int velocity) override { if (open(0)) to.noteOn(target, note, velocity); }
    void noteOff(int target, int note) override { to.noteOff(target, note); }
    void noteOnAt(int target, int note, int velocity, std::uint64_t frame) override { if (open(frame)) to.noteOnAt(target, note, velocity, frame); }
    void noteOffAt(int target, int note, std::uint64_t frame) override { to.noteOffAt(target, note, frame); }
    void shortAt(int target, int status, int data1, int data2, std::uint64_t frame) override { if (open(frame)) to.shortAt(target, status, data1, data2, frame); }
    void lane(int lane) override { to.lane(lane); }
    void hit(const Hit& h) override { if (open(h.frame)) to.hit(h); }
};
}  // namespace

void NoteSources::play(const SeqWindow& window)
{
    constexpr std::int64_t patience = 4000000;   // ns, for all of them together
    for (auto& s : list) s->begin(window);
    const std::int64_t deadline = CellHost::nowNs() + patience;
    for (auto& s : list) {
        Gate gate(notes, *s, lets);
        s->finish(deadline, gate);
        s->show(window.atOnce ? ~std::uint64_t{0} : static_cast<std::uint64_t>(std::max<std::int64_t>(0, window.now)));
    }
}

void NoteSources::silence()
{
    for (auto& s : list) s->silence(notes);
}

void NoteSources::key(bool on, int note, int channel, double tick, const NoteSource* shown)
{
    for (auto& s : list) {
        const KeyTrigger* k = s->keys();
        if (!k || !k->active()) continue;
        if (k->channel != 0 && k->channel != channel + 1) continue;
        if (on && !k->always && s.get() != shown) continue;                      // (a key let go of is let go of on any page)
        if (on && rec::Recorder::get().mode(s->owner()) != rec::off) continue;   // recorded: the keys are notes
        s->pressed.push_back({on, note, tick});
    }
}

void NoteSources::midiIn(int status, int data1, int data2)
{
    for (auto& s : list) s->midiIn(status, data1, data2);
}

std::string NoteSources::capture() const
{
    std::string out;
    for (const auto& s : list) {
        const std::string head = std::string("source ") + NoteSource::kindWord(s->kind) + " " + std::to_string(s->number);
        out += head + "\n";
        for (const std::string& line : s->save()) out += head + " " + line + "\n";
    }
    if (list.empty()) out = "source none 0\n";   // taken off, all of them: not the same as not said
    return out;
}

void NoteSources::apply(const std::string& body)
{
    struct Line { int kind, number; std::string rest; };
    std::vector<Line> lines;
    bool said = false;
    std::istringstream in(body);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("source ", 0) != 0) continue;
        said = true;
        std::istringstream fields(line.substr(7));
        std::string word;
        Line l{-1, 0, {}};
        fields >> word >> l.number;
        for (int k = 0; k < NoteSource::kindCount; ++k)
            if (word == NoteSource::kindWord(k)) l.kind = k;
        if (l.kind < 0 || l.number < 1 || l.number > 999 || (l.kind == NoteSource::roll && l.number != 1)) continue;
        std::getline(fields >> std::ws, l.rest);
        lines.push_back(std::move(l));
    }
    if (!said)   // from before they could be added: what every session had then
        lines = {{NoteSource::roll, 1, {}}, {NoteSource::arp1601, 1, {}}, {NoteSource::arp1601, 2, {}}, {NoteSource::schaltwerk, 1, {}}, {NoteSource::hive, 1, {}}};
    // those there already stay, their cells running; the rest go or come
    std::vector<std::unique_ptr<NoteSource>> before = std::move(list);
    list.clear();
    for (const Line& l : lines) {
        if (find(l.kind, l.number)) continue;
        const auto at = std::find_if(before.begin(), before.end(), [&](const auto& s) { return s && s->kind == l.kind && s->number == l.number; });
        if (at != before.end()) {
            (*at)->silence(notes);
            (*at)->reset();
            list.push_back(std::move(*at));
        } else if (auto made = make(l.kind, l.number)) {
            list.push_back(std::move(made));
        }
    }
    for (auto& s : before)
        if (s) retire(std::move(s));
    for (const Line& l : lines)
        if (!l.rest.empty())
            if (NoteSource* s = find(l.kind, l.number)) s->load(l.rest);
}
