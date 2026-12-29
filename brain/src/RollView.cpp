#include "RollView.hpp"

#include "Engine.hpp"
#include "Groove.hpp"
#include "LiveKeys.hpp"
#include "Looper.hpp"
#include "MidiHub.hpp"
#include "NoteRecorder.hpp"
#include "Parameters.hpp"
#include "RecordStrip.hpp"
#include "RollNotes.hpp"
#include "SamplePacks.hpp"
#include "Seq1601.hpp"
#include "Slicer.hpp"
#include "Theme.hpp"
#include "Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace {
using N = widgets::Neon;
using Linked = SynthPattern::Sound;   // Sound is a pack's
constexpr float W = 2000.0f, gap = 6.0f, rowH = 46.0f;
constexpr int fine = SynthPattern::fine;
constexpr double holdSeconds = 0.45;   // a long press
constexpr ImU32 voiceHues[2] = {N::cyan, N::pink};
constexpr ImU32 eventHue = N::orange, soundHue = N::green;

struct Snap { const char* name; int parts; };
constexpr Snap snaps[] = {{"4 STEPS", fine * 4}, {"STEP", fine}, {"1/2 STEP", fine / 2}, {"1/3 STEP", fine / 3}, {"1/4 STEP", fine / 4}, {"FREE", 1}};
constexpr int snapCount = static_cast<int>(sizeof snaps / sizeof snaps[0]);
constexpr Snap grids[] = {{"4 STEPS", fine * 4}, {"2 STEPS", fine * 2}, {"STEP", fine}, {"2/3 STEP", fine * 2 / 3}, {"1/2 STEP", fine / 2}, {"1/3 STEP", fine / 3}, {"1/4 STEP", fine / 4}};
constexpr int gridCount = static_cast<int>(sizeof grids / sizeof grids[0]);

std::string noteName(int n)
{
    static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[(n % 12 + 12) % 12]) + std::to_string(n / 12 - 1);
}
bool black(int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string percent(float v) { return std::to_string(static_cast<int>(std::lround(v * 100.0f))) + "%"; }
std::string seconds(float v)
{
    char b[24];
    if (v < 1.0f) std::snprintf(b, sizeof b, "%.0f MS", static_cast<double>(v * 1000.0f));
    else std::snprintf(b, sizeof b, "%.1f S", static_cast<double>(v));
    return b;
}
/// A time on a knob: 1 ms to 10 s, evenly for the ear.
float knobOf(float s) { return std::clamp(std::log10(std::max(0.001f, s) * 1000.0f) / 4.0f, 0.0f, 1.0f); }
float timeOf(float v) { return std::pow(10.0f, v * 4.0f) / 1000.0f; }
}  // namespace

RollView::RollView(Transport& transport, SynthPlayer& player, RollNotes& notes, Engine& engine, Parameters& params, SamplePacks& packs)
    : transport(transport), player(player), notes(notes), engine(engine), params(params), packs(packs)
{
}

View::LiveTarget RollView::liveTarget() const
{
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    t.target = Seq1601::oddy1 + voice;
    return t;
}

void RollView::setZoom(int steps, int rowsShown)
{
    across = static_cast<float>(steps);
    rows = static_cast<float>(rowsShown);
}

void RollView::left()
{
    quiet();
    keepWork();
    panel = Panel::none;
    doing = Hand::idle;
    notes.preview({}, 60, 0, false);
}

// --- editing ------------------------------------------------------------------------------------------------------
RollView::Ids RollView::chosen() const
{
    if (!selection.empty()) return selection;
    Ids all;
    for (const Note& n : player.pattern(voice).notes()) all.push_back(n.id);
    return all;
}

RollView::State RollView::state() const
{
    const SynthPattern& p = player.pattern(voice);
    return {p.notes(), p.length(), p.division()};
}

void RollView::remember(State s)
{
    auto& u = undo[static_cast<std::size_t>(voice)];
    if (u.size() >= 64) u.erase(u.begin());
    u.push_back(std::move(s));
    redo[static_cast<std::size_t>(voice)].clear();
}

void RollView::restore(const State& s)
{
    roll().setLength(s.length);
    roll().setDivision(s.division);
    roll().replace(s.notes);
}

void RollView::change(const std::function<void(Note&)>& to)
{
    if (!std::exchange(changing, true)) remember(state());   // until the finger is up it is one change
    const Ids ids = selection;
    Notes all = roll().notes();
    for (Note& n : all)
        if (rolltools::in(ids, n.id)) to(n);
    roll().replace(std::move(all), ids);
}

void RollView::remove(const Ids& ids)
{
    if (ids.empty()) return;
    Notes all;
    for (const Note& n : roll().notes())
        if (!rolltools::in(ids, n.id)) all.push_back(n);
    roll().replace(std::move(all));
}

void RollView::copy()
{
    clip.clear();
    int from = 1 << 30, to = 0;
    for (const Note& n : roll().notes())
        if (selected(n.id)) clip.push_back(n), from = std::min(from, n.at), to = std::max(to, n.finish());
    if (clip.empty()) return;
    const int beat = std::max(1, 24 / roll().ticksPerStep()) * fine;
    from = from / beat * beat;
    for (Note& n : clip) n.at -= from;
    clipLength = (to - from + beat - 1) / beat * beat;   // whole beats, to put it behind itself in time
}

void RollView::paste(int at)
{
    if (clip.empty()) return;
    remember(state());
    const std::vector<Note> had = roll().notes();
    selection.clear();
    for (Note n : clip) {
        n.id = 0, n.at += at;
        if (const std::uint32_t id = roll().place(std::move(n))) selection.push_back(id);
    }
}

int RollView::cellSize() const { return snaps[snapAt].parts; }
int RollView::snap(int at) const { const int c = cellSize(); return (at + c / 2) / c * c; }
int RollView::snapDown(int at) const { const int c = cellSize(); return at / c * c; }

void RollView::hear(int pitch, int velocity)
{
    if (pitch == heardPitch) return;
    quiet();
    heardPitch = pitch;
    if (play) play(voice, pitch, velocity, true);
}
void RollView::quiet()
{
    if (heardPitch >= 0 && play) play(voice, heardPitch, 0, false);
    heardPitch = -1;
}

// --- the tool panels: worked out from how the notes were --------------------------------------------------------------
void RollView::open(Panel p)
{
    const bool same = panel == p;
    keepWork();
    panel = same ? Panel::none : p;
    if (panel == Panel::none || panel == Panel::options) return;
    base = state();
    baseIds = panel == Panel::chop ? selection : chosen();
    live = !baseIds.empty();
    work();
}

void RollView::work()
{
    if (!live) {   // set after something else was edited: from here on
        base = state();
        baseIds = panel == Panel::chop ? selection : chosen();
        live = !baseIds.empty();
        if (!live) return;
    }
    const int tps = roll().ticksPerStep();
    int made = 0;
    Notes out;
    switch (panel) {
    case Panel::quantize: quantizeBy.grid = grids[quantizeGrid].parts, out = rolltools::quantize(base.notes, baseIds, quantizeBy); break;
    case Panel::humanize: out = rolltools::humanize(base.notes, baseIds, humanizeBy); break;
    case Panel::groove:
        if (generating) {
            int from = 1 << 30, to = 0;
            const int bar = std::max(1, groove::barTicks / tps) * fine;
            for (const Note& n : base.notes)
                if (rolltools::in(baseIds, n.id)) from = std::min(from, n.at), to = std::max(to, n.finish());
            from = from / bar * bar, to = std::min(roll().fineLength(), (to + bar - 1) / bar * bar);
            if (regionTo > regionFrom) from = snapDown(regionFrom), to = std::min(roll().fineLength(), regionTo);
            out = rolltools::generate(base.notes, baseIds, generateBy, from, to, tps, made);
        } else {
            out = rolltools::feel(base.notes, baseIds, feelBy, tps);
        }
        break;
    case Panel::chop: out = rolltools::chop(base.notes, baseIds, chopBy, made); break;
    default: return;
    }
    const bool makes = panel == Panel::chop || (panel == Panel::groove && generating);
    roll().replace(std::move(out), makes ? Ids{} : baseIds);
    // the new ones are the selection
    Ids now;
    for (const Note& n : roll().notes()) {
        const bool old = std::any_of(base.notes.begin(), base.notes.end(), [&](const Note& o) { return o.id == n.id; });
        if (makes ? !old : rolltools::in(baseIds, n.id) && !selection.empty()) now.push_back(n.id);
    }
    if (makes) selection = now;
}

void RollView::keepWork()
{
    if (live && !(state().notes == base.notes)) remember(base);
    live = false;
}

// --- the numbers and names ------------------------------------------------------------------------------------------
bool RollView::slicing() const { return notes.destination(voice) == MidiHub::slicerOut && !engine.slicer().empty(); }

int RollView::sliceOf(int pitch) const
{
    const Slicer& s = engine.slicer();
    if (s.chromatic()) return s.chromaticSlice();
    for (int i = 0; i < s.count(); ++i)
        if (s.noteOf(i) == pitch) return i;
    return -1;
}

std::string RollView::laneName(const std::string& target) const
{
    if (target.empty()) return "VELOCITY";
    if (target == "midi:bend") return "PITCH BEND";
    if (target == "midi:pressure") return "PRESSURE";
    if (target.rfind("midi:cc", 0) == 0) return "CC " + target.substr(7);
    const Parameter* p = params.find(target);
    return p ? upper(p->label()) : "? " + upper(target);
}

std::string RollView::valueText(const std::string& target, float v) const
{
    char out[32];
    if (target.empty() || target == "midi:pressure" || target.rfind("midi:cc", 0) == 0) return std::to_string(static_cast<int>(std::lround(v * 127.0f)));
    if (target == "midi:bend") {
        std::snprintf(out, sizeof out, "%+.0f%%", static_cast<double>(v * 200.0f - 100.0f));
        return out;
    }
    const Parameter* p = params.find(target);
    if (!p) return percent(v);
    float x = p->min() + v * (p->max() - p->min());
    if (p->kind() != ParamKind::real) x = std::round(x);
    if (p->kind() == ParamKind::boolean) return x >= 0.5f ? "ON" : "OFF";
    if (p->kind() == ParamKind::option) {
        const auto o = static_cast<std::size_t>(std::max(0.0f, x));
        return o < p->options().size() ? upper(p->options()[o]) : std::string();
    }
    std::snprintf(out, sizeof out, p->max() - p->min() < 5.0f ? "%.2f" : "%.0f", static_cast<double>(x));
    return out;
}

std::string RollView::soundName(const Linked& s) const
{
    if (!s.on()) return "NO SOUND LINKED";
    if (s.source == Linked::loop) return "RACK " + std::to_string(s.rack + 1) + ": " + upper(s.name);
    const int m = packs.findMachine(s.bank);
    return (m >= 0 ? upper(packs.machines()[static_cast<std::size_t>(m)].shortName) : upper(s.bank)) + ": " + upper(s.name);
}

