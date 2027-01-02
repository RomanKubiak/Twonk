#include "AppParts.hpp"

#include "LOOP/LoopFiles.hpp"
#include "ROLL/NoteSampler.hpp"

#include <numeric>

/// @file AppArrange.cpp
/// @brief The ARRANGE page's song in the instrument: its messages, its sound files, the sequencers it holds back, where PLAY starts.

namespace {
constexpr int synthsFrom = 2 * noteroutes::hiveTracks;   // a Seq1601::Target as an engine target (HiveView::targetKind)
bool endsWith(const std::string& s, const std::string& end) { return s.size() > end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0; }
}  // namespace

void App::SongPorts::message(const Ton4ble::Target& to, const std::vector<unsigned char>& bytes, std::uint64_t frame)
{
    if (bytes.empty()) return;
    const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
    if (to.where == Ton4ble::Target::midi) {
        std::vector<unsigned char> own = bytes;
        if (own[0] < 0xf0) own[0] = static_cast<unsigned char>((own[0] & 0xf0) | (to.channel - 1));
        app.midiHub.send(to.number, own, delay);
    } else if (int index = 0; to.where == Ton4ble::Target::engine && HiveView::targetKind(to.number, index) == HiveView::synth) {
        const int d1 = bytes.size() > 1 ? bytes[1] : 0, d2 = bytes.size() > 2 ? bytes[2] : 0, kind = bytes[0] & 0xf0;
        if (bytes[0] >= 0xf0) app.systemMessage(index, bytes, delay);
        else if (kind == 0x90 && d2 > 0) app.seqNotes.noteOnAt(index, d1, d2, frame);
        else if (kind == 0x90 || kind == 0x80) app.seqNotes.noteOffAt(index, d1, frame);
        else app.seqNotes.shortAt(index, kind, d1, d2, frame);
    }
}
void App::SongPorts::clips(int what, int a, int b)
{
    if (what == Arrange::Event::set) app.ton4ble.launchSet(std::clamp(a, 0, Ton4ble::rows - 1));
    else if (what == Arrange::Event::launch) app.ton4ble.launch(std::clamp(a, 0, Ton4ble::columns - 1), std::clamp(b, 0, Ton4ble::rows - 1));
    else app.ton4ble.stopAll();
}
double App::SongPorts::seconds(const std::string& file)
{
    const auto sound = app.clipAudio.get(file);
    return sound ? sound->seconds : 0.0;
}
bool App::SongPorts::play(const Arrange::Sound& s)
{
    const auto sound = app.clipAudio.get(s.file);
    if (!sound) return false;
    NoteSampler::Start n;
    n.left = sound->left.data(), n.right = sound->right.data(), n.frames = static_cast<std::uint32_t>(sound->left.size());
    n.key = s.key, n.frame = s.frame, n.rate = s.speed, n.gain = s.gain, n.attack = s.attack, n.release = s.release, n.rack = s.strip;
    n.from = static_cast<std::uint32_t>(std::clamp(s.into / std::max(0.001, sound->seconds), 0.0, 1.0) * static_cast<double>(n.frames));
    if (n.from + 4 >= n.frames) return true;   // nothing of it is left
    app.engine.clipSampler().start(n, sound);
    return true;
}
void App::SongPorts::stop(std::uint64_t key, std::uint64_t frame) { app.engine.clipSampler().stop(key, frame); }
void App::SongPorts::ended() { app.transport.stop(); }

bool App::heardAt(const std::string& key, double tick) const { return ton4ble.passes(key, tick) && arrange.passes(key, tick); }
bool App::sourcesHeld() const { return ton4ble.hasSources() || arrange.holds(); }

void App::locate(double tick)
{
    arrange.cursor = std::max(0.0, tick);
    if (transport.state() == Transport::State::stopped) return;
    playAgain = transport.isPlaying();   // the frame after it has stopped: every sequencer hears of it
    transport.stop();
}

void App::pumpArrange()
{
    if (const Parameter* p = params.find("transport.song")) arrange.turn(p->boolValue());
    transport.setStart(arrange.on() ? arrange.cursor : 0.0);
    std::vector<std::string> files;
    unsigned strips = 0;
    for (const Arrange::Track& t : arrange.song.tracks)
        for (const Arrange::Clip& c : t.clips)
            if (c.kind == Arrange::Clip::audio) files.push_back(c.key), strips |= 1u << std::clamp(t.strip, 0, Arrange::strips - 1);
    clipAudio.root = sessionsRoot;
    clipAudio.poll(files, engine.isRunning() ? static_cast<unsigned>(engine.sampleRate()) : engine.looper().rate() ? engine.looper().rate() : 48000u);
    engine.clipSampler().used = strips;
    engine.clipSampler().poll();

    const TransportLine::Snapshot line = transport.snapshot();
    const bool audio = engine.isRunning();
    const std::int64_t now = audio ? static_cast<std::int64_t>(engine.framesRendered()) : transport.now();
    arrange.pump(now, audio ? now + static_cast<std::int64_t>(0.06 * line.rate) : now, line, transport.state() == Transport::State::stopped);
    holdSources(line, now);
}

