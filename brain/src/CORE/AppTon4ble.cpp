#include "AppParts.hpp"

/// @file AppTon4ble.cpp
/// @brief The TON4BLE page's clips in the instrument: where their notes go, what their curves turn, which sequencers they hold back.

namespace {
constexpr int synthsFrom = 2 * noteroutes::hiveTracks;   // a Seq1601::Target as an engine target (HiveView::targetKind)
Ton4ble::Target engineTarget(int number)
{
    Ton4ble::Target t;
    t.where = Ton4ble::Target::engine, t.number = number;
    return t;
}
/// @brief The last two levels of a path: "WASP CUTOFF".
std::string shortPath(const parampath::Path& path)
{
    std::string out;
    for (std::size_t i = path.size() > 2 ? path.size() - 2 : 0; i < path.size(); ++i) out += (out.empty() ? "" : " ") + path[i];
    return out;
}
}  // namespace

void App::ClipPorts::on(const Ton4ble::Target& to, int note, int velocity, std::uint64_t frame)
{
    if (to.where == Ton4ble::Target::midi) {
        const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
        app.midiHub.send(to.number, {static_cast<unsigned char>(0x90 | (to.channel - 1)), static_cast<unsigned char>(note), static_cast<unsigned char>(std::clamp(velocity, 1, 127))}, delay);
    } else if (to.where == Ton4ble::Target::kit) {
        app.playTracks(app.kitTracks(to.name), note, velocity, app.engine.isRunning() ? frame : 0);
    } else if (int index = 0; HiveView::targetKind(to.number, index) == HiveView::synth) {
        app.seqNotes.noteOnAt(index, note, velocity, frame);
    } else {   // a track's sound: whichever note
        Seq1601::NoteSink::Hit hit;
        hit.target = to.number, hit.note = note, hit.velocity = velocity, hit.stepSeconds = 0.125, hit.stepFrames = 0.125 * app.engine.sampleRate();
        hit.frame = frame ? frame : app.engine.framesRendered();
        app.playHit(hit);
    }
}
void App::ClipPorts::off(const Ton4ble::Target& to, int note, std::uint64_t frame)
{
    if (to.where == Ton4ble::Target::midi) {
        const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
        app.midiHub.send(to.number, {static_cast<unsigned char>(0x80 | (to.channel - 1)), static_cast<unsigned char>(note), 0}, delay);
    } else if (int index = 0; to.where == Ton4ble::Target::engine && HiveView::targetKind(to.number, index) == HiveView::synth) {
        app.seqNotes.noteOffAt(index, note, frame);
    }   // a drum ends by itself
}
void App::ClipPorts::turn(const std::string& key, float value)
{
    int dest = 0, channel = 1, number = 0;
    if (std::sscanf(key.c_str(), "cc:%d:%d:%d", &dest, &channel, &number) == 3) {
        const int v = std::clamp(static_cast<int>(std::lround(value * 127.0f)), 0, 127);
        if (int& was = sent[key]; was != v + 1) was = v + 1, app.midiHub.controller(dest, channel, number, v);
    } else if (Parameter* p = key.rfind("param:", 0) == 0 ? app.params.find(key.substr(6)) : nullptr) {
        p->setNormalized(value);
    }
}
std::optional<float> App::ClipPorts::stands(const std::string& key)
{
    sent.erase(key);
    const Parameter* p = key.rfind("param:", 0) == 0 ? app.params.find(key.substr(6)) : nullptr;
    return p ? std::optional<float>(p->value()) : std::nullopt;
}
void App::ClipPorts::putBack(const std::string& key, float value)
{
    if (Parameter* p = app.params.find(key.substr(6))) p->set(value);
}
void App::ClipPorts::sourceStarts(const std::string& key)
{
    for (int i = 0; i < PolySeq::count; ++i)
        if (key == "seq:" + PolySeq::owner(i)) PolySeq::of(i).run = true;
}
void App::ClipPorts::start() { app.transport.play(); }

std::vector<int> App::kitTracks(const std::string& name) const
{
    for (const DrumTab& tab : drumTabs.tabs)
        if (tab.name == name) return tab.tracks;
    std::vector<int> out;
    if (name == "MAIN")
        for (int t = 0; t < static_cast<int>(sequencer.tracks().size()); ++t)
            if (sequencer.isActive(t) && drumTabs.tabOf(t) < 0) out.push_back(t);
    return out;
}