void RollView::pickEvent()
{
    groups.clear();
    Group common{"MIDI", {{"midi:bend", "PITCH BEND"}, {"midi:pressure", "PRESSURE"}, {"midi:cc1", "CC 1 MOD WHEEL"}, {"midi:cc2", "CC 2 BREATH"}, {"midi:cc5", "CC 5 GLIDE TIME"},
                          {"midi:cc7", "CC 7 VOLUME"}, {"midi:cc10", "CC 10 PAN"}, {"midi:cc11", "CC 11 EXPRESSION"}, {"midi:cc64", "CC 64 SUSTAIN"}, {"midi:cc65", "CC 65 GLIDE"},
                          {"midi:cc71", "CC 71 RESONANCE"}, {"midi:cc72", "CC 72 RELEASE"}, {"midi:cc73", "CC 73 ATTACK"}, {"midi:cc74", "CC 74 CUTOFF"}, {"midi:cc75", "CC 75 DECAY"},
                          {"midi:cc91", "CC 91 REVERB"}, {"midi:cc93", "CC 93 CHORUS"}}};
    Group every{"MIDI CC", {}};
    for (int c = 0; c < 120; ++c) every.items.push_back({"midi:cc" + std::to_string(c), "CC " + std::to_string(c)});
    groups = {std::move(common), std::move(every)};
    const std::function<void(const ParamFolder&, const std::string&)> add = [&](const ParamFolder& f, const std::string& path) {
        Group g{upper(path), {}};
        for (const int i : f.params) {
            const Parameter& p = params.at(i);
            if (p.retired() || (offered && !offered(p))) continue;
            g.items.push_back({p.id(), upper(p.label())});
        }
        if (!g.items.empty()) groups.push_back(std::move(g));
        for (const ParamFolder& in : f.folders) add(in, path.empty() ? in.name : path + "/" + in.name);
    };
    add(params.tree(), "");
    if (const synths::Id synth = MidiHub::synthOf(notes.destination(voice)); synth.kind >= 0) {   // the synth it plays, first
        const std::string own = synths::owner(synth.kind, synth.index) + ".";
        std::stable_partition(groups.begin() + 2, groups.end(), [&](const Group& g) { return g.items.front().id.rfind(own, 0) == 0; });
    }
    pickTitle = "HOLD WHAT WHILE THE NOTE SOUNDS?";
    pickGroup = groupPage = itemPage = 0;
    picked = [this](const Item& item, const Group&) {
        if (!selection.empty()) {
            const Parameter* p = params.find(item.id);
            const float from = p ? p->normalized() : item.id == "midi:bend" ? 0.5f : 1.0f;
            change([&](Note& n) { if (!n.event(item.id)) n.setEvent(item.id, from); });
        }
        if (std::find(laneAdded.begin(), laneAdded.end(), item.id) == laneAdded.end()) laneAdded.push_back(item.id);
        laneTarget = item.id;
        showLane = true;
    };
}

void RollView::pickOutput()
{
    groups = {{"INSTRUMENTS", {}}};
    for (const int d : MidiHub::outputChoices(notes.destination(voice))) groups.front().items.push_back({std::to_string(d), upper(MidiHub::destinationName(d))});
    pickTitle = "WHAT DOES VOICE " + std::to_string(voice + 1) + " PLAY?";
    pickGroup = groupPage = itemPage = 0;
    picked = [this](const Item& item, const Group&) {
        if (Parameter* p = params.find("synth.v" + std::to_string(voice + 1) + ".midi.dest")) p->set(static_cast<float>(std::atoi(item.id.c_str())));
    };
}

void RollView::pickSound()
{
    groups.clear();
    for (int r = 0; r < Looper::maxRacks; ++r) {
        if (!engine.looper().rackActive(r)) continue;
        Group g{"LOOP RACK " + std::to_string(r + 1), {}};
        const auto all = engine.looper().loops(r);
        for (std::size_t i = 0; i < all.size(); ++i) g.items.push_back({"loop " + std::to_string(r) + " " + std::to_string(i), all[i]->name.empty() ? "LOOP " + std::to_string(i + 1) : upper(all[i]->name)});
        if (!g.items.empty()) groups.push_back(std::move(g));
    }
    for (const Machine& m : packs.machines()) {
        Group g{upper(m.displayName), {}};
        for (const ::Sound& s : m.sounds) g.items.push_back({m.name, upper(s.name)});
        if (!g.items.empty()) groups.push_back(std::move(g));
    }
    pickTitle = "WHICH LOOP OR SAMPLE STARTS WITH THE NOTE?";
    pickGroup = groupPage = itemPage = 0;
    picked = [this](const Item& item, const Group& group) {
        Linked s;
        const Note* n = selection.empty() ? nullptr : roll().find(selection.front());
        if (n && n->sound.on()) s = n->sound;   // another sound, its envelope kept
        const bool fresh = !s.on();
        int r = 0, i = 0;
        if (std::sscanf(item.id.c_str(), "loop %d %d", &r, &i) == 2) {
            const auto all = engine.looper().loops(r);
            if (i >= static_cast<int>(all.size())) return;
            s.source = Linked::loop, s.rack = r, s.index = i, s.bank.clear(), s.name = all[static_cast<std::size_t>(i)]->name;
            if (fresh) s.around = true;
        } else {
            const std::size_t at = static_cast<std::size_t>(&item - group.items.data());
            const int m = packs.findMachine(item.id);
            if (m < 0 || at >= packs.machines()[static_cast<std::size_t>(m)].sounds.size()) return;
            s.source = Linked::pack, s.index = 0, s.bank = item.id, s.name = packs.machines()[static_cast<std::size_t>(m)].sounds[at].name;
            if (fresh) s.around = false;
        }
        change([&](Note& note) { note.sound = s; });
    };
}

// --- the page -----------------------------------------------------------------------------------------------------------
void RollView::draw(ImVec2 pos, ImVec2 size)
{
    if (static const char* wanted = std::getenv("TWONK_ROLL_DEMO"); wanted) demo(std::exchange(wanted, nullptr));   // for screenshots
    const std::string owner = "roll." + std::to_string(voice);
    ImGui::PushID("roll");
    if (rec::Recorder::get().mode(owner) != rec::off) {
        if (!std::exchange(wasRecording, true)) keepWork(), remember(state());   // a take is one step back
    } else {
        wasRecording = false;
    }
    if (showRecord && groups.empty()) {
        const float strip = widgets::recordStripHeight();
        const TransportLine::Snapshot clock = transport.snapshot();
        rec::RollTarget target(roll(), [&] { return clock.running ? clock.tickAt(transport.now()) : -1.0; }, 60.0 / std::max(1.0, clock.bpm) / TransportLine::ppqn, !player.poly(voice));
        widgets::recordStrip(owner, target, ImVec2(pos.x, pos.y + size.y - strip), ImVec2(size.x, strip));
        size.y -= strip + Theme::px(4.0f);
    }
    const float tall = W * size.y / size.x;
    ui.fit(pos, size, W, tall);
    ui.fill(0, 0, W, tall, N::night);
    ui.frame(2, 2, W - 4, tall - 4, N::tint(N::violet, 0.7f));
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) changing = false;
    // what is gone is not chosen
    selection.erase(std::remove_if(selection.begin(), selection.end(), [&](std::uint32_t id) { return roll().indexOf(id) < 0; }), selection.end());
    if (panel == Panel::options && selection.empty()) panel = Panel::none;
    if (!groups.empty()) {
        picker({8, 8, W - 16, tall - 16});
        ImGui::PopID();
        return;
    }
    if (const bool now = slicing(); std::exchange(wasSlicing, now) != now && now)   // its slices in sight
        rows = std::min(rows, std::max(8.0f, static_cast<float>(engine.slicer().count() + 1))), top = static_cast<float>(engine.slicer().baseNote()) + rows - 1.5f, gridHeight = 0.0f;
    header();
    tools(8 + rowH + gap);
    float y = 8 + 2 * (rowH + gap);
    const float side = slicing() ? 250.0f : 190.0f;
    float bottom = tall - 8;
    if (showLane) bottom -= 170 + gap;
    const float panelH = panel == Panel::none ? 0.0f : panel == Panel::options ? 300.0f : 150.0f;
    if (panelH > 0.0f) bottom -= panelH + gap;
    const Area over{8 + side + gap, y, W - 16 - side - gap, 22}, rule{over.x, y + 26, over.w, 34};
    const Area g{over.x, rule.bottom() + 4, over.w, std::max(60.0f, bottom - rule.bottom() - 4)};
    if (gridHeight > 0.0f && gridHeight != g.h) {   // a panel opened under it: fewer rows, as high as they were, about the note chosen
        const Note* n = selection.empty() ? nullptr : roll().find(selection.front());
        const float fewer = rows * g.h / gridHeight, middle = n ? static_cast<float>(n->pitch) : top - rows * 0.5f;
        if (n || fewer > rows) top = std::min(top, middle + fewer * 0.5f), top = std::max(top, middle + 2.0f);
        else top -= (rows - fewer) * 0.5f;
        rows = fewer;
    }
    gridHeight = g.h;
    clampView(g);
    const Area k{8, g.y, side, g.h};
    {   // in the corner: what is chosen
        const Area a{8, y, side, 60};
        ui.box(a.x, a.y, a.w, a.h, N::violet);
        const Note* n = selection.size() == 1 ? roll().find(selection.front()) : nullptr;
        ui.write(selection.empty() ? std::to_string(roll().notes().size()) + " NOTES" : n ? noteName(n->pitch) + " V" + std::to_string(n->velocity) : std::to_string(selection.size()) + " CHOSEN", a.x + 6, a.y + 20,
                 a.w - 12, 2.5f, N::white);
        char where[32] = "";
        if (n) std::snprintf(where, sizeof where, "%.2f + %.2f", static_cast<double>(n->at) / fine + 1.0, static_cast<double>(n->span) / fine);
        ui.write(n ? where : selection.empty() ? "" : "OF " + std::to_string(roll().notes().size()), a.x + 6, a.y + 42, a.w - 12, 2.0f, N::dim);
    }
    hand(g);   // first what the finger does, then how it looks
    overview(over);
    ruler(rule);
    keys(k);
    grid(g);
    float below = g.bottom() + gap;
    if (panelH > 0.0f) {
        const Area p{8, below, W - 16, panelH};
        ImGui::PushID("panel");
        if (panel == Panel::options) options(p);
        else toolPanel(p);
        ImGui::PopID();
        below += panelH + gap;
    }
    if (showLane) lane({g.x, below, g.w, 170}, {8, below, side, 170});
    ImGui::PopID();
}

void RollView::clampView(const Area& a)
{
    const float length = static_cast<float>(roll().length());
    across = std::clamp(across, std::min(2.0f, length), std::max(4.0f, length));
    rows = std::clamp(rows, 5.0f, static_cast<float>(SynthPattern::highestPitch - SynthPattern::lowestPitch + 1));
    first = std::clamp(first, 0.0f, std::max(0.0f, length - across));
    top = std::clamp(top, static_cast<float>(SynthPattern::lowestPitch) + rows - 1.0f, static_cast<float>(SynthPattern::highestPitch));
    const std::string owner = "roll." + std::to_string(voice);
    const rec::Recorder& recorder = rec::Recorder::get();
    const double heard = player.heard(voice);
    const bool still = doing == Hand::idle && !ImGui::IsMouseDown(ImGuiMouseButton_Left);
    // recorded, it shows where: the step the next note goes on, or the one playing
    const int at = recorder.cursor(owner) >= 0 ? recorder.cursor(owner) : (follow || recorder.mode(owner) == rec::live) && heard >= 0.0 ? static_cast<int>(heard) : -1;
    if (at >= 0 && still && (static_cast<float>(at) < first || static_cast<float>(at) >= first + across - 0.01f))
        first = std::clamp(std::floor(static_cast<float>(at) / across) * across, 0.0f, std::max(0.0f, length - across));
    // a controller's notes, brought in when they are out of sight
    const std::bitset<128> down = live::playing(liveTarget()) ? live::heldNotes() : std::bitset<128>();
    for (int n = SynthPattern::lowestPitch; n <= SynthPattern::highestPitch; ++n)
        if (down[static_cast<std::size_t>(n)] && !livePitches[static_cast<std::size_t>(n)]) {
            if (static_cast<float>(n) > top) top = std::min(static_cast<float>(n + 2), static_cast<float>(SynthPattern::highestPitch));
            else if (static_cast<float>(n) <= top - rows) top = std::max(static_cast<float>(n - 2), static_cast<float>(SynthPattern::lowestPitch)) + rows - 1.0f;
        }
    livePitches = down;
    (void)a;
}