void App::holdSources(const TransportLine::Snapshot& line, std::int64_t now)
{
    const double tick = line.tickAt(static_cast<double>(now)), soon = line.tickAt(static_cast<double>(now) + 0.02 * line.rate);
    const bool plays = line.running;
    // the 303s play by themselves in the audio: they are told the steps they are heard in
    for (int v = 0; v < Engine::tb303Count; ++v) {
        const std::string key = "tb303:" + std::to_string(v + 1);
        constexpr double ever = 1e18;
        double from = -ever, to = ever;
        // also before it plays: the audio starts sooner than the next frame is here
        const bool waits = transport.state() == Transport::State::stopped;
        const auto heard = [&](std::int64_t n) { const double t = 6.0 * static_cast<double>(n); return waits ? arrange.willPass(key, t + 0.01) : heardAt(key, t); };
        if ((plays || waits) && (ton4ble.owns(key) || arrange.holds())) {
            const double start = waits ? arrange.cursor : tick;
            const auto first = static_cast<std::int64_t>(std::floor(start / 6.0));
            const auto last = first + static_cast<std::int64_t>(std::ceil(0.13 * line.rate * line.ticksPerFrame() / 6.0)) + 1;
            std::int64_t n = first;
            while (n <= last && !heard(n)) ++n;
            if (n > last) from = to = ever;
            else {
                if (n > first) from = 6.0 * static_cast<double>(n);
                while (n <= last && heard(n)) ++n;
                if (n <= last) to = 6.0 * static_cast<double>(n);
            }
        }
        engine.setTb303Window(v, from, to);
    }
    if (!heardAt("mc202:1", soon) && plays) engine.mc202().transportRunning.store(false, std::memory_order_relaxed);
    // a POLY or a CHIP sequencer has a switch of its own: on, once the song has a clip of it
    if (plays && arrange.on())
        for (int i = 0; i < PolySeq::count; ++i)
            if (arrange.owns("seq:" + PolySeq::owner(i))) PolySeq::of(i).run = true;
    // and the ACID synths' are switched
    for (const std::string& id : runSwitches()) {
        Parameter* const p = params.find(id);
        const std::string key = "run:" + id.substr(0, id.size() - 6);
        const auto held = runHeld.find(id);
        const bool ours = plays && p && (ton4ble.owns(key) || (arrange.on() && (arrange.owns(key) || (arrange.othersRest && (held != runHeld.end() ? held->second : p->value()) > 0.5f))));
        if (ours) {
            if (held == runHeld.end()) runHeld[id] = p->value();
            if (const float want = heardAt(key, soon) ? 1.0f : 0.0f; p->value() != want) p->set(want);
        } else if (held != runHeld.end()) {
            if (p) p->set(held->second);
            runHeld.erase(held);
        }
    }
}

const std::vector<std::string>& App::runSwitches()
{
    static std::vector<std::string> ids;
    static int seen = -1;
    if (seen != params.count()) {
        seen = params.count(), ids.clear();
        for (int i = 0; i < seen; ++i)
            if (endsWith(params.at(i).id(), ".sqrun")) ids.push_back(params.at(i).id());
    }
    return ids;
}

int App::drumNote(int track)
{
    switch (Sequencer::kindOf(track)) {
    case Sequencer::Kind::sampler: {
        const int machine = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
        const int sound = machine < 0 ? -1 : packs.clampSound(machine, params.at(trackParamIndex(track, pSound)).intValue());
        return sound < 0 ? -1 : packs.machines()[static_cast<std::size_t>(machine)].sounds[static_cast<std::size_t>(sound)].note;
    }
    case Sequencer::Kind::midi: return params.at(trackParamIndex(track, pMidiNote)).intValue();
    case Sequencer::Kind::machine: {
        const drm::Sound* sound = drm::soundOf(Sequencer::slotOf(track));
        return sound ? sound->note : -1;
    }
    default: return -1;
    }
}