bool App::clipLets(const std::string& key, std::uint64_t frame) const
{
    if (!sourcesHeld()) return true;
    const TransportLine::Snapshot line = transport.snapshot();
    return heardAt(key, line.tickAt(frame ? static_cast<double>(frame) : static_cast<double>(transport.now())));
}

void App::pumpClips()
{
    const TransportLine::Snapshot line = transport.snapshot();
    const bool audio = engine.isRunning();
    const std::int64_t now = audio ? static_cast<std::int64_t>(engine.framesRendered()) : transport.now();
    ton4ble.pump(now, audio ? now + static_cast<std::int64_t>(0.06 * line.rate) : now, line);
}

std::vector<Ton4bleView::Source> App::clipSources()
{
    std::vector<Ton4bleView::Source> out;
    for (int v = 0; v < SynthPlayer::voiceCount; ++v)
        if (noteSources.find(NoteSource::roll, 1) && !synthPlayer.pattern(v).notes().empty()) out.push_back({"roll:" + std::to_string(v + 1), "PIANO ROLL " + std::to_string(v + 1), true});
    for (const auto& s : noteSources.all())
        if (s->kind != NoteSource::roll) out.push_back({"notes:" + s->owner(), s->name(), false});
    for (int i = 0; i < PolySeq::count; ++i) {
        if (!Seq1601::targetOffered(PolySeq::target(i))) continue;
        const std::string who = i < PolySeq::polys ? synths::name(synths::poly, i) : pathNames().place(PolySeq::owner(i));
        out.push_back({"seq:" + PolySeq::owner(i), who + " SEQUENCER", true});
    }
    if (!kitTracks("MAIN").empty()) out.push_back({"drums:MAIN", "DRUMS MAIN", false});
    for (const DrumTab& tab : drumTabs.tabs) out.push_back({"drums:" + tab.name, "DRUMS " + tab.name, false});
    for (int v = 0; v < Engine::tb303Count; ++v)
        if (const Parameter* on = params.find("tb303." + std::to_string(v + 1) + ".power"); on && on->boolValue()) out.push_back({"tb303:" + std::to_string(v + 1), "TB-303 " + std::to_string(v + 1), false});
    if (Seq1601::targetOffered(Seq1601::mc202)) out.push_back({"mc202:1", "MC-202", false});
    for (const std::string& id : runSwitches()) {   // the ACID synths' own
        const std::string who = id.substr(0, id.size() - 6);
        if (const Parameter* here = params.find(who + ".here"); here && here->boolValue()) out.push_back({"run:" + who, pathNames().place(who) + " STEPS", false});
    }
    return out;
}

std::string App::copyToClip(const std::string& key) const
{
    Ton4ble::Clip c;
    if (key.rfind("roll:", 0) == 0) {
        const int voice = std::clamp(std::atoi(key.c_str() + 5) - 1, 0, SynthPlayer::voiceCount - 1);
        const SynthPattern& p = synthPlayer.pattern(voice);
        c.to = engineTarget(synthsFrom + Seq1601::oddy1 + voice);
        for (int d = 0; d < KeyArp::divisionCount; ++d)
            if (std::fabs(KeyArp::divisionTicks(d) - p.ticksPerStep()) < 0.01) c.seq.division = d;
        c.seq.length = std::clamp(p.length(), 1, PolySeq::maxSteps);
        for (const SynthPattern::Note& n : p.notes())
            if (n.start() < c.seq.length) c.seq.put(n.start(), n.pitch, std::max(1, n.length()), n.velocity);
        return c.save();
    }
    for (int i = 0; i < PolySeq::count; ++i)
        if (key == "seq:" + PolySeq::owner(i)) {
            c.to = engineTarget(synthsFrom + PolySeq::target(i));
            c.seq.apply(PolySeq::of(i).settings());
            return c.save();
        }
    return {};
}