void RollView::header()
{
    float x = 8.0f;
    constexpr float y = 8.0f;
    const auto next = [&](float w) { const float at = x; x += w + gap; return at; };
    for (int v = 0; v < SynthPlayer::voiceCount; ++v)
        if (ui.button(v ? "v2" : "v1", "VOICE " + std::to_string(v + 1), next(140), y, 140, rowH, voiceHues[v % 2], voice == v, 3.0f) && v != voice) {
            quiet(), keepWork();
            voice = v, panel = Panel::none, selection.clear(), regionFrom = regionTo = -1;
        }
    {   // its MIDI OUT
        const int to = notes.destination(voice);
        if (ui.button("out", std::string("> ") + MidiHub::destinationName(to), next(200), y, 200, rowH, N::green, false, 2.5f)) pickOutput();
        Parameter* channel = params.find("synth.v" + std::to_string(voice + 1) + ".midi.channel");
        if (const int by = ui.stepper("channel", "CH " + std::to_string(channel ? channel->intValue() : 1), next(120), y, 120, rowH, to > MidiHub::oddy ? N::green : N::tint(N::dim, 0.5f), 2.0f); by && channel)
            channel->set(static_cast<float>((channel->intValue() - 1 + by + 16) % 16 + 1));
    }
    if (ui.button("mute", player.muted(voice) ? "MUTED" : "MUTE", next(100), y, 100, rowH, N::red, player.muted(voice), 2.5f)) player.setMuted(voice, !player.muted(voice));
    // the length
    const auto lengthen = [&](int to) { keepWork(), remember(state()), roll().setLength(to); };
    if (ui.button("shorter", "-", next(46), y, 46, rowH, N::yellow, false, 4.0f)) lengthen(roll().length() - 1);
    if (ui.button("length", std::to_string(roll().length()) + " STEPS", next(150), y, 150, rowH, N::yellow, false, 2.5f)) {
        int to = 8;
        while (to <= roll().length()) to *= 2;
        lengthen(to > SynthPattern::maxSteps ? 8 : to);
    }
    if (ui.button("longer", "+", next(46), y, 46, rowH, N::yellow, false, 4.0f)) lengthen(roll().length() + 1);
    if (ui.button("twice", "X2", next(60), y, 60, rowH, N::yellow, false, 2.5f, roll().length() * 2 <= SynthPattern::maxSteps)) {
        keepWork(), remember(state());
        roll().twice();
    }
    constexpr int divisions = static_cast<int>(SynthPattern::divisions.size());
    if (const int by = ui.stepper("division", roll().divisionLabel(), next(150), y, 150, rowH, N::cyan, 2.5f)) keepWork(), remember(state()), roll().setDivision((roll().division() + by + divisions) % divisions);
    if (const int by = ui.stepper("snap", std::string("SNAP ") + snaps[snapAt].name, next(230), y, 230, rowH, N::cyan, 2.0f)) snapAt = (snapAt + by + snapCount) % snapCount;
    if (ui.button("follow", "FOLLOW", next(100), y, 100, rowH, N::blue, follow, 2.0f)) follow = !follow;
    if (ui.button("all", "SEE ALL", next(100), y, 100, rowH, N::blue, false, 2.0f)) {   // the whole roll, and as high as its notes are
        int low = 127, high = 0;
        for (const Note& n : roll().notes()) low = std::min(low, n.pitch), high = std::max(high, n.pitch);
        across = static_cast<float>(roll().length()), first = 0.0f;
        if (low <= high) rows = std::max(13.0f, static_cast<float>(high - low + 5)), top = static_cast<float>(high + 2);
    }
    if (ui.button("rec", "REC", next(76), y, 76, rowH, N::red, showRecord, 2.5f)) showRecord = !showRecord;
    if (ui.button("lane", "LANE", next(86), y, 86, rowH, N::orange, showLane, 2.5f)) showLane = !showLane;
    auto &u = undo[static_cast<std::size_t>(voice)], &r = redo[static_cast<std::size_t>(voice)];
    if (ui.button("undo", "UNDO", next(90), y, 90, rowH, N::white, false, 2.5f, !u.empty() || live)) {
        keepWork();
        panel = panel == Panel::options ? panel : Panel::none;
        if (!u.empty()) {
            r.push_back(state());
            restore(u.back());
            u.pop_back();
        }
    }
    if (ui.button("redo", "REDO", x, y, W - 8 - x, rowH, N::white, false, 2.5f, !r.empty())) {
        u.push_back(state());
        restore(r.back());
        r.pop_back();
    }
}

void RollView::tools(float y)
{
    float x = 8.0f;
    const auto next = [&](float w) { const float at = x; x += w + gap; return at; };
    static constexpr struct { Tool tool; const char* name; ImU32 hue; } all[] = {{Tool::draw, "DRAW", N::green}, {Tool::select, "SELECT", N::cyan}, {Tool::line, "LINE", N::violet}, {Tool::erase, "ERASE", N::red}};
    for (const auto& t : all)
        if (ui.button(t.name, t.name, next(112), y, 112, rowH, t.hue, tool == t.tool, 2.5f)) tool = t.tool;
    x += 10;
    const bool some = !selection.empty(), any = !roll().notes().empty();
    if (ui.button("everything", some ? "NONE" : "ALL", next(84), y, 84, rowH, N::white, false, 2.5f, any)) {
        if (some) selection.clear(), regionFrom = regionTo = -1;
        else selection = chosen();
    }
    if (ui.button("copy", "COPY", next(84), y, 84, rowH, N::blue, false, 2.5f, some)) copy();
    if (ui.button("paste", "PASTE", next(90), y, 90, rowH, N::blue, false, 2.5f, !clip.empty())) {
        keepWork();
        const int beat = std::max(1, 24 / roll().ticksPerStep());
        const int at = regionFrom >= 0 ? regionFrom : static_cast<int>(std::ceil(first / static_cast<float>(beat) - 0.01f)) * beat * fine;
        paste(at);
        if (regionFrom >= 0) regionFrom += clipLength, regionTo += clipLength;   // the next one behind it
    }
    if (ui.button("again", "REPEAT", next(100), y, 100, rowH, N::blue, false, 2.5f, some)) {   // behind itself
        keepWork();
        int from = 1 << 30;
        for (const Note& n : roll().notes())
            if (selected(n.id)) from = std::min(from, n.at);
        copy();
        const int beat = std::max(1, 24 / roll().ticksPerStep()) * fine;
        paste(from / beat * beat + clipLength);
    }
    if (ui.button("delete", some ? "DELETE " + std::to_string(selection.size()) : "DELETE", next(130), y, 130, rowH, N::red, false, 2.5f, some)) {
        keepWork(), remember(state());
        remove(selection);
        selection.clear();
    }
    static constexpr struct { const char* name; int by; } shifts[4] = {{"-12", -12}, {"-1", -1}, {"+1", 1}, {"+12", 12}};
    for (const auto& s : shifts)
        if (ui.button(s.name, s.name, next(58), y, 58, rowH, N::violet, false, 2.5f, some)) {
            keepWork();
            int low = 127, high = 0;
            for (const Note& n : roll().notes())
                if (selected(n.id)) low = std::min(low, n.pitch), high = std::max(high, n.pitch);
            if (low + s.by < SynthPattern::lowestPitch || high + s.by > SynthPattern::highestPitch) continue;
            change([&](Note& n) {
                n.pitch += s.by;
                for (float& g : n.glide) g += static_cast<float>(s.by);
            });
        }
    if (ui.button("legato", "LEGATO", next(110), y, 110, rowH, N::violet, false, 2.5f, any)) {
        keepWork(), remember(state());
        roll().replace(rolltools::legato(roll().notes(), chosen(), roll().fineLength()), chosen());
    }
    static constexpr struct { Panel panel; const char* name; } works[] = {{Panel::quantize, "QUANTIZE"}, {Panel::humanize, "HUMANIZE"}, {Panel::groove, "GROOVE"}, {Panel::chop, "CHOP"}};
    x += 10;
    const float each = (W - 8 - x - 3 * gap) / 4;
    for (const auto& w : works)
        if (ui.button(w.name, w.name, next(each), y, each, rowH, N::yellow, panel == w.panel, 2.5f, any)) open(w.panel);
}

// --- the roll, small ------------------------------------------------------------------------------------------------------
void RollView::overview(const Area& a)
{
    const float length = static_cast<float>(roll().fineLength());
    ui.fill(a.x, a.y, a.w, a.h, IM_COL32(12, 10, 34, 255));
    for (const Note& n : roll().notes()) {
        if (n.at >= roll().fineLength()) continue;
        const float x = a.x + static_cast<float>(n.at) / length * a.w, w = std::max(2.0f, static_cast<float>(n.span) / length * a.w);
        const float y = a.y + 2 + (a.h - 5) * static_cast<float>(SynthPattern::highestPitch - n.pitch) / static_cast<float>(SynthPattern::highestPitch - SynthPattern::lowestPitch);
        ui.fill(x, y, w, 2.5f, selected(n.id) ? N::white : voiceHues[voice % 2]);
    }
    const float steps = static_cast<float>(roll().length()), x = a.x + first / steps * a.w, w = std::min(1.0f, across / steps) * a.w;
    ui.fill(x, a.y, w, a.h, N::tint(N::white, 0.12f));
    ui.frame(x, a.y, w, a.h, N::tint(N::white, 0.8f));
    if (const double h = player.heard(voice); h >= 0.0) ui.fill(a.x + static_cast<float>(h) / steps * a.w, a.y, 3, a.h, N::white);
    ImGui::SetCursorScreenPos(ui.at(a.x, a.y));
    ImGui::InvisibleButton("overview", ImVec2(ui.across(a.w), ui.px(a.h)));
    if (ImGui::IsItemActive()) {
        first = (ui.under(ImGui::GetIO().MousePos).x - a.x) / a.w * steps - across * 0.5f;
        follow = false;
    }
}

void RollView::ruler(const Area& a)
{
    const int tps = roll().ticksPerStep(), beat = std::max(1, 24 / tps), bar = std::max(1, 96 / tps);
    const float cell = a.w / across;
    ui.dl->PushClipRect(ui.at(a.x, a.y), ui.at(a.right(), a.bottom()), true);
    ui.fill(a.x, a.y, a.w, a.h, IM_COL32(16, 13, 42, 255));
    if (regionTo > regionFrom) ui.fill(xOf(a, regionFrom), a.y, static_cast<float>(regionTo - regionFrom) / fine * cell, a.h, N::tint(N::cyan, 0.4f));
    const int every = cell > 66 ? 1 : cell * static_cast<float>(beat) > 46 ? beat : cell * static_cast<float>(bar) > 46 ? bar : bar * 4;
    for (int s = static_cast<int>(first) / every * every; static_cast<float>(s) < first + across && s < roll().length(); s += every) {
        const float x = xOf(a, static_cast<double>(s) * fine);
        const bool whole = s % bar == 0;
        ui.fill(x, a.y, 2, a.h, N::tint(whole ? N::white : N::dim, whole ? 0.8f : 0.4f));
        ui.write(whole ? std::to_string(s / bar + 1) : std::to_string(s / bar + 1) + "." + std::to_string(s % bar + 1), x + 6, a.y + a.h * 0.5f, std::max(20.0f, cell * static_cast<float>(every) - 8), whole ? 3.0f : 2.0f, whole ? N::white : N::dim, -1);
    }
    ui.dl->PopClipRect();
    // a drag chooses a stretch, and the notes that start in it
    ImGui::SetCursorScreenPos(ui.at(a.x, a.y));
    ImGui::InvisibleButton("ruler", ImVec2(ui.across(a.w), ui.px(a.h)));
    const int at = std::clamp(static_cast<int>((first + (ui.under(ImGui::GetIO().MousePos).x - a.x) / cell) * fine), 0, roll().fineLength());
    static int from = 0;
    if (ImGui::IsItemActivated()) {
        keepWork();
        from = at / (beat * fine) * beat * fine;
    }
    if (ImGui::IsItemActive()) {
        const int step = std::max(1, cell > 46 ? 1 : beat) * fine;
        regionFrom = std::min(from, at / step * step), regionTo = std::min(roll().fineLength(), std::max(from, at / step * step) + step);
        selection.clear();
        for (const Note& n : roll().notes())
            if (n.at >= regionFrom && n.at < regionTo) selection.push_back(n.id);
    }
}