bool App::patternNotes(const std::string& key, Arrange::Clip& out, Ton4ble::Target& to)
{
    out.kind = Arrange::Clip::notes, out.list.clear(), out.offset = 0.0;
    if (key.rfind("drums:", 0) == 0) {
        const std::string tab = key.substr(6);
        const std::vector<int> tracks = kitTracks(tab);
        // each track's note, as playTracks reads it: its own if no other has it, else its place from 36 up
        std::vector<int> own;
        for (const int t : tracks) own.push_back(drumNote(t));
        std::int64_t round = 24;
        for (const int t : tracks) {
            const Track& k = sequencer.tracks()[static_cast<std::size_t>(t)];
            const std::int64_t ticks = static_cast<std::int64_t>(Track::divisions[static_cast<std::size_t>(k.division())].ticksPerStep) * std::max(1, k.length());
            round = std::min<std::int64_t>(std::lcm(round, ticks), static_cast<std::int64_t>(16.0 * Arrange::bar));
        }
        out.content = static_cast<double>(round);
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            const Track& k = sequencer.tracks()[static_cast<std::size_t>(tracks[i])];
            const int place = 36 + static_cast<int>(i), step = Track::divisions[static_cast<std::size_t>(k.division())].ticksPerStep;
            const bool alone = own[i] >= 0 && std::count(own.begin(), own.end(), own[i]) == 1;
            const int note = alone || std::count(own.begin(), own.end(), place) ? own[i] : place;
            if (note < 0 || note > 127) continue;
            for (std::int64_t at = 0; at < round; at += step) {
                const int which = static_cast<int>(at / step) % std::max(1, k.length());
                if (!k.step(which)) continue;
                const Track::Step s = k.playing(which, at);
                const double swing = which % 2 ? static_cast<double>(k.swing() - 50) / 50.0 : 0.0;
                const int hits = std::max(1, s.ratchet);
                for (int h = 0; h < hits; ++h)
                    out.list.push_back({std::max(0.0, static_cast<double>(at) + (static_cast<double>(s.nudge) + swing) * step + static_cast<double>(step) * h / hits), static_cast<double>(step) / hits, note, std::clamp(static_cast<int>(std::lround(static_cast<double>(s.level) * 127.0)), 1, 127)});
            }
        }
        to = {}, to.where = Ton4ble::Target::kit, to.name = tab;
    } else if (key.rfind("tb303:", 0) == 0) {
        const std::string p = "tb303." + key.substr(6);
        const auto knob = [&](int which) {
            const Parameter* q = params.find(p + "." + Tb303::key(which));
            return q ? Tb303::toUnits(which, q->value()) : Tb303::toUnits(which, Tb303::defaultPosition(which));
        };
        const auto field = [&](int step, const char* name) {
            const Parameter* q = params.find(p + ".step." + std::to_string(step + 1) + "." + name);
            return q ? q->intValue() : 0;
        };
        const int length = std::clamp(static_cast<int>(knob(Tb303::length)), 1, Tb303::steps);
        out.content = 6.0 * length;
        for (int s = 0; s < length; ++s) {
            if (field(s, "tie") && !out.list.empty()) { out.list.back().length = 6.0 * s + 3.0 - out.list.back().at; continue; }
            if (!field(s, "gate")) continue;
            const bool slides = field(s, "slide") && field((s + 1) % length, "gate");
            out.list.push_back({6.0 * s, slides ? 6.5 : 3.0, std::clamp(48 + field(s, "key") + 12 * field(s, "oct") + static_cast<int>(knob(Tb303::transpose)), 0, 127), field(s, "accent") ? 127 : 96});
        }
        to = {}, to.where = Ton4ble::Target::engine, to.number = synthsFrom + Seq1601::tb1 + std::atoi(key.c_str() + 6) - 1;
    } else if (const std::string text = copyToClip(key); !text.empty()) {
        Ton4ble::Clip c;
        c.load(text);
        const double step = KeyArp::divisionTicks(c.seq.division);
        const int length = std::max(1, c.seq.length);
        out.content = step * length;
        for (int s = 0; s < length; ++s) {
            const int from = c.seq.position(s);
            for (const auto& lane : c.seq.notes())
                if (const PolySeq::Note& n = lane[static_cast<std::size_t>(from)]; n.pitch >= 0)
                    out.list.push_back({step * s, step * (n.length - 1 + static_cast<double>(c.seq.gate)), std::clamp(n.pitch + c.seq.transpose, 0, 127), n.velocity});
        }
        to = c.to;
    }
    std::stable_sort(out.list.begin(), out.list.end(), [](const Arrange::Note& a, const Arrange::Note& b) { return a.at < b.at; });
    return !out.list.empty();
}