void App::attachClips()
{
    ton4ble.connect(clipPorts);
    session.setTon4ble(&ton4ble);
    synthPlayer.lets = [this](int voice, double tick) { return heardAt("roll:" + std::to_string(voice + 1), tick); };
    noteSources.lets = [this](const NoteSource& s, std::uint64_t frame) { return clipLets("notes:" + s.owner(), frame); };
    Ton4bleView::World& w = ton4bleView.world;
    w.targets = [this] {
        widgets::PathEntries out{{"-", {"NOTHING"}}};
        const auto kit = [&](const std::string& name) {
            Ton4ble::Target t;
            t.where = Ton4ble::Target::kit, t.name = name;
            out.push_back({t.save(), {"DRUMS", parampath::upper(name), "THE WHOLE KIT, BY NOTE"}});
        };
        if (!kitTracks("MAIN").empty()) kit("MAIN");
        for (const DrumTab& tab : drumTabs.tabs) kit(tab.name);
        for (int k = 1; k <= synthsFrom; ++k) {
            int index = 0;
            const HiveView::TargetKind kind = HiveView::targetKind(k, index);
            const int track = Sequencer::trackOf(kind == HiveView::sampler ? Sequencer::Kind::sampler : Sequencer::Kind::drumSynth, index);
            if (!sequencer.isActive(track)) continue;
            const int tab = drumTabs.tabOf(track);
            out.push_back({engineTarget(k).save(), {"DRUMS", tab < 0 ? std::string("MAIN") : parampath::upper(drumTabs.tabs[static_cast<std::size_t>(tab)].name), parampath::upper(pathNames().track(track))}});
        }
        for (int t = 1; t < Seq1601::targetCount; ++t) {
            if (!Seq1601::targetOffered(t)) continue;
            const synths::Id s = Seq1601::synthOf(t);
            const bool chipOne = t >= Seq1601::chip1 && t <= Seq1601::chip8;
            const std::string page = chipOne ? "CHIP" : s.kind == synths::poly ? "POLY" : s.kind >= 0 || (t >= Seq1601::tb1 && t <= Seq1601::tb4) || t == Seq1601::mc202 ? "ACID" : t >= Seq1601::fx1 && t < Seq1601::moreSynths ? "EFFECTS" : "MORE";
            out.push_back({engineTarget(synthsFrom + t).save(), {page, chipOne ? pathNames().place("chip." + std::to_string(t - Seq1601::chip1 + 1)) : Seq1601::targetName(t)}});
        }
        for (const int d : MidiHub::outputChoices(0))
            if (MidiHub::isDevice(d) || (d >= MidiHub::extA && d <= MidiHub::extD)) out.push_back({"midi:" + std::to_string(d), {"MIDI OUT", MidiHub::destinationName(d)}});
        return out;
    };
    w.targetName = [this](const Ton4ble::Target& t) -> std::string {
        if (t.where == Ton4ble::Target::kit) return "KIT " + t.name;
        if (t.where == Ton4ble::Target::midi) return MidiHub::destinationName(t.number);
        int index = 0;
        const HiveView::TargetKind kind = HiveView::targetKind(t.number, index);
        if (kind == HiveView::synth && index >= Seq1601::chip1 && index <= Seq1601::chip8)
            return std::to_string(index - Seq1601::chip1 + 1) + ":" + chip::typeName(engine.chips().type(index - Seq1601::chip1));   // short: "2:SID 6581"
        if (kind == HiveView::sampler || kind == HiveView::drum) return pathNames().track(Sequencer::trackOf(kind == HiveView::sampler ? Sequencer::Kind::sampler : Sequencer::Kind::drumSynth, index));
        return HiveView::targetName(t.number);
    };
    w.knobs = [this] {
        widgets::PathEntries out;
        for (widgets::PathEntry& e : routeTargets())
            if (e.key.rfind("param:", 0) == 0) out.push_back(std::move(e));
        for (const int d : MidiHub::outputChoices(0))
            if (d != MidiHub::off) out.push_back({"cc:" + std::to_string(d), {"MIDI CONTROLLER", MidiHub::destinationName(d)}});
        return out;
    };
    w.knobName = [this](const std::string& key) -> std::string {
        int dest = 0, channel = 1, number = 0;
        if (std::sscanf(key.c_str(), "cc:%d:%d:%d", &dest, &channel, &number) == 3) return std::string(MidiHub::destinationName(dest)) + " CC " + std::to_string(number);
        return shortPath(routePath(key));
    };
    w.sources = [this] { return clipSources(); };
    w.copy = [this](const std::string& key) { return copyToClip(key); };
    w.play = [this](const Ton4ble::Target& to, int note, int velocity) {
        if (to.where == Ton4ble::Target::none) return;
        if (velocity > 0) clipPorts.on(to, note, velocity, 0);
        else clipPorts.off(to, note, 0);
    };
}