void RollView::wave(const std::vector<float>& peaks, double from, double to, const Area& a, ImU32 c) const
{
    if (peaks.empty() || to <= from || a.w < 3) return;
    const int bars = std::clamp(static_cast<int>(ui.across(a.w) / 3.0f), 2, 400);
    const float w = a.w / static_cast<float>(bars), mid = a.y + a.h * 0.5f;
    for (int b = 0; b < bars; ++b) {
        const double p0 = (from + (to - from) * b / bars) * static_cast<double>(peaks.size()), p1 = (from + (to - from) * (b + 1) / bars) * static_cast<double>(peaks.size());
        float v = 0.0f;
        for (auto i = static_cast<std::size_t>(std::max(0.0, p0)); i < peaks.size() && (static_cast<double>(i) < p1 || i == static_cast<std::size_t>(std::max(0.0, p0))); ++i) v = std::max(v, peaks[i]);
        const float h = std::max(0.02f, std::min(1.0f, v)) * a.h * 0.5f;
        ui.fill(a.x + static_cast<float>(b) * w, mid - h, w * 0.75f, h * 2, c);
    }
}

void RollView::keys(const Area& a)
{
    const float h = a.h / rows;
    const bool slices = slicing();
    const bool livePlayed = live::playing(liveTarget());
    ui.dl->PushClipRect(ui.at(a.x, a.y), ui.at(a.right(), a.bottom()), true);
    const Note* one = selection.empty() ? nullptr : roll().find(selection.front());
    for (int p = static_cast<int>(std::ceil(top)); static_cast<float>(p) > top - rows - 1.0f; --p) {
        if (p < SynthPattern::lowestPitch || p > SynthPattern::highestPitch) continue;
        const float y = yOf(a, p);
        const bool lit = p == heardPitch || (livePlayed && live::held(p)), mine = one && one->pitch == p;
        const int slice = slices ? sliceOf(p) : -1;
        if (slices) {
            const ImU32 hue = slice % 2 ? N::orange : N::yellow;
            ui.fill(a.x, y + 1, a.w - 2, h - 2, slice < 0 ? IM_COL32(10, 9, 24, 255) : lit ? hue : mine ? N::tint(hue, 0.35f) : IM_COL32(28, 20, 44, 255));
            if (slice >= 0) {
                const Slicer& sl = engine.slicer();
                const double all = static_cast<double>(sl.frames());
                wave(sl.source()->peaks, sl.slice(slice).start / all, sl.slice(slice).end / all, {a.x + 64, y + 2, a.w - 70, h - 4}, lit ? N::night : hue);
                ui.write(std::to_string(slice + 1), a.x + 4, y + h * 0.5f, 54, 3.0f, lit ? N::night : N::white, -1);
            }
            continue;
        }
        const bool dark = black(p);
        ui.fill(a.x, y + 1, a.w - 2, h - 2, lit ? N::green : dark ? IM_COL32(24, 20, 52, 255) : IM_COL32(150, 146, 190, 255));
        if (h > 17 || (p % 12 == 0 && h > 11)) ui.write(noteName(p), a.x + 8, y + h * 0.5f, a.w - 20, h > 30 ? 3.0f : 2.0f, lit || !dark ? N::night : N::dim, 1);
        if (mine) ui.fill(a.x, y + 1, 8, h - 2, voiceHues[voice % 2]);
    }
    ui.dl->PopClipRect();
    ImGui::SetCursorScreenPos(ui.at(a.x, a.y));
    ImGui::InvisibleButton("keys", ImVec2(ui.across(a.w), ui.px(a.h)));
    if (ImGui::IsItemActive()) {
        const int p = static_cast<int>(std::ceil(top - (ui.under(ImGui::GetIO().MousePos).y - a.y) / h));
        if (p >= SynthPattern::lowestPitch && p <= SynthPattern::highestPitch) hear(p, newVelocity);
    } else if (ImGui::IsItemDeactivated()) {
        quiet();
    }
}

void RollView::grid(const Area& a)
{
    const int tps = roll().ticksPerStep(), beat = std::max(1, 24 / tps), bar = std::max(1, 96 / tps);
    const float h = a.h / rows, cell = a.w / across;
    const bool slices = slicing();
    ui.dl->PushClipRect(ui.at(a.x, a.y), ui.at(a.right(), a.bottom()), true);
    ui.fill(a.x, a.y, a.w, a.h, IM_COL32(14, 11, 36, 255));
    for (int p = static_cast<int>(std::ceil(top)); static_cast<float>(p) > top - rows - 1.0f; --p) {   // the rows
        const float y = yOf(a, p);
        const bool off = p < SynthPattern::lowestPitch || p > SynthPattern::highestPitch || (slices && sliceOf(p) < 0);
        if (off) ui.fill(a.x, y, a.w, h, IM_COL32(6, 5, 16, 255));
        else if (!slices && !black(p)) ui.fill(a.x, y, a.w, h, IM_COL32(24, 19, 58, 255));
        if (!slices && (p % 12 == 0 || h > 26)) ui.fill(a.x, y + h - 1, a.w, 1.5f, N::tint(N::dim, p % 12 == 0 ? 0.55f : 0.15f));
        if (slices) ui.fill(a.x, y + h - 1, a.w, 1.5f, N::tint(N::dim, 0.25f));
    }
    if (regionTo > regionFrom) ui.fill(xOf(a, regionFrom), a.y, static_cast<float>(regionTo - regionFrom) / fine * cell, a.h, N::tint(N::cyan, 0.10f));
    for (int s = static_cast<int>(first); static_cast<float>(s) <= first + across; ++s) {   // the steps
        const bool onBeat = s % beat == 0, onBar = s % bar == 0;
        if (!onBeat && cell < 9) continue;
        if (!onBar && cell * static_cast<float>(beat) < 9) continue;
        ui.fill(xOf(a, static_cast<double>(s) * fine), a.y, onBar ? 3.0f : 1.5f, a.h, N::tint(onBar ? N::violet : N::dim, onBar ? 0.9f : onBeat ? 0.5f : 0.22f));
        if (const int part = cellSize(); part > 8 && part < fine && cell / static_cast<float>(fine / part) > 14)
            for (int k = part; k < fine; k += part) ui.fill(xOf(a, static_cast<double>(s) * fine + k), a.y, 1.0f, a.h, N::tint(N::dim, 0.13f));
    }
    if (roll().length() < static_cast<int>(std::ceil(first + across))) ui.fill(xOf(a, roll().fineLength()), a.y, a.w, a.h, N::tint(N::night, 0.85f));

    const ImU32 hue = voiceHues[voice % 2];
    for (int i = 0; i < static_cast<int>(roll().notes().size()); ++i) {
        const Note& n = roll().notes()[static_cast<std::size_t>(i)];
        if (n.at >= roll().fineLength()) continue;
        const float x = xOf(a, n.at), end = xOf(a, n.finish()), w = std::max(4.0f, end - x - 1.5f);
        if (end < a.x || x > a.right()) continue;
        const bool mine = selected(n.id), on = player.sounding(voice, n.id), heard = player.poly(voice) || roll().audible(i);
        const float loud = 0.30f + 0.6f * static_cast<float>(n.velocity) / 127.0f;
        const ImU32 own = n.sound.on() ? soundHue : hue, body = on ? own : N::tint(N::mix(N::night, own, loud), 0.95f);
        if (n.glides()) {   // the line it was drawn as, a block a step
            for (int s = 0; s * fine < n.span; ++s) {
                const float x0 = xOf(a, n.at + s * fine), x1 = xOf(a, std::min(n.finish(), n.at + (s + 1) * fine)), y = yOf(a, static_cast<double>(n.pitchIn(s)));
                ui.fill(x0, y + 2, x1 - x0, h - 4, body);
                if (mine) ui.fill(x0, y + 2, x1 - x0, 3, N::white);
            }
            continue;
        }
        const float y = yOf(a, n.pitch);
        if (y > a.bottom() || y + h < a.y) continue;
        if (heard || n.sound.on()) ui.fill(x, y + 1.5f, w, h - 3, body);   // the duophonic rule leaves the others out: hollow
        // its wave: the slice's it plays, or the sound's linked to it
        if (h > 14 && w > 24) {
            if (n.sound.on()) {
                if (const auto sound = notes.audio(n.sound); sound) wave(sound->peaks, n.sound.start, 1.0, {x + 4, y + 3, w - 16, h - 6}, N::tint(N::night, 0.75f));
            } else if (const int slice = slices ? sliceOf(n.pitch) : -1; slice >= 0) {
                const Slicer& sl = engine.slicer();
                const double all = static_cast<double>(sl.frames());
                wave(sl.source()->peaks, sl.slice(slice).start / all, sl.slice(slice).end / all, {x + 4, y + 3, w - 16, h - 6}, N::tint(N::night, 0.75f));
            }
        }
        ui.frame(x, y + 1.5f, w, h - 3, mine ? N::white : N::tint(own, heard ? 1.0f : 0.55f), mine ? 3.0f : 1.5f, on || mine ? 6.0f : 0.0f);
        if (w > 30) ui.fill(x + w - 8, y + h * 0.28f, 3, h * 0.44f, N::tint(N::white, 0.7f));   // its end: here to drag
        if (!n.events.empty()) ui.fill(x + 2, y + 3, std::min(10.0f, w - 4), std::min(10.0f, h * 0.35f), eventHue);
        if (h > 24 && w > 64 && !n.sound.on() && !slices) ui.write(noteName(n.pitch), x + 14, y + h * 0.5f, std::min(w - 28, 90.0f), h > 38 ? 3.0f : 2.0f, on ? N::night : N::white, -1);
    }
    // what the finger is making
    const ImVec2 m = ui.under(ImGui::GetIO().MousePos);
    if (doing == Hand::box) {
        const float x0 = std::min(pressedAt.x, m.x), y0 = std::min(pressedAt.y, m.y);
        ui.fill(x0, y0, std::fabs(m.x - pressedAt.x), std::fabs(m.y - pressedAt.y), N::tint(N::cyan, 0.15f));
        ui.frame(x0, y0, std::fabs(m.x - pressedAt.x), std::fabs(m.y - pressedAt.y), N::cyan, 2.0f, 5.0f);
    }
    if (doing == Hand::lining)
        for (std::size_t s = 0; s < line.size(); ++s) ui.fill(xOf(a, pressedFine + static_cast<double>(s) * fine), yOf(a, static_cast<double>(line[s])) + 2, cell, h - 4, N::tint(N::violet, 0.8f));
    if (doing == Hand::pressed && pressedNote >= 0) {   // being held: a ring closing in on it
        const float t = std::clamp(static_cast<float>((ImGui::GetTime() - pressedTime) / holdSeconds), 0.0f, 1.0f);
        if (t > 0.25f) ui.dl->AddCircle(ui.at(pressedAt.x, pressedAt.y), ui.px(90.0f - 55.0f * t), N::tint(N::white, t), 32, ui.px(4.0f));
    }
    if (const double at = player.heard(voice); at >= 0.0) {
        const float x = xOf(a, at * fine);
        ui.line(x, a.y, x, a.bottom(), N::white, 3.0f, 8.0f);
    }
    const std::string owner = "roll." + std::to_string(voice);
    if (const int c = rec::Recorder::get().cursor(owner); c >= 0 && static_cast<float>(c) >= first && static_cast<float>(c) < first + across)
        widgets::recordCursor(ui.at(xOf(a, static_cast<double>(c) * fine), a.y), ui.at(xOf(a, static_cast<double>(c + 1) * fine), a.bottom()));
    if (notes.destination(voice) == MidiHub::slicerOut && engine.slicer().empty())
        ui.write("THE SLICER HAS NO SAMPLE YET: THE LOOP PAGE, SLICER", a.x + 20, a.y + 40, a.w - 40, 2.5f, N::orange);
    if (roll().notes().empty() && doing == Hand::idle) {
        ui.write("DRAW: A TAP PUTS A NOTE, A DRAG MAKES IT AS LONG", a.x + 20, a.y + a.h * 0.46f - 34, a.w - 40, 2.5f, N::tint(N::white, 0.7f));
        ui.write("DRAG A NOTE TO MOVE IT, ITS END TO MAKE IT LONGER, HOLD IT FOR ITS OPTIONS", a.x + 20, a.y + a.h * 0.46f, a.w - 40, 2.5f, N::tint(N::white, 0.7f));
        ui.write("TWO FINGERS MOVE THE ROLL, PINCHED THEY ZOOM IT", a.x + 20, a.y + a.h * 0.46f + 34, a.w - 40, 2.5f, N::tint(N::cyan, 0.7f));
    }
    ui.dl->PopClipRect();
    ui.frame(a.x, a.y, a.w, a.h, N::tint(N::violet, 0.6f));
}