void App::attachArrange()
{
    arrange.connect(songPorts);
    session.setArrange(&arrange);
    ArrangeView::World& w = arrangeView.world;
    w.clips = &ton4bleView.world;
    w.locate = [this](double tick) { locate(tick); };
    w.playing = [this] { return transport.isPlaying(); };
    w.toggle = [this] {
        if (Parameter* p = params.find("transport.song")) p->set(p->boolValue() ? 0.0f : 1.0f);
    };
    w.sound = [this](const std::string& file) { return clipAudio.get(file); };
    w.soundError = [this](const std::string& file) { return clipAudio.state(file) == ClipAudio::failed ? clipAudio.error(file) : std::string(); };
    w.tempo = [this] { return transport.tempo(); };
    w.turned = [this](const std::string& key) -> float {
        const Parameter* p = key.rfind("param:", 0) == 0 ? params.find(key.substr(6)) : nullptr;
        return p ? p->normalized() : 0.5f;
    };
    w.valueText = [this](const std::string& key, float v) -> std::string {
        const Parameter* p = key.rfind("param:", 0) == 0 ? params.find(key.substr(6)) : nullptr;
        char text[32];
        if (!p) std::snprintf(text, sizeof text, "%d", static_cast<int>(std::lround(v * 127.0f)));
        else if (const float u = p->min() + v * (p->max() - p->min()); p->max() - p->min() > 20.0f) std::snprintf(text, sizeof text, "%.0f", static_cast<double>(u));
        else std::snprintf(text, sizeof text, "%.2f", static_cast<double>(u));
        return text;
    };
    w.patternNotes = [this](const std::string& key, Arrange::Clip& out, Ton4ble::Target& to) { return patternNotes(key, out, to); };
    w.send = [this](const Ton4ble::Target& to, const Arrange::Event& e) {
        std::vector<unsigned char> bytes;
        if (e.what == Arrange::Event::value) { if (!e.key.empty()) songPorts.turn(e.key, e.v); }
        else if (e.what >= Arrange::Event::set) songPorts.clips(e.what, e.a, e.b);
        else songPorts.message(to, Arrange::bytesOf(e), 0);
    };
    w.files = [this] {
        widgets::PathEntries out;
        for (int r = 0; r < Looper::maxRacks; ++r) {
            if (!engine.looper().rackActive(r)) continue;
            const auto loops = engine.looper().loops(r);
            for (std::size_t i = 0; i < loops.size(); ++i) out.push_back({"loop:" + std::to_string(r) + ":" + std::to_string(i), {"LOOP RACKS", "RACK " + std::to_string(r + 1), "LOOP " + std::to_string(i + 1)}});
        }
        if (sessionsRoot.empty()) return out;
        for (const char* folder : {"loops", "audio", "samples", "recordings"})
            for (const std::string& path : loopfiles::audioFiles((std::filesystem::path(sessionsRoot) / folder).string())) {
                const std::filesystem::path p(path);
                const std::string up = p.parent_path().filename().string();
                std::vector<std::string> levels = {parampath::upper(folder)};
                if (up != folder) levels.push_back(parampath::upper(up));
                levels.push_back(parampath::upper(p.stem().string()));
                out.push_back({clipAudio.named(path), levels});
            }
        return out;
    };
    w.takeFile = [this](const std::string& key, double& beats) -> std::string {
        int rack = 0, loop = 0;
        beats = 0.0;
        if (std::sscanf(key.c_str(), "loop:%d:%d", &rack, &loop) != 2) return key;
        const auto loops = engine.looper().loops(rack);
        if (loop < 0 || loop >= static_cast<int>(loops.size()) || sessionsRoot.empty()) return {};
        // a loop is in memory only: as a file it stays with the song
        const std::filesystem::path folder = std::filesystem::path(sessionsRoot) / "loops" / "arrange";
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        for (int n = 1; n < 10000; ++n) {
            const std::filesystem::path file = folder / ("rack" + std::to_string(rack + 1) + "-loop" + std::to_string(loop + 1) + "-" + std::to_string(n) + ".wav");
            if (std::filesystem::exists(file)) continue;
            const Looper::Loop& l = *loops[static_cast<std::size_t>(loop)];
            if (!loopfiles::writeWav(file.string(), engine.looper().rate(), l.left, l.right)) return {};
            beats = l.beats;
            return clipAudio.named(file.string());
        }
        return {};
    };
}