// --- the hand -----------------------------------------------------------------------------------------------------------------
int RollView::hit(const Area& a, ImVec2 m, bool& end) const
{
    const auto& all = player.pattern(voice).notes();
    const float h = a.h / rows;
    int best = -1;
    float nearest = 1e9f;
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const Note& n = all[static_cast<std::size_t>(i)];
        const float x = xOf(a, n.at), to = xOf(a, n.finish()), w = to - x;
        const int s = std::clamp(static_cast<int>((first + (m.x - a.x) / a.w * across) * fine - static_cast<float>(n.at)) / fine, 0, 1 << 20);
        const float y = yOf(a, static_cast<double>(n.pitchIn(s)));
        if (m.y < y || m.y >= y + h) continue;
        // a finger is wide: a short note is taken from a little beside it
        const float reach = selected(n.id) ? 26.0f : 14.0f, away = m.x < x ? x - m.x : m.x > to ? m.x - to : 0.0f;
        if (away > (w < 60 || selected(n.id) ? reach : 0.0f)) continue;
        if (away - (selected(n.id) ? 0.5f : 0.0f) >= nearest) continue;
        nearest = away - (selected(n.id) ? 0.5f : 0.0f), best = i;
        end = w < 40 ? m.x > to - w * 0.15f : m.x > to - std::min(44.0f, w * 0.35f);
    }
    return best;
}

void RollView::pinch(const Area& a, ImVec2 p, ImVec2 q)
{
    const float dx = std::fabs(p.x - q.x), dy = std::fabs(p.y - q.y), mx = ((p.x + q.x) * 0.5f - a.x) / a.w, my = ((p.y + q.y) * 0.5f - a.y) / a.h;
    if (doing != Hand::pinch) {
        if (doing != Hand::idle && doing != Hand::pressed && doing != Hand::done) restore(before);   // it was no edit after all
        quiet();
        doing = Hand::pinch;
        pinched = {dx, dy, across, rows, static_cast<double>(first + mx * across), static_cast<double>(top - my * rows)};
        follow = false;
    }
    // along and up apart; fingers close together on one of them only move it there
    constexpr float apart = 90.0f;
    if (pinched.dx > apart) across = pinched.across * pinched.dx / std::max(30.0f, dx);
    if (pinched.dy > apart) rows = pinched.rows * pinched.dy / std::max(30.0f, dy);
    const float length = static_cast<float>(roll().length());
    across = std::clamp(across, std::min(2.0f, length), std::max(4.0f, length));
    rows = std::clamp(rows, 5.0f, static_cast<float>(SynthPattern::highestPitch - SynthPattern::lowestPitch + 1));
    first = static_cast<float>(pinched.step) - mx * across;
    top = static_cast<float>(pinched.pitch) + my * rows;
    clampView(a);
}

void RollView::tap(int at, int pitch, int note)
{
    const auto id = note >= 0 ? roll().notes()[static_cast<std::size_t>(note)].id : 0u;
    if (tool == Tool::erase) {
        if (id) remember(state()), remove({id});
        return;
    }
    if (id && tool == Tool::draw && ImGui::GetIO().MouseClickedLastCount[0] >= 2) {   // two taps take it out
        remember(state()), remove({id});
        return;
    }
    if (id) {
        if (tool != Tool::select || !selected(id)) {
            if (tool != Tool::select) selection.clear();
            selection.push_back(id);
        } else {
            selection.erase(std::remove(selection.begin(), selection.end(), id), selection.end());
        }
        return;
    }
    if (tool != Tool::draw) {
        selection.clear(), regionFrom = regionTo = -1;
        return;
    }
    if (at >= roll().fineLength()) return;
    remember(state());
    Note n;
    n.at = snapDown(at), n.span = std::max(newLength, SynthPattern::shortest), n.pitch = pitch, n.velocity = newVelocity;
    const std::uint32_t made = roll().place(std::move(n));
    selection.clear();
    if (made) selection.push_back(made);
}

void RollView::hand(const Area& a)
{
    ImGui::SetCursorScreenPos(ui.at(a.x, a.y));
    ImGui::InvisibleButton("grid", ImVec2(ui.across(a.w), ui.px(a.h)));
    const bool down = ImGui::IsItemActivated(), held = ImGui::IsItemActive();
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 m = ui.under(io.MousePos);
    const float cell = a.w / across, h = a.h / rows;
    const auto fineOf = [&](float x) { return static_cast<int>(std::floor((first + (x - a.x) / cell) * fine)); };
    const auto pitchOf = [&](float y) { return static_cast<int>(std::ceil(top - (y - a.y) / h)); };

    // the wheel, where there is one: up and down, with SHIFT along, with CTRL the zoom
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
        if (io.KeyCtrl) {
            const float at = first + (m.x - a.x) / cell;
            across = std::clamp(across * std::pow(1.15f, -io.MouseWheel), 2.0f, std::max(4.0f, static_cast<float>(roll().length())));
            first = at - (m.x - a.x) / a.w * across;
        } else if (io.KeyShift) {
            first -= io.MouseWheel * across * 0.08f, follow = false;
        } else {
            top += io.MouseWheel * 2.0f;
        }
        clampView(a);
    }

    // two fingers
    std::vector<ImVec2> others;
    for (const widgets::touch::Finger* f : widgets::touch::down()) {
        const ImVec2 s = ui.under(f->start);
        if (f->owner == 0 && s.x >= a.x && s.x < a.right() && s.y >= a.y && s.y < a.bottom()) others.push_back(ui.under(f->pos));
    }
    if (held && !others.empty()) {
        pinch(a, m, others.front());
        return;
    }
    if (doing == Hand::pinch) doing = Hand::done;   // one of them is up: the other does nothing any more
    if (!held && doing == Hand::done && others.empty()) doing = Hand::idle;

    if (down && doing == Hand::idle) {
        keepWork();
        doing = Hand::pressed;
        pressedAt = last = m;
        pressedTime = ImGui::GetTime();
        pressedEnd = false;
        pressedNote = hit(a, m, pressedEnd);
        pressedFine = std::max(0, fineOf(m.x)), pressedPitch = std::clamp(pitchOf(m.y), SynthPattern::lowestPitch, SynthPattern::highestPitch);
        before = state();
        anchor = pressedNote >= 0 ? roll().notes()[static_cast<std::size_t>(pressedNote)].id : 0;
        if (tool == Tool::erase) doing = Hand::erasing;
        else if (tool == Tool::line && pressedNote < 0) doing = Hand::lining, line.clear();
        return;
    }
    if (!held) {
        if (doing == Hand::idle || doing == Hand::done) return;
        // up again
        quiet();
        const Hand was = std::exchange(doing, Hand::idle);
        if (was == Hand::pressed) {
            tap(pressedFine, pressedPitch, pressedNote);
            return;
        }
        if (was == Hand::lining && !line.empty()) {
            const int at = roll().addGlide(pressedFine / fine, line, newVelocity, !player.poly(voice));
            selection.clear();
            if (at >= 0) selection.push_back(roll().notes()[static_cast<std::size_t>(at)].id);
            line.clear();
        }
        if (was != Hand::box && !(roll().notes() == before.notes)) remember(before);
        return;
    }
    const bool moved = std::hypot(m.x - pressedAt.x, m.y - pressedAt.y) > 14.0f;
    if (doing == Hand::pressed) {
        if (!moved) {
            if (pressedNote >= 0 && ImGui::GetTime() - pressedTime >= holdSeconds) {   // held still
                if (!selected(anchor)) selection = {anchor};
                panel = Panel::options;
                eventPage = 0;
                doing = Hand::done;
            }
            return;
        }
        if (anchor) {
            if (!selected(anchor)) selection = {anchor};
            doing = pressedEnd ? Hand::longer : Hand::moving;
        } else if (tool == Tool::draw) {
            if (pressedFine >= roll().fineLength()) { doing = Hand::done; return; }
            doing = Hand::drawing;
        } else {
            doing = Hand::box;
        }
    }
    // against an edge the roll goes on under the finger
    if (doing != Hand::erasing && doing != Hand::done) {
        const float past = m.x > a.right() - 24 ? 1.0f : m.x < a.x + 24 && first > 0.0f ? -1.0f : 0.0f;
        if (past != 0.0f) {
            const float to = std::clamp(first + past * io.DeltaTime * across * 0.6f, 0.0f, std::max(0.0f, static_cast<float>(roll().length()) - across));
            pressedAt.x -= (to - first) * cell;
            first = to;
            follow = false;
        }
        if (doing != Hand::box) {
            const float up = m.y < a.y + 10 ? 1.0f : m.y > a.bottom() - 10 ? -1.0f : 0.0f;
            const float to = std::clamp(top + up * io.DeltaTime * 9.0f, static_cast<float>(SynthPattern::lowestPitch) + rows - 1.0f, static_cast<float>(SynthPattern::highestPitch));
            pressedAt.y += (to - top) * h;
            top = to;
        }
    }
    const int by = static_cast<int>(std::lround((m.x - pressedAt.x) / cell * fine));
    switch (doing) {
    case Hand::moving: {
        const auto at = std::find_if(before.notes.begin(), before.notes.end(), [&](const Note& n) { return n.id == anchor; });
        if (at == before.notes.end()) break;
        int left = 1 << 30, right = 0, low = 127, high = 0;
        for (const Note& n : before.notes)
            if (selected(n.id)) left = std::min(left, n.at), right = std::max(right, n.at), low = std::min(low, n.pitch), high = std::max(high, n.pitch);
        int along = std::abs(m.x - pressedAt.x) < 10.0f ? 0 : snap(std::max(0, at->at + by)) - at->at;
        along = std::clamp(along, -left, std::max(0, roll().fineLength() - cellSize() - right));
        const int up = std::clamp(static_cast<int>(std::lround((pressedAt.y - m.y) / h)), SynthPattern::lowestPitch - low, SynthPattern::highestPitch - high);
        Notes all = before.notes;   // from how they were: a neighbour it was dragged over comes back
        for (Note& n : all) {
            if (!selected(n.id)) continue;
            n.at += along, n.pitch += up;
            for (float& g : n.glide) g += static_cast<float>(up);
        }
        roll().replace(std::move(all), selection);
        if (up != 0 || heardPitch >= 0) hear(std::clamp(at->pitch + up, 0, 127), at->velocity);
        break;
    }
    case Hand::longer: {
        const auto at = std::find_if(before.notes.begin(), before.notes.end(), [&](const Note& n) { return n.id == anchor; });
        if (at == before.notes.end()) break;
        const int more = std::max(at->at + std::min(cellSize(), at->span), snap(at->finish() + by)) - at->finish();
        Notes all = before.notes;
        for (Note& n : all)
            if (selected(n.id)) {
                n.span = std::max(std::min(n.span, std::max(cellSize(), SynthPattern::shortest)), n.span + more);
                while (n.glides() && static_cast<int>(n.glide.size()) * fine < n.span) n.glide.push_back(n.glide.back());
            }
        roll().replace(std::move(all), selection);
        if (const Note* n = roll().find(anchor)) newLength = n->span;   // the next one drawn is as long
        break;
    }
    case Hand::drawing: {
        restore(before);
        Note n;
        const int from = snapDown(pressedFine), to = std::max(from + std::max(cellSize(), SynthPattern::shortest), snapDown(std::max(0, fineOf(m.x))) + cellSize());
        n.at = from, n.span = to - from, n.pitch = pressedPitch, n.velocity = newVelocity;
        const std::uint32_t id = roll().place(std::move(n));
        selection.clear();
        if (id) selection.push_back(id), newLength = to - from;
        hear(pressedPitch, newVelocity);
        break;
    }
    case Hand::box: {
        selection.clear();
        const int f0 = fineOf(std::min(m.x, pressedAt.x)), f1 = fineOf(std::max(m.x, pressedAt.x)), p0 = pitchOf(std::max(m.y, pressedAt.y)), p1 = pitchOf(std::min(m.y, pressedAt.y));
        for (const Note& n : roll().notes())
            if (n.finish() > f0 && n.at <= f1 && n.pitch >= p0 && n.pitch <= p1) selection.push_back(n.id);
        break;
    }
    case Hand::lining: {
        const int at = fineOf(m.x) / fine - pressedFine / fine;
        if (at < 0 || pressedFine / fine + at >= roll().length()) break;
        float p = std::clamp(top - (m.y - a.y) / h + 0.5f, static_cast<float>(SynthPattern::lowestPitch), static_cast<float>(SynthPattern::highestPitch));
        if (snapAt != snapCount - 1) p = std::round(p);   // SNAP FREE: between the semitones too
        // steps the finger skipped are filled in, so a quick gesture leaves a line rather than dots
        const float from = line.empty() ? p : line.back();
        const auto had = line.size();
        while (static_cast<int>(line.size()) <= at) {
            const float t = static_cast<float>(line.size() - had + 1) / static_cast<float>(static_cast<std::size_t>(at) + 1 - had);
            const float v = from + (p - from) * t;
            line.push_back(snapAt != snapCount - 1 ? std::round(v) : v);
        }
        line[static_cast<std::size_t>(at)] = p;
        break;
    }
    case Hand::erasing: {
        const int parts = std::max(1, static_cast<int>(std::hypot(m.x - last.x, m.y - last.y) / 12.0f));
        for (int k = 0; k <= parts; ++k) {   // all along the way, however fast
            bool end = false;
            const float t = static_cast<float>(k) / static_cast<float>(parts);
            if (const int n = hit(a, ImVec2(last.x + (m.x - last.x) * t, last.y + (m.y - last.y) * t), end); n >= 0) remove({roll().notes()[static_cast<std::size_t>(n)].id});
        }
        last = m;
        break;
    }
    default: break;
    }
}

// --- the lane: a bar a note ----------------------------------------------------------------------------------------------------
void RollView::lane(const Area& a, const Area& side)
{
    // which: the velocity, and every event a note has
    std::vector<std::string> targets{""};
    const auto add = [&](const std::string& t) { if (std::find(targets.begin(), targets.end(), t) == targets.end()) targets.push_back(t); };
    for (const Note& n : roll().notes())
        for (const SynthPattern::Event& e : n.events) add(e.target);
    for (const std::string& t : laneAdded) add(t);
    int at = static_cast<int>(std::find(targets.begin(), targets.end(), laneTarget) - targets.begin());
    if (at >= static_cast<int>(targets.size())) at = 0, laneTarget.clear();
    const ImU32 hue = laneTarget.empty() ? voiceHues[voice % 2] : eventHue;
    if (const int by = ui.stepper("which", laneName(laneTarget), side.x, side.y, side.w, 44, hue, 2.0f)) laneTarget = targets[static_cast<std::size_t>((at + by + static_cast<int>(targets.size())) % static_cast<int>(targets.size()))];
    if (ui.button("event", "+ EVENT", side.x, side.y + 50, side.w, 40, eventHue, false, 2.0f)) {
        pickEvent();
        return;
    }
    {   // the slice of the note chosen, large; else what the lane says
        const Note* n = selection.empty() ? nullptr : roll().find(selection.front());
        const int slice = n && slicing() ? sliceOf(n->pitch) : -1;
        ui.box(side.x, side.y + 96, side.w, side.h - 96, hue);
        if (slice >= 0) {
            const Slicer& sl = engine.slicer();
            const double all = static_cast<double>(sl.frames());
            wave(sl.source()->peaks, sl.slice(slice).start / all, sl.slice(slice).end / all, {side.x + 6, side.y + 102, side.w - 12, side.h - 108}, N::yellow);
            ui.write("SLICE " + std::to_string(slice + 1), side.x + 8, side.y + 108, side.w - 16, 2.0f, N::white, -1);
        } else {
            const SynthPattern::Event* e = n ? n->event(laneTarget) : nullptr;
            const std::string v = !n ? "" : laneTarget.empty() ? std::to_string(n->velocity) : e ? valueText(laneTarget, e->value) : "NONE";
            ui.write(v.empty() ? "DRAW HERE" : v, side.x + 6, side.y + 96 + (side.h - 96) * 0.5f, side.w - 12, 2.5f, v.empty() ? N::dim : N::white);
        }
    }
    const auto valueOf = [&](const Note& n) {
        if (laneTarget.empty()) return static_cast<float>(n.velocity) / 127.0f;
        const SynthPattern::Event* e = n.event(laneTarget);
        return e ? e->value : -1.0f;
    };
    // the hand: every note's bar it passes takes the finger's height
    ImGui::SetCursorScreenPos(ui.at(a.x, a.y));
    ImGui::InvisibleButton("bars", ImVec2(ui.across(a.w), ui.px(a.h)));
    const ImVec2 m = ui.under(ImGui::GetIO().MousePos);
    if (ImGui::IsItemActivated()) {
        keepWork();
        before = state(), last = m, laneDown = true;
    }
    if (ImGui::IsItemActive() && laneDown) {
        const bool some = std::any_of(roll().notes().begin(), roll().notes().end(), [&](const Note& n) { return selected(n.id) && xOf(a, n.at) >= a.x - 1 && xOf(a, n.at) <= a.right(); });
        const float from = std::min(last.x, m.x) - 13, to = std::max(last.x, m.x) + 13;
        Notes all = roll().notes();
        bool any = false;
        for (Note& n : all) {
            const float x = xOf(a, n.at) + 5;
            if (x < from || x > to || (some && !selected(n.id))) continue;   // some are chosen: only those
            const float t = std::fabs(m.x - last.x) < 1.0f ? 1.0f : std::clamp((x - last.x) / (m.x - last.x), 0.0f, 1.0f);
            const float v = std::clamp((a.bottom() - 6 - (last.y + (m.y - last.y) * t)) / (a.h - 12), 0.0f, 1.0f);
            if (laneTarget.empty()) n.velocity = std::clamp(static_cast<int>(std::lround(v * 127.0f)), 1, 127), newVelocity = n.velocity;
            else if (tool == Tool::erase) n.dropEvent(laneTarget);
            else n.setEvent(laneTarget, v);
            any = true;
        }
        if (any) roll().replace(std::move(all));
        last = m;
    } else if (std::exchange(laneDown, false) && !(roll().notes() == before.notes)) {
        remember(before);
    }

    ui.dl->PushClipRect(ui.at(a.x, a.y), ui.at(a.right(), a.bottom()), true);
    ui.fill(a.x, a.y, a.w, a.h, IM_COL32(12, 10, 34, 255));
    const int bar = std::max(1, 96 / roll().ticksPerStep());
    for (int k = 1; k < 4; ++k) ui.fill(a.x, a.y + a.h * static_cast<float>(k) / 4, a.w, 1, N::tint(N::dim, k == 2 ? 0.35f : 0.18f));
    for (int s = static_cast<int>(first) / bar * bar; static_cast<float>(s) <= first + across; s += bar) ui.fill(xOf(a, static_cast<double>(s) * fine), a.y, 2, a.h, N::tint(N::violet, 0.6f));
    const bool bend = laneTarget == "midi:bend";
    for (const Note& n : roll().notes()) {
        if (n.at >= roll().fineLength()) continue;
        const float x = xOf(a, n.at) + 1, v = valueOf(n), w = std::clamp(xOf(a, n.finish()) - x - 3, 4.0f, 14.0f);
        if (x < a.x - 14 || x > a.right()) continue;
        const bool mine = selected(n.id);
        if (v < 0.0f) {   // it has none of this
            ui.fill(x, a.bottom() - 7, w, 3, N::tint(N::dim, 0.6f));
            continue;
        }
        const float y = a.bottom() - 6 - v * (a.h - 12), foot = bend ? a.y + a.h * 0.5f : a.bottom() - 6;
        const ImU32 c = mine ? N::white : hue;
        ui.fill(x, std::min(y, foot), w, std::max(2.0f, std::fabs(foot - y)), N::tint(c, 0.75f));
        ui.fill(x - 2, y - 3, w + 4, 6, c);
        if (laneTarget.empty()) continue;
        ui.fill(x + w, y - 1, std::max(0.0f, xOf(a, n.finish()) - x - w - 2), 2, N::tint(c, 0.6f));   // held as long as it sounds
    }
    if (const double heard = player.heard(voice); heard >= 0.0) ui.fill(xOf(a, heard * fine), a.y, 3, a.h, N::white);
    ui.dl->PopClipRect();
    ui.frame(a.x, a.y, a.w, a.h, N::tint(hue, 0.6f));
}

// --- the tools' settings -----------------------------------------------------------------------------------------------------------
void RollView::toolPanel(const Area& a)
{
    static constexpr const char* titles[] = {"", "QUANTIZE", "HUMANIZE", "GROOVE", "CHOP", ""};
    ui.group((std::string(titles[static_cast<int>(panel)]) + "  -  " +
              (baseIds.empty() && panel == Panel::chop && selection.empty() ? "CHOOSE THE NOTES TO CHOP FIRST" : live ? (selection.empty() ? "EVERY NOTE" : "THE NOTES CHOSEN") : "TOUCH A SETTING TO PUT IT ON THE NOTES")).c_str(),
             a.x, a.y, a.w, a.h, N::yellow);
    float x = a.x + 14;
    const float y = a.y + 32, h = 104, half = 49;
    bool moved = false;
    const auto next = [&](float w) { const float at = x; x += w + 10; return at; };
    const auto bar = [&](const char* id, const std::string& label, float w, ImU32 c, float& v, float low = 0.0f, float high = 1.0f, bool second = false) {
        float t = (v - low) / (high - low);
        const float at = second ? x - w - 10 : next(w);
        if (ui.bar(id, label, at, second ? y + half + 6 : y, w, half, c, t)) v = low + t * (high - low), moved = true;
    };
    const auto groovePicker = [&](const char* id, int& preset, int least, float w) {
        if (const int by = ui.stepper(id, preset > 0 ? groove::presetName(preset) : "NO GROOVE", next(w), y, w, half, N::pink, 2.5f)) {
            const int count = groove::presetCount() - least;
            preset = least + (preset - least + by + count) % count;
            moved = true;
        }
    };
    if (panel == Panel::quantize) {
        if (const int by = ui.stepper("grid", grids[quantizeGrid].name, next(260), y, 260, h, N::cyan, 3.0f)) quantizeGrid = (quantizeGrid + by + gridCount) % gridCount, moved = true;
        bar("strength", "STRENGTH " + percent(quantizeBy.strength), 420, N::green, quantizeBy.strength);
        float swing = static_cast<float>(quantizeBy.swing);
        bar("swing", "SWING " + std::to_string(quantizeBy.swing) + "%", 420, N::orange, swing, 50, 75, true);
        quantizeBy.swing = static_cast<int>(std::lround(swing));
        if (ui.button("starts", "STARTS", next(160), y, 160, h, N::violet, quantizeBy.starts, 3.0f)) quantizeBy.starts = !quantizeBy.starts, moved = true;
        if (ui.button("ends", "ENDS", next(160), y, 160, h, N::violet, quantizeBy.ends, 3.0f)) quantizeBy.ends = !quantizeBy.ends, moved = true;
    } else if (panel == Panel::humanize) {
        bar("time", "TIME " + percent(humanizeBy.time), 340, N::cyan, humanizeBy.time);
        bar("velocity", "VELOCITY " + percent(humanizeBy.velocity), 340, N::orange, humanizeBy.velocity);
        bar("lasting", "LENGTH " + percent(humanizeBy.length), 340, N::green, humanizeBy.length);
        if (ui.button("dice", "DICE", next(200), y, 200, h, N::pink, false, 4.0f)) ++humanizeBy.seed, moved = true;
    } else if (panel == Panel::groove) {
        if (ui.button("feel", "FEEL", next(130), y, 130, half, N::cyan, !generating, 2.5f) && generating) generating = false, moved = true;
        if (ui.button("make", "NEW PART", x - 140, y + half + 6, 130, half, N::cyan, generating, 2.0f) && !generating) generating = true, moved = true;
        int& preset = generating ? generateBy.preset : feelBy.preset;
        const float at = x;
        groovePicker("preset", preset, 1, 300);
        if (generating) {
            if (const int by = ui.stepper("order", rolltools::orderName(generateBy.order), at, y + half + 6, 300, half, N::violet, 2.5f))
                generateBy.order = (generateBy.order + by + rolltools::Generate::orders) % rolltools::Generate::orders, moved = true;
            bar("density", "DENSITY " + percent(generateBy.density), 260, N::green, generateBy.density, 0.05f, 1.0f);
            bar("gate", "GATE " + percent(generateBy.gate), 260, N::green, generateBy.gate, 0.05f, 1.0f, true);
            bar("vary", "VARY " + percent(generateBy.vary), 260, N::orange, generateBy.vary);
            bar("octaves", "OCTAVES " + percent(generateBy.octaves), 260, N::orange, generateBy.octaves, 0.0f, 1.0f, true);
            if (ui.button("dice", "DICE", next(150), y, 150, h, N::pink, false, 4.0f)) ++generateBy.seed, moved = true;
        } else {
            ui.write("PUTS ITS ACCENTS AND ITS TIME ON THE NOTES", at, y + half + 30, 300, 2.0f, N::dim);
            bar("level", "ACCENTS " + percent(feelBy.level), 300, N::orange, feelBy.level);
            bar("time", "TIME " + percent(feelBy.time), 300, N::cyan, feelBy.time, 0.0f, 1.0f, true);
            bar("decay", "LENGTH " + percent(feelBy.length), 300, N::green, feelBy.length);
        }
    } else {
        if (const int by = ui.stepper("parts", "INTO " + std::to_string(chopBy.parts), next(210), y, 210, h, N::cyan, 3.5f)) {
            static constexpr int counts[] = {2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32};
            int k = 0;
            for (int i = 0; i < 11; ++i) if (counts[i] <= chopBy.parts) k = i;
            chopBy.parts = counts[(k + by + 11) % 11], moved = true;
        }
        const float at = x;
        groovePicker("preset", chopBy.preset, 0, 260);
        {
            float t = chopBy.thin;
            if (ui.bar("thin", "LEAVE OUT " + percent(chopBy.thin), at, y + half + 6, 260, half, N::pink, t)) chopBy.thin = t, moved = true;
        }
        bar("gate", "GATE " + percent(chopBy.gate), 230, N::green, chopBy.gate, 0.05f, 1.0f);
        bar("amount", "GROOVE " + percent(chopBy.amount), 230, N::pink, chopBy.amount, 0.0f, 1.0f, true);
        bar("ramp", std::fabs(chopBy.ramp) < 0.03f ? "EVEN" : chopBy.ramp > 0 ? "GROWS " + percent(chopBy.ramp) : "DIES " + percent(-chopBy.ramp), 230, N::orange, chopBy.ramp, -1.0f, 1.0f);
        bar("speed", std::fabs(chopBy.speed) < 0.03f ? "STEADY" : chopBy.speed > 0 ? "FASTER " + percent(chopBy.speed) : "SLOWER " + percent(-chopBy.speed), 230, N::orange, chopBy.speed, -1.0f, 1.0f, true);
        if (std::fabs(chopBy.ramp) < 0.03f) chopBy.ramp = 0.0f;
        if (std::fabs(chopBy.speed) < 0.03f) chopBy.speed = 0.0f;
        const float at2 = next(230);
        char climb[24];
        std::snprintf(climb, sizeof climb, "CLIMB %+d", chopBy.climb);
        if (const int by = ui.stepper("climb", climb, at2, y, 230, half, N::violet, 2.5f)) chopBy.climb = std::clamp(chopBy.climb + by, -12, 12), moved = true;
        if (ui.button("walk", "WALK ITS SOUND", at2, y + half + 6, 230, half, N::violet, chopBy.walk, 2.0f)) chopBy.walk = !chopBy.walk, moved = true;
    }
    if (ui.button("keep", "KEEP", a.right() - 330, y, 155, h, N::green, live, 3.5f)) {
        keepWork();
        panel = Panel::none;
        return;
    }
    if (ui.button("cancel", "CANCEL", a.right() - 167, y, 155, h, N::red, false, 3.0f)) {
        if (live) restore(base), selection = baseIds.size() == base.notes.size() ? Ids{} : baseIds;
        live = false;
        panel = Panel::none;
        return;
    }
    if (moved) work();
}

// --- a note's options ---------------------------------------------------------------------------------------------------------------
void RollView::options(const Area& a)
{
    const Note* one = roll().find(selection.front());
    if (!one) return;
    const Note n = *one;   // what is shown; what is set goes to every note chosen
    const float y = a.y + 30, half = 44;
    {   // the note
        const Area g{a.x, a.y, 440, a.h};
        ui.group(selection.size() == 1 ? "THE NOTE" : (std::to_string(selection.size()) + " NOTES").c_str(), g.x, g.y, g.w, g.h, voiceHues[voice % 2]);
        float v = static_cast<float>(n.velocity) / 127.0f;
        if (ui.bar("velocity", "VELOCITY " + std::to_string(n.velocity), g.x + 10, y, g.w - 20, half + 8, N::orange, v)) {
            const int by = std::clamp(static_cast<int>(std::lround(v * 127.0f)), 1, 127) - n.velocity;   // several keep their differences
            change([&](Note& o) { o.velocity = std::clamp(o.velocity + by, 1, 127); });
            newVelocity = std::clamp(n.velocity + by, 1, 127);
        }
        const float w = (g.w - 30) / 2;
        if (const int by = ui.stepper("pitch", noteName(n.pitch), g.x + 10, y + 60, w, half, N::cyan, 3.0f)) change([&](Note& o) {
            o.pitch = std::clamp(o.pitch + by, SynthPattern::lowestPitch, SynthPattern::highestPitch);
            for (float& p : o.glide) p += static_cast<float>(by);
        });
        char word[32];
        std::snprintf(word, sizeof word, "LONG %.2f", static_cast<double>(n.span) / fine);
        const int small = cellSize() == 1 ? 4 : cellSize();
        if (const int by = ui.stepper("span", word, g.x + 20 + w, y + 60, w, half, N::green, 2.5f)) change([&](Note& o) { o.span = std::max(SynthPattern::shortest, o.span + by * small); });
        std::snprintf(word, sizeof word, "AT %.2f", static_cast<double>(n.at) / fine + 1.0);
        if (const int by = ui.stepper("at", word, g.x + 10, y + 112, w, half, N::violet, 2.5f)) change([&](Note& o) { o.at = std::max(0, o.at + by * small); });
        ImGui::SetCursorScreenPos(ui.at(g.x + 20 + w, y + 112));
        ImGui::InvisibleButton("hear", ImVec2(ui.across(w), ui.px(half)));
        const bool pressed = ImGui::IsItemActive();
        ui.box(g.x + 20 + w, y + 112, w, half, N::white, pressed);
        ui.write("HEAR IT", g.x + 24 + w, y + 112 + half * 0.5f, w - 8, 2.5f, N::white);
        if (ImGui::IsItemActivated()) {
            if (!n.sound.on() || !n.sound.alone) hear(n.pitch, n.velocity);
            if (n.sound.on()) notes.preview(n.sound, n.pitch, n.velocity, true);
        } else if (ImGui::IsItemDeactivated()) {
            quiet(), notes.preview({}, 60, 0, false);
        }
        if (ui.button("chop", "CHOP", g.x + 10, y + 164, w, half, N::yellow, false, 2.5f)) { open(Panel::chop); return; }
        if (ui.button("groove", "GROOVE", g.x + 20 + w, y + 164, w, half, N::yellow, false, 2.5f)) { open(Panel::groove); return; }
        if (ui.button("delete", "DELETE", g.x + 10, y + 216, w, half, N::red, false, 2.5f)) {
            remember(state()), remove(selection), selection.clear();
            return;
        }
        if (ui.button("close", "CLOSE", g.x + 20 + w, y + 216, w, half, N::white, false, 2.5f)) {
            panel = Panel::none;
            return;
        }
    }
    {   // what it holds
        const Area g{a.x + 448, a.y, 500, a.h};
        ui.group("HOLDS WHILE IT SOUNDS", g.x, g.y, g.w, g.h, eventHue);
        constexpr int shown = 4;
        const int count = static_cast<int>(n.events.size()), pages = std::max(1, (count + shown - 1) / shown);
        eventPage = std::clamp(eventPage, 0, pages - 1);
        for (int i = 0; i < shown && eventPage * shown + i < count; ++i) {
            const SynthPattern::Event& e = n.events[static_cast<std::size_t>(eventPage * shown + i)];
            const float ey = y + static_cast<float>(i) * 52;
            ImGui::PushID(i);
            float v = e.value;
            if (ui.bar("value", laneName(e.target) + " " + valueText(e.target, e.value), g.x + 10, ey, g.w - 76, half, eventHue, v)) change([&](Note& o) { o.setEvent(e.target, v); });
            if (ImGui::IsItemActivated()) laneTarget = e.target;
            const bool out = ui.button("drop", "-", g.right() - 56, ey, 46, half, N::red, false, 4.0f);
            ImGui::PopID();
            if (out) {
                change([&](Note& o) { o.dropEvent(e.target); });
                return;
            }
        }
        if (count == 0) ui.write("A KNOB, A CONTROLLER, THE BEND", g.x + 14, y + 70, g.w - 28, 2.0f, N::dim);
        if (pages > 1)
            if (const int by = ui.stepper("page", std::to_string(eventPage + 1) + " OF " + std::to_string(pages), g.x + 10, y + 216, 180, half, N::white, 2.0f)) eventPage = (eventPage + by + pages) % pages;
        if (ui.button("add", "+ LINK AN EVENT", g.x + (pages > 1 ? 200 : 10), y + 216, g.w - (pages > 1 ? 210 : 20), half, eventHue, false, 2.5f)) {
            pickEvent();
            return;
        }
    }
    // the sound it starts
    const Area g{a.x + 956, a.y, a.w - 956, a.h};
    ui.group("STARTS A LOOP OR A SAMPLE", g.x, g.y, g.w, g.h, soundHue);
    const Linked s = n.sound;
    if (ui.button("sound", s.on() ? soundName(s) + (notes.audio(s) ? "" : "  - NOT THERE") : "+ LINK A LOOP OR A SAMPLE", g.x + 10, y, s.on() ? g.w - 130 : g.w - 20, half, soundHue, s.on(), 2.5f)) {
        pickSound();
        return;
    }
    if (!s.on()) {
        ui.write("A LOOP OF A RACK OR A SOUND OF A PACK, WITH AN ENVELOPE", g.x + 14, y + 100, g.w - 28, 2.0f, N::dim);
        return;
    }
    if (ui.button("unlink", "UNLINK", g.right() - 114, y, 104, half, N::red, false, 2.0f)) {
        change([](Note& o) { o.sound = {}; });
        return;
    }
    const auto set = [&](const std::function<void(Linked&)>& to) { change([&](Note& o) { if (o.sound.on()) to(o.sound); }); };
    float x = g.x + 10;
    const float w = (g.w - 20 - 6 * gap) / 7;
    static constexpr const char* modes[Linked::modes] = {"GATE", "ONE SHOT", "TOGGLE"};
    for (int k = 0; k < Linked::modes; ++k, x += w + gap)
        if (ui.button(modes[k], modes[k], x, y + 52, w, half, N::cyan, s.mode == k, 2.0f)) set([k](Linked& o) { o.mode = k; });
    if (ui.button("around", "LOOP", x, y + 52, w, half, N::violet, s.around, 2.0f, s.mode != Linked::oneShot)) set([&](Linked& o) { o.around = !s.around; });
    x += w + gap;
    if (ui.button("sync", "IN TIME", x, y + 52, w, half, N::violet, s.sync, 2.0f, s.source == Linked::loop)) set([&](Linked& o) { o.sync = !s.sync; });
    x += w + gap;
    if (ui.button("keys", "BY KEY", x, y + 52, w, half, N::violet, s.keys, 2.0f)) set([&](Linked& o) { o.keys = !s.keys; });
    x += w + gap;
    if (ui.button("alone", s.alone ? "NO NOTE" : "+ NOTE", x, y + 52, w, half, N::violet, !s.alone, 2.0f)) set([&](Linked& o) { o.alone = !s.alone; });
    envelope({g.x + 10, y + 104, 300, 156}, s, n);
    const float r = 27, ky = y + 178, step = (g.w - 330) / 8;
    float kx = g.x + 322 + step * 0.5f;
    const auto knob = [&](const char* id, const std::string& text, float v, float def, ImU32 c, const std::function<void(Linked&, float)>& to) {
        if (ui.knob(id, id, text, kx, ky, r, c, v, def, step - 4)) set([&](Linked& o) { to(o, v); });
        kx += step;
    };
    knob("ATTACK", seconds(s.attack), knobOf(s.attack), knobOf(0.002f), N::green, [](Linked& o, float v) { o.attack = timeOf(v); });
    knob("DECAY", seconds(s.decay), knobOf(s.decay), knobOf(0.2f), N::green, [](Linked& o, float v) { o.decay = timeOf(v); });
    knob("SUST", percent(s.sustain), s.sustain, 1.0f, N::green, [](Linked& o, float v) { o.sustain = v; });
    knob("REL", seconds(s.release), knobOf(s.release), knobOf(0.05f), N::green, [](Linked& o, float v) { o.release = timeOf(v); });
    knob("LEVEL", percent(s.level), s.level / 1.5f, 1.0f / 1.5f, N::orange, [](Linked& o, float v) { o.level = v * 1.5f; });
    knob("START", percent(s.start), s.start, 0.0f, N::yellow, [](Linked& o, float v) { o.start = std::min(v, 0.99f); });
    char tune[16];
    std::snprintf(tune, sizeof tune, "%+d", s.tune);
    knob("TUNE", tune, (static_cast<float>(s.tune) + 24.0f) / 48.0f, 0.5f, N::yellow, [](Linked& o, float v) { o.tune = static_cast<int>(std::lround(v * 48.0f)) - 24; });
    if (s.source == Linked::pack) {   // whose strip it goes through; a loop's is its rack's
        if (const int by = ui.stepper("strip", std::to_string(s.rack + 1), kx - step * 0.5f, ky - 22, step - 4, 44, N::blue, 2.5f)) set([&](Linked& o) { o.rack = (s.rack + by + 8) % 8; });
        ui.write("STRIP", kx - step * 0.5f, ky - 45, step - 4, 2.0f, N::blue);
    }
}

void RollView::envelope(const Area& a, Linked s, const Note& note)
{
    ui.box(a.x, a.y, a.w, a.h, soundHue);
    if (const auto sound = notes.audio(s)) wave(sound->peaks, s.start, 1.0, {a.x + 4, a.y + 4, a.w - 8, a.h - 8}, N::tint(soundHue, 0.3f));
    // the note's own length and the release after it, drawn to scale
    const float held = static_cast<float>(note.span) / fine * static_cast<float>(roll().ticksPerStep()) / 24.0f * 60.0f / std::max(1.0f, static_cast<float>(transport.tempo()));
    const float all = std::max(0.02f, held + s.release), w = a.w - 12, h = a.h - 16;
    std::array<ImVec2, 48> points{};
    float level = 0.0f, atEnd = 0.0f;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const float t = all * static_cast<float>(i) / static_cast<float>(points.size() - 1);
        if (t < held) {
            level = t < s.attack ? t / s.attack : s.sustain + (1.0f - s.sustain) * std::exp(-4.0f * (t - s.attack) / std::max(0.001f, s.decay));
            atEnd = level;
        } else {
            level = atEnd * std::exp(-5.0f * (t - held) / std::max(0.001f, s.release));
        }
        points[i] = ui.at(a.x + 6 + w * t / all, a.y + a.h - 8 - level * h);
    }
    ui.path(points.data(), static_cast<int>(points.size()), N::white, 3.0f, 6.0f);
    const float end = a.x + 6 + w * held / all;
    ui.fill(end, a.y + 4, 2, a.h - 8, N::tint(N::yellow, 0.6f));
}

// --- the list ---------------------------------------------------------------------------------------------------------------------------
void RollView::picker(const Area& a)
{
    const auto close = [&] { groups.clear(); picked = nullptr; };
    ui.torn(pickTitle, a.x + 6, a.y + 26, a.w - 220, 3.5f, N::white, 2.0f);
    if (ui.button("cancel", "CANCEL", a.right() - 190, a.y, 190, 52, N::red, false, 3.0f)) {
        close();
        return;
    }
    const float y = a.y + 64, side = 440, each = 56, footer = 58;
    const int fit = std::max(1, static_cast<int>((a.bottom() - y - footer) / each));
    const int count = static_cast<int>(groups.size()), pages = (count + fit - 1) / fit;
    groupPage = std::clamp(groupPage, 0, std::max(0, pages - 1));
    for (int i = 0; i < fit && groupPage * fit + i < count; ++i) {
        const int g = groupPage * fit + i;
        ImGui::PushID(g);
        if (ui.button("group", groups[static_cast<std::size_t>(g)].name, a.x, y + static_cast<float>(i) * each, side, each - gap, N::cyan, g == pickGroup, 2.5f)) pickGroup = g, itemPage = 0;
        ImGui::PopID();
    }
    const float foot = y + static_cast<float>(fit) * each + 2;
    if (pages > 1)
        if (const int by = ui.stepper("groups", std::to_string(groupPage + 1) + " OF " + std::to_string(pages), a.x, foot, side, 50, N::cyan, 2.5f)) groupPage = (groupPage + by + pages) % pages;
    if (count == 0) {
        ui.write("NOTHING IS LOADED: GRAB A LOOP ON THE LOOP PAGE", a.x, y + 100, a.w, 3.0f, N::dim);
        return;
    }
    pickGroup = std::clamp(pickGroup, 0, count - 1);
    const Group& group = groups[static_cast<std::size_t>(pickGroup)];
    constexpr int columns = 4;
    const float x0 = a.x + side + 16, w = (a.right() - x0 - gap * (columns - 1)) / columns;
    const int size = static_cast<int>(group.items.size()), onPage = fit * columns, itemPages = std::max(1, (size + onPage - 1) / onPage);
    itemPage = std::clamp(itemPage, 0, itemPages - 1);
    for (int i = 0; i < onPage && itemPage * onPage + i < size; ++i) {
        const Item& item = group.items[static_cast<std::size_t>(itemPage * onPage + i)];
        ImGui::PushID(100000 + i);
        const bool tapped = ui.button("item", item.label, x0 + static_cast<float>(i / fit) * (w + gap), y + static_cast<float>(i % fit) * each, w, each - gap, N::yellow, false, 2.5f);
        ImGui::PopID();
        if (tapped) {
            const auto to = picked;
            if (to) to(item, group);
            close();
            return;
        }
    }
    if (itemPages > 1)
        if (const int by = ui.stepper("items", std::to_string(itemPage + 1) + " OF " + std::to_string(itemPages), x0, foot, a.right() - x0, 50, N::yellow, 2.5f)) itemPage = (itemPage + by + itemPages) % itemPages;
}

// --- screenshots --------------------------------------------------------------------------------------------------------------------------
void RollView::demo(const std::string& what)
{
    roll().setLength(32);
    static constexpr int bass[] = {36, 36, 48, 36, 39, 36, 46, 43}, tops[] = {60, 63, 67, 70, 67, 63, 65, 58};
    Notes all;
    for (int i = 0; i < 16; ++i) {
        Note n;
        n.pitch = (i % 2 ? tops[i / 2] : bass[i / 2]) + 12, n.at = i * 2 * fine + (i % 3 == 1 ? 14 : 0), n.span = i % 4 == 3 ? 3 * fine / 2 : fine * (1 + i % 2), n.velocity = 50 + i * 37 % 78;
        if (i % 3 == 0) n.setEvent("midi:cc74", static_cast<float>(i) / 16.0f);
        all.push_back(n);
    }
    roll().replace(std::move(all));
    top = 90.0f, rows = 40.0f;
    selection = {roll().notes()[3].id};
    if (what == "options" || what == "sound") {
        panel = Panel::options;
        if (what == "sound" && !packs.machines().empty()) {
            const Machine& m = packs.machines().front();
            Linked s;
            s.source = Linked::pack, s.bank = m.name, s.name = m.sounds.front().name, s.release = 0.2f, s.around = false;
            change([&](Note& n) { n.sound = s, n.span = 6 * fine; });
        }
    }
    if (what == "quantize") selection.clear(), open(Panel::quantize);
    if (what == "humanize") selection.clear(), open(Panel::humanize);
    if (what == "groove") selection.clear(), generating = true, open(Panel::groove);
    if (what == "chop") change([](Note& n) { n.span = 8 * fine; }), chopBy.preset = 2, chopBy.parts = 8, chopBy.ramp = -0.6f, open(Panel::chop);
    if (what == "event") pickEvent();
    if (what == "lane") laneTarget = "midi:cc74";
}
