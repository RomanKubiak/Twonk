#include "Arrange.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>
#include <sstream>

/// @file Arrange.cpp
/// @brief The song: its writing, its way along the transport, its session lines.

namespace {
constexpr double hair = 1e-6;
std::string number(double v)
{
    char t[40];
    std::snprintf(t, sizeof t, "%.9g", v);
    return t;
}
/// @brief @p v brought into 0 .. @p round by whole turns.
double round_(double v, double round) { return round > 0.0 ? v - std::floor(v / round + hair) * round : v; }
std::string signature(const Arrange::Track& t, const Arrange::Clip& c)
{
    return c.key + "|" + number(c.from) + "|" + number(c.length) + "|" + number(c.offset) + "|" + number(c.into) + "|" + number(c.beats) + "|" + number(c.gain) + "|" +
           number(c.fadeIn) + "|" + number(c.fadeOut) + "|" + std::to_string(c.around) + "|" + std::to_string(t.strip);
}
}  // namespace

const char* Arrange::whatName(int what)
{
    static constexpr const char* names[Event::whats] = {"CONTROLLER", "PROGRAM", "PITCH BEND", "PRESSURE", "MESSAGE", "SET A VALUE", "START A SET", "START A CLIP", "STOP THE CLIPS"};
    return names[std::clamp(what, 0, Event::whats - 1)];
}

std::vector<unsigned char> Arrange::bytesOf(const std::string& hex)
{
    std::string digits;
    for (const char c : hex)
        if (std::isxdigit(static_cast<unsigned char>(c))) digits += c;
    if (digits.size() < 2 || digits.size() % 2 != 0) return {};
    std::vector<unsigned char> out;
    for (std::size_t i = 0; i < digits.size(); i += 2) out.push_back(static_cast<unsigned char>(std::strtol(digits.substr(i, 2).c_str(), nullptr, 16)));
    const int status = out[0];
    if (status < 0x80) return {};
    const auto data = [&](std::size_t from, std::size_t to) { return std::all_of(out.begin() + static_cast<std::ptrdiff_t>(from), out.begin() + static_cast<std::ptrdiff_t>(to), [](unsigned char b) { return b < 0x80; }); };
    if (status == 0xF0) return out.size() >= 3 && out.back() == 0xF7 && data(1, out.size() - 1) ? out : std::vector<unsigned char>{};
    std::size_t needs = 3;
    if ((status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 || status == 0xF1 || status == 0xF3) needs = 2;
    else if (status == 0xF6 || status >= 0xF8) needs = 1;
    else if (status == 0xF4 || status == 0xF5 || status == 0xF7) return {};
    return out.size() == needs && data(1, out.size()) ? out : std::vector<unsigned char>{};
}

// --- writing ------------------------------------------------------------------------------------------------
std::vector<unsigned char> Arrange::bytesOf(const Event& e)
{
    const auto byte = [](int v) { return static_cast<unsigned char>(std::clamp(v, 0, 127)); };
    switch (e.what) {
    case Event::controller: return {0xB0, byte(e.a), byte(e.b)};
    case Event::program: return {0xC0, byte(e.b)};
    case Event::bend: return {0xE0, static_cast<unsigned char>(std::clamp(e.b, 0, 16383) & 127), static_cast<unsigned char>(std::clamp(e.b, 0, 16383) >> 7)};
    case Event::pressure: return {0xD0, byte(e.b)};
    case Event::message: return bytesOf(e.key);
    default: return {};
    }
}

Arrange::Track* Arrange::track(unsigned id)
{
    for (Track& t : song.tracks)
        if (t.id == id) return &t;
    return nullptr;
}
Arrange::Clip* Arrange::clip(unsigned id, Track** in)
{
    for (Track& t : song.tracks)
        for (Clip& c : t.clips)
            if (c.id == id) {
                if (in) *in = &t;
                return &c;
            }
    return nullptr;
}
Arrange::Track& Arrange::add(int kind, int after)
{
    Track t;
    t.kind = static_cast<Track::Kind>(std::clamp(kind, 0, Track::kinds - 1));
    t.id = fresh();
    t.hue = static_cast<int>(song.tracks.size()) % 8;
    const int size = static_cast<int>(song.tracks.size());
    const int at = after < 0 || after >= size ? size : after + 1;
    return *song.tracks.insert(song.tracks.begin() + at, std::move(t));
}

void Arrange::sort(Track& t)
{
    const auto earlier = [](const auto& x, const auto& y) { return x.at < y.at; };
    std::stable_sort(t.clips.begin(), t.clips.end(), [](const Clip& x, const Clip& y) { return x.from < y.from; });
    std::stable_sort(t.events.begin(), t.events.end(), earlier);
    std::stable_sort(t.points.begin(), t.points.end(), earlier);
}

double Arrange::contentTicks(const Clip& c) const
{
    if (c.kind == Clip::notes) return std::max(1.0, c.content);
    if (c.kind == Clip::pattern) return c.length;
    if (c.beats > 0.0) return c.beats * beat;
    return ports ? ports->seconds(c.key) * tempo / 60.0 * beat : 0.0;
}

Arrange::Clip Arrange::part(const Clip& c, double from, double to) const
{
    Clip p = c;
    from = std::max(from, c.from), to = std::min(to, c.to());
    const double gone = from - c.from;
    p.from = from, p.length = std::max(0.0, to - from);
    if (gone > hair) {
        p.fadeIn = 0.0f;
        if (c.kind == Clip::notes) p.offset = round_(c.offset + gone, std::max(1.0, c.content));
        else if (c.kind == Clip::audio && c.beats > 0.0) p.offset = c.around ? round_(c.offset + gone, c.beats * beat) : c.offset + gone;
        else if (c.kind == Clip::audio) {
            p.into = c.into + gone / beat * 60.0 / tempo;
            if (const double all = c.around && ports ? ports->seconds(c.key) : 0.0; all > 0.0) p.into = round_(p.into, all);
        }
    }
    if (to < c.to() - hair) p.fadeOut = 0.0f;
    return p;
}

void Arrange::clear(Track& t, double from, double to)
{
    std::vector<Clip> kept;
    for (const Clip& o : t.clips) {
        if (o.to() <= from + hair || o.from >= to - hair) { kept.push_back(o); continue; }
        const bool front = o.from < from - hair;
        if (front) kept.push_back(part(o, o.from, from));
        if (o.to() > to + hair) {
            kept.push_back(part(o, to, o.to()));
            if (front) kept.back().id = fresh();
        }
    }
    t.clips = std::move(kept);
}

Arrange::Clip& Arrange::place(Track& t, Clip c)
{
    c.from = std::max(0.0, c.from), c.length = std::max(1.0, c.length);
    if (c.id == 0) c.id = fresh();
    clear(t, c.from, c.to());
    const unsigned id = c.id;
    t.clips.push_back(std::move(c));
    sort(t);
    return *clip(id);
}

void Arrange::cut(Track& t, double at)
{
    for (std::size_t i = 0; i < t.clips.size(); ++i) {
        const Clip whole = t.clips[i];
        if (at <= whole.from + hair || at >= whole.to() - hair) continue;
        t.clips[i] = part(whole, whole.from, at);
        Clip rest = part(whole, at, whole.to());
        rest.id = fresh();
        t.clips.insert(t.clips.begin() + static_cast<std::ptrdiff_t>(i) + 1, std::move(rest));
        return;
    }
}

Arrange::Clip Arrange::pulled(const Clip& c, double from) const
{
    from = std::max(0.0, from);
    if (from >= c.from) return part(c, std::min(from, c.to() - 1.0), c.to());
    double more = c.from - from;
    Clip p = c;
    if (c.kind == Clip::notes) p.offset = round_(c.offset - more + std::ceil(more / std::max(1.0, c.content)) * std::max(1.0, c.content), std::max(1.0, c.content));
    else if (c.kind == Clip::audio && c.beats > 0.0) more = std::min(more, c.offset), p.offset = c.offset - more;
    else if (c.kind == Clip::audio) more = std::min(more, c.into * tempo / 60.0 * beat), p.into = std::max(0.0, c.into - more / beat * 60.0 / tempo);
    p.from = c.from - more, p.length = c.length + more;
    return p;
}

void Arrange::insertTime(double at, double length)
{
    const auto later = [&](double& t) { if (t >= at - hair) t += length; };
    for (Track& t : song.tracks) {
        cut(t, at);
        for (Clip& c : t.clips) later(c.from);
        for (Event& e : t.events) later(e.at);
        for (Point& p : t.points) later(p.at);
    }
    for (Marker& m : song.markers) later(m.at);
}
void Arrange::removeTime(double from, double to)
{
    const double gone = to - from;
    if (gone <= 0.0) return;
    const auto sooner = [&](double& t) { if (t >= to - hair) t -= gone; };
    const auto within = [&](const auto& x) { return x.at >= from - hair && x.at < to - hair; };
    for (Track& t : song.tracks) {
        clear(t, from, to);
        for (Clip& c : t.clips) sooner(c.from);
        t.events.erase(std::remove_if(t.events.begin(), t.events.end(), within), t.events.end());
        t.points.erase(std::remove_if(t.points.begin(), t.points.end(), within), t.points.end());
        for (Event& e : t.events) sooner(e.at);
        for (Point& p : t.points) sooner(p.at);
    }
    song.markers.erase(std::remove_if(song.markers.begin(), song.markers.end(), within), song.markers.end());
    for (Marker& m : song.markers) sooner(m.at);
}
void Arrange::repeat(double from, double to)
{
    const double length = to - from;
    if (length <= 0.0) return;
    insertTime(to, length);
    for (Track& t : song.tracks) {
        const Track was = t;
        for (const Clip& c : was.clips) {
            if (c.to() <= from + hair || c.from >= to - hair) continue;
            Clip again = part(c, from, to);
            again.id = 0, again.from += length;
            place(t, again);
        }
        for (Event e : was.events)
            if (e.at >= from - hair && e.at < to - hair) e.at += length, t.events.push_back(e);
        for (Point p : was.points)
            if (p.at >= from - hair && p.at < to - hair) p.at += length, t.points.push_back(p);
        sort(t);
    }
}

double Arrange::length() const
{
    double end = 0.0;
    for (const Track& t : song.tracks) {
        for (const Clip& c : t.clips) end = std::max(end, c.to());
        for (const Event& e : t.events) end = std::max(end, e.at + 1.0);
        for (const Point& p : t.points) end = std::max(end, p.at);
    }
    return std::ceil(end / bar - hair) * bar;
}

float Arrange::curveAt(const std::vector<Point>& points, double at)
{
    if (points.empty()) return 0.0f;
    if (at <= points.front().at) return points.front().v;
    const auto after = std::upper_bound(points.begin(), points.end(), at, [](double t, const Point& p) { return t < p.at; });
    const Point& a = *(after - 1);
    if (after == points.end() || a.hold) return a.v;
    const double x = (at - a.at) / std::max(hair, after->at - a.at);
    return std::clamp(a.v + (after->v - a.v) * static_cast<float>(std::pow(x, std::pow(6.0, static_cast<double>(a.bent)))), 0.0f, 1.0f);
}

// --- the way along the transport ---------------------------------------------------------------------------------
double Arrange::wrapped(const Segment& s, double tick)
{
    const double at = s.at + tick - s.from;
    if (!s.cycle || at < s.b - hair) return at;
    return s.a + round_(at - s.b, s.b - s.a);
}
double Arrange::songAt(double tick) const
{
    if (!isOn) return -1.0;
    for (std::size_t i = segments.size(); i-- > 0;)
        if (tick >= segments[i].from - hair) return std::max(0.0, wrapped(segments[i], tick));
    return -1.0;
}
std::vector<Arrange::Piece> Arrange::pieces(double from, double to) const
{
    std::vector<Piece> out;
    for (std::size_t i = 0; i < segments.size(); ++i) {
        const Segment& s = segments[i];
        const double end = i + 1 < segments.size() ? std::min(to, segments[i + 1].from) : to;
        double t = std::max(from, s.from);
        while (t < end - hair && out.size() < 4096) {
            const double at = wrapped(s, t);
            const double next = s.cycle && at < s.b - hair ? std::min(end, t + s.b - at) : end;
            out.push_back({t, at, at + next - t, (s.jump && std::fabs(t - s.from) < hair) || (s.cycle && std::fabs(at - s.a) < hair && t > s.from + hair)});
            t = next;
        }
    }
    return out;
}

void Arrange::turn(bool to)
{
    if (to == isOn) return;
    if (!to) silence();
    isOn = to;
    segments.clear();
    here = -1.0;
    joins = to && going;
}

void Arrange::followCycle()
{
    if (segments.empty()) return;
    const bool wanted = cycle && cycleTo > cycleFrom + 5.0;
    const Segment& s = segments.back();
    if (wanted == s.cycle && (!wanted || (s.a == cycleFrom && s.b == cycleTo))) return;
    if (settled < s.from) {   // it has not begun
        segments.back().cycle = wanted && s.at < cycleTo - hair, segments.back().a = cycleFrom, segments.back().b = cycleTo;
        return;
    }
    const double at = wrapped(s, settled);
    if (wanted && at >= cycleTo - hair && !s.cycle) return;   // past it: straight on
    // from here on by the new one. No note is cut by it: the song goes straight on over the seam
    const Segment next{settled, at, wanted && at < cycleTo - hair, cycleFrom, cycleTo, false};
    segments.push_back(next);
}

bool Arrange::audible(const Track& t) const
{
    if (t.mute) return false;
    if (t.solo || t.kind == Track::curve) return true;
    return std::none_of(song.tracks.begin(), song.tracks.end(), [](const Track& o) { return o.solo; });
}

bool Arrange::owns(const std::string& key) const
{
    for (const Track& t : song.tracks)
        for (const Clip& c : t.clips)
            if (c.kind == Clip::pattern && c.key == key) return true;
    return false;
}
bool Arrange::holds() const
{
    if (!isOn) return false;
    if (othersRest) return true;
    for (const Track& t : song.tracks)
        for (const Clip& c : t.clips)
            if (c.kind == Clip::pattern) return true;
    return false;
}
bool Arrange::passes(const std::string& key, double tick) const
{
    const double at = songAt(tick + 0.01);
    return at < 0.0 || willPass(key, at);
}
bool Arrange::willPass(const std::string& key, double at) const
{
    if (!isOn) return true;
    bool owned = false;
    for (const Track& t : song.tracks)
        for (const Clip& c : t.clips) {
            if (c.kind != Clip::pattern || c.key != key) continue;
            owned = true;
            if (at >= c.from && at < c.to() && !c.mute && audible(t)) return true;
        }
    return !owned && !othersRest;
}
std::optional<float> Arrange::standing(const std::string& parameter) const
{
    const auto it = turned.find("param:" + parameter);
    return it == turned.end() ? std::nullopt : it->second.stood;
}

// --- playing ---------------------------------------------------------------------------------------------------------
std::uint64_t Arrange::frameOf(double tick, const TransportLine::Snapshot& l) const
{
    return static_cast<std::uint64_t>(std::max<double>(1.0, std::max(static_cast<double>(clock), std::round(l.frameAt(tick)))));
}

void Arrange::silence()
{
    if (ports) {
        for (const Sounding& s : sounding) ports->off(s.to, s.note, 0);
        for (const Voice& v : voices) ports->stop(v.key, 0);
    }
    sounding.clear(), voices.clear(), due.clear();
    turnCurves(-1.0);
}

void Arrange::start(const Track& t, const Note& n, double tick, double end, const TransportLine::Snapshot& l)
{
    const std::uint64_t frame = frameOf(tick, l);
    for (auto it = sounding.begin(); it != sounding.end();) {   // the same note again: the one before ends first
        if (it->note != n.pitch || !(it->to == t.to)) { ++it; continue; }
        ports->off(it->to, it->note, frame > 48 ? frame - 48 : frame);
        it = sounding.erase(it);
    }
    ports->on(t.to, std::clamp(n.pitch, 0, 127), std::clamp(n.velocity, 1, 127), frame);
    sounding.push_back({t.id, t.to, n.pitch, end});
}

void Arrange::release(double until, bool all, const TransportLine::Snapshot& l, double at)
{
    for (auto it = sounding.begin(); it != sounding.end();) {
        const double end = all ? std::min(it->end, at) : it->end;
        if (!all && end > until) { ++it; continue; }
        const double f = l.frameAt(end) - 0.001 * l.rate;
        ports->off(it->to, it->note, f <= static_cast<double>(clock) ? 0 : static_cast<std::uint64_t>(std::max(1.0, std::round(f))));
        it = sounding.erase(it);
    }
}

void Arrange::playNotes(const Track& t, const Piece& p, const TransportLine::Snapshot& l)
{
    for (const Clip& c : t.clips) {
        if (c.kind != Clip::notes || c.mute || c.to() <= p.from || c.from >= p.to) continue;
        const double once = std::max(1.0, c.content), origin = c.from - c.offset;
        const double from = std::max(p.from, c.from), to = std::min(p.to, c.to());
        for (double turn = std::floor((from - origin) / once + hair); origin + turn * once < to - hair; turn += 1.0)
            for (const Note& n : c.list) {
                if (n.at >= once) continue;
                const double at = origin + turn * once + n.at, end = std::min(at + n.length, c.to());
                if (at >= from - hair && at < to - hair) start(t, n, p.tick + at - p.from, p.tick + end - p.from, l);
            }
    }
}

void Arrange::send(const Track& t, const Event& e, double tick, const TransportLine::Snapshot& l)
{
    if (e.what >= Event::value) { due.push_back({tick, e}); return; }   // in the UI's time, when it is heard
    const std::vector<unsigned char> bytes = bytesOf(e);
    if (!bytes.empty() && t.to.where != Target::none) ports->message(t.to, bytes, frameOf(tick, l));
}

void Arrange::chase(const Piece& p, const TransportLine::Snapshot& l)
{
    // what was before this place and still holds: notes begun and not over, the last of each controller, program, value
    for (const Track& t : song.tracks) {
        if (!audible(t)) continue;
        std::set<std::string> told;
        std::vector<const Event*> last;
        for (auto e = t.events.rbegin(); e != t.events.rend(); ++e) {
            if (e->at >= p.from - hair || e->what == Event::message || e->what >= Event::set) continue;
            if (told.insert(std::to_string(e->what) + (e->what == Event::controller ? ":" + std::to_string(e->a) : e->what == Event::value ? e->key : "")).second) last.push_back(&*e);
        }
        for (auto e = last.rbegin(); e != last.rend(); ++e) send(t, **e, p.tick, l);
        if (t.to.where == Target::none || t.to.where == Target::kit) continue;
        for (const Clip& c : t.clips) {
            if (c.kind != Clip::notes || c.mute || c.from >= p.from - hair || c.to() <= p.from + hair) continue;
            const double once = std::max(1.0, c.content), origin = c.from - c.offset, turn = std::floor((p.from - origin) / once + hair);
            for (const Note& n : c.list)
                for (const double k : {turn - 1.0, turn}) {
                    const double at = origin + k * once + n.at, end = std::min(at + n.length, c.to());
                    if (n.at < once && at >= c.from - hair && at < p.from - hair && end > p.from + 1.0) start(t, n, p.tick, p.tick + end - p.from, l);
                }
        }
    }
}

void Arrange::playAudio(double from, double until, std::int64_t now, const TransportLine::Snapshot& l)
{
    // which sounds there are to be in this stretch, and since when; each that is not on yet is started, in its middle if need be
    const std::vector<Piece> stretch = pieces(from, until);
    for (const Piece& p : stretch)
        if (p.fresh)
            for (Voice& v : voices)
                if (v.begun < p.tick - hair) v.end = std::min(v.end, p.tick);
    const double heardTick = l.tickAt(now);
    for (auto it = voices.begin(); it != voices.end();) {
        if (it->over) {   // remembered until it is over to the ear: else it would be started again
            if (heardTick > it->end) it = voices.erase(it);
            else ++it;
            continue;
        }
        Track* t = nullptr;
        const Clip* const c = clip(it->clip, &t);
        if (c && audible(*t) && !c->mute && signature(*t, *c) == it->looks) {
            const double fade = std::max(0.0f, c->fadeOut) * l.rate * l.ticksPerFrame();
            if (it->end - fade > until) { ++it; continue; }
            ports->stop(it->key, frameOf(it->end - fade, l));
            it->over = true;
            ++it;
        } else {
            ports->stop(it->key, 0);   // gone, silenced or changed
            it = voices.erase(it);
        }
    }
    for (const Piece& p : stretch)
        for (const Track& t : song.tracks) {
            if (t.kind != Track::audio || !audible(t)) continue;
            for (const Clip& c : t.clips) {
                if (c.kind != Clip::audio || c.mute || c.key.empty() || c.to() <= p.from + hair || c.from >= p.to - hair) continue;
                const double seconds = ports->seconds(c.key), once = contentTicks(c);
                if (seconds <= 0.0 || once < 1.0) continue;
                const double perTick = seconds / once;   // of the file
                const double origin = c.from - (c.beats > 0.0 ? c.offset : c.into / perTick);
                const double speed = perTick * l.ticksPerFrame() * l.rate;
                const double a = std::max(p.from, c.from), b = std::min(p.to, c.to());
                for (double turn = std::floor((a - origin) / once + hair); origin + turn * once < b - hair; turn += 1.0) {
                    if (turn > 0.5 && !c.around) break;
                    const double begins = std::max(a, origin + turn * once), tick = p.tick + begins - p.from;
                    const double ends = p.tick + std::min(c.to(), c.around ? origin + (turn + 1.0) * once : c.to()) - p.from;
                    const double fade = std::max(0.0f, c.fadeOut) * l.rate * l.ticksPerFrame();
                    if (std::any_of(voices.begin(), voices.end(), [&](const Voice& v) { return v.clip == c.id && std::fabs(v.turn - (p.tick + origin + turn * once - p.from)) < 0.5; })) continue;
                    if (ends - fade <= heardTick + 0.5) continue;
                    const double late = std::max(0.0, heardTick - tick);   // a file that came late joins where it would be
                    Sound s;
                    s.key = ++lastKey, s.frame = frameOf(tick + late, l), s.file = c.key, s.strip = t.strip;
                    s.into = (begins + late - origin - turn * once) * perTick, s.speed = speed;
                    s.gain = std::pow(10.0f, c.gain / 20.0f);
                    s.attack = begins < c.from + hair && late < 1.0 ? std::max(0.002f, c.fadeIn) : 0.002f;
                    s.release = std::max(0.004f, c.fadeOut);
                    if (s.into >= seconds || !ports->play(s)) continue;
                    voices.push_back({s.key, c.id, t.id, p.tick + origin + turn * once - p.from, tick + late, ends, signature(t, c)});
                }
            }
        }
}

void Arrange::turnCurves(double at)
{
    std::map<std::string, float> now;
    if (at >= 0.0)
        for (const Track& t : song.tracks)
            if (t.kind == Track::curve && !t.points.empty() && !t.key.empty() && audible(t)) now[t.key] = curveAt(t.points, at);
    for (auto it = turned.begin(); it != turned.end();) {
        if (now.count(it->first)) { ++it; continue; }
        if (it->second.stood && ports) ports->putBack(it->first, *it->second.stood);
        it = turned.erase(it);
    }
    for (const auto& [key, value] : now) {
        const auto [it, fresh] = turned.try_emplace(key);
        if (fresh) it->second.stood = ports->stands(key);
        if (std::fabs(it->second.sent - value) < 1e-4f) continue;
        ports->turn(key, it->second.sent = value);
    }
}

void Arrange::pump(std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& l, bool stopped)
{
    if (!ports) return;
    tempo = std::max(1.0, l.bpm);
    clock = now;
    if (!l.running) {
        if (going) silence();
        going = joins = false;
        if (stopped) segments.clear(), here = -1.0;
        return;
    }
    const double t = l.tickAt(now), until = l.tickAt(horizon);
    const bool begins = !going;
    if (begins) done = std::max(l.anchorTick, t);
    going = true;
    settled = std::max(l.tickAt(now + static_cast<std::int64_t>(ahead * l.rate)), until) + 3.5;
    if (!isOn) { done = std::max(done, until); return; }
    if (segments.empty()) {
        // with the transport the song is where that is; switched on in the middle it waits for a bar
        const double from = joins ? std::ceil(settled / bar - hair) * bar : done;
        segments.push_back({from, joins ? cursor : from, false, 0.0, 0.0, true});
        if (joins) done = from;
        joins = false;
    } else if (begins) {   // on from a pause
        segments.erase(segments.begin(), segments.end() - 1);
        segments.back() = {done, wrapped(segments.back(), done), segments.back().cycle, segments.back().a, segments.back().b, true};
    }
    followCycle();
    while (segments.size() > 1 && segments[1].from <= t - bar) segments.erase(segments.begin());

    done = std::max(done, l.tickAt(now - static_cast<std::int64_t>(0.05 * l.rate)));   // after a stall: what is long gone is left out
    for (auto it = sounding.begin(); it != sounding.end();) {   // a track silenced, or taken away
        const Track* const on = track(it->track);
        if (on && audible(*on) && on->to == it->to) { ++it; continue; }
        ports->off(it->to, it->note, 0);
        it = sounding.erase(it);
    }
    if (until > done + hair) {
        for (const Piece& p : pieces(done, until)) {
            if (p.fresh) release(0.0, true, l, p.tick), chase(p, l);
            for (const Track& k : song.tracks) {
                if (!audible(k)) continue;
                for (const Event& e : k.events)   // before the notes: a program is there when they are struck
                    if (e.at >= p.from - hair && e.at < p.to - hair) send(k, e, p.tick + e.at - p.from, l);
                if (k.kind == Track::instrument && k.to.where != Target::none) playNotes(k, p, l);
            }
        }
        release(until, false, l, 0.0);
        done = until;
    }
    playAudio(std::max(t, segments.front().from), until, now, l);
    here = t >= segments.front().from - hair ? songAt(t) : -1.0;
    for (auto it = due.begin(); it != due.end();) {
        if (it->tick > t) { ++it; continue; }
        const Event e = it->e;
        it = due.erase(it);
        if (e.what == Event::value) { if (!e.key.empty()) ports->turn(e.key, e.v); }
        else ports->clips(e.what, e.a, e.b);
    }
    turnCurves(here);
    if (const double end = length(); here >= end && end > 0.0 && !(segments.back().cycle)) ports->ended();
}

// --- the session ------------------------------------------------------------------------------------------------------
std::string Arrange::capture() const
{
    std::string out;
    const auto flag = [](const char* name, bool v) { return v ? std::string(" ") + name + "=1" : std::string(); };
    const auto value = [](const char* name, double v, double usual) { return v != usual ? std::string(" ") + name + "=" + number(v) : std::string(); };
    const auto text = [](const char* name, const std::string& v) { return v.empty() ? std::string() : std::string(" ") + name + "=" + Ton4ble::packed(v); };
    if (cycle || othersRest || cursor != 0.0 || cycleFrom != 0.0 || cycleTo != 4.0 * bar)
        out += "arrange set" + flag("cycle", cycle) + flag("rest", othersRest) + value("a", cycleFrom, 0.0) + value("b", cycleTo, 4.0 * bar) + value("cursor", cursor, 0.0) + "\n";
    for (const Marker& m : song.markers) out += "arrange marker at=" + number(m.at) + text("name", m.name) + "\n";
    for (const Track& t : song.tracks) {
        out += "arrange track kind=" + std::to_string(t.kind) + " hue=" + std::to_string(t.hue) + flag("mute", t.mute) + flag("solo", t.solo);
        if (t.kind == Track::instrument) out += " to=" + t.to.save() + text("draws", t.draws);
        else if (t.kind == Track::audio) out += " strip=" + std::to_string(t.strip);
        else out += text("key", t.key);
        out += "\n";
        for (const Clip& c : t.clips) {
            out += "arrange clip kind=" + std::to_string(c.kind) + " from=" + number(c.from) + " len=" + number(c.length) + flag("mute", c.mute) + value("off", c.offset, 0.0) + text("key", c.key);
            if (c.kind == Clip::audio)
                out += value("beats", c.beats, 0.0) + value("into", c.into, 0.0) + flag("around", c.around) + value("gain", static_cast<double>(c.gain), 0.0) + value("in", static_cast<double>(c.fadeIn), 0.0) + value("out", static_cast<double>(c.fadeOut), 0.0);
            if (c.kind == Clip::notes) {
                out += value("content", c.content, bar) + " notes=";
                for (std::size_t i = 0; i < c.list.size(); ++i)
                    out += (i ? "," : "") + number(c.list[i].at) + ":" + number(c.list[i].length) + ":" + std::to_string(c.list[i].pitch) + ":" + std::to_string(c.list[i].velocity);
            }
            out += "\n";
        }
        for (const Event& e : t.events)
            out += "arrange event at=" + number(e.at) + " what=" + std::to_string(e.what) + " a=" + std::to_string(e.a) + " b=" + std::to_string(e.b) + text("key", e.key) + value("v", static_cast<double>(e.v), 0.5) + "\n";
        if (!t.points.empty()) {
            out += "arrange points ";
            for (std::size_t i = 0; i < t.points.size(); ++i)
                out += (i ? "," : "") + number(t.points[i].at) + ":" + number(static_cast<double>(t.points[i].v)) + ":" + number(static_cast<double>(t.points[i].bent)) + ":" + (t.points[i].hold ? "1" : "0");
            out += "\n";
        }
    }
    return out;
}

void Arrange::apply(const std::string& body)
{
    silence();
    song = {};
    segments.clear();
    cycle = othersRest = false, cycleFrom = 0.0, cycleTo = 4.0 * bar, cursor = 0.0, here = -1.0;
    joins = going;
    constexpr double far = 1e7;
    const auto sane = [](double v, double low, double high) { return v >= low && v <= high; };   // not for a NaN
    std::istringstream in(body);
    std::string line, word, what;
    while (std::getline(in, line)) {
        if (line.rfind("arrange ", 0) != 0) continue;
        std::istringstream fields(line);
        fields >> word >> what;
        if (what == "points") {
            if (song.tracks.empty()) continue;
            std::string all, one;
            fields >> all;
            std::istringstream each(all);
            while (std::getline(each, one, ',')) {
                double at = 0.0;
                float v = 0.0f, bent = 0.0f;
                int hold = 0;
                if (std::sscanf(one.c_str(), "%lf:%f:%f:%d", &at, &v, &bent, &hold) == 4 && sane(at, 0.0, far) && sane(static_cast<double>(v), 0.0, 1.0) && sane(static_cast<double>(bent), -1.0, 1.0)) song.tracks.back().points.push_back({at, v, bent, hold != 0});
            }
            continue;
        }
        std::map<std::string, std::string> f;
        while (fields >> word)
            if (const std::size_t equals = word.find('='); equals != std::string::npos) f[word.substr(0, equals)] = word.substr(equals + 1);
        const auto real = [&](const char* name, double usual, double low, double high) {
            const auto it = f.find(name);
            const double v = it == f.end() ? usual : std::atof(it->second.c_str());
            return sane(v, low, high) ? v : usual;
        };
        const auto whole = [&](const char* name, int usual, int low, int high) { return static_cast<int>(real(name, usual, low, high)); };
        const auto text = [&](const char* name) { const auto it = f.find(name); return it == f.end() ? std::string() : Ton4ble::unpacked(it->second); };
        if (what == "set") {
            cycle = whole("cycle", 0, 0, 1), othersRest = whole("rest", 0, 0, 1);
            cycleFrom = real("a", 0.0, 0.0, far), cycleTo = real("b", 4.0 * bar, 0.0, far), cursor = real("cursor", 0.0, 0.0, far);
        } else if (what == "marker") {
            song.markers.push_back({real("at", 0.0, 0.0, far), text("name")});
        } else if (what == "track") {
            Track& t = add(whole("kind", 0, 0, Track::kinds - 1));
            t.hue = whole("hue", 0, 0, 7), t.mute = whole("mute", 0, 0, 1), t.solo = whole("solo", 0, 0, 1);
            t.to = Target::load(f.count("to") ? f["to"] : "-"), t.strip = whole("strip", 0, 0, strips - 1), t.key = text("key"), t.draws = text("draws");
        } else if (song.tracks.empty()) {
            continue;
        } else if (what == "clip") {
            Clip c;
            c.id = fresh();
            c.kind = static_cast<Clip::Kind>(whole("kind", 0, 0, Clip::kinds - 1));
            c.from = real("from", 0.0, 0.0, far), c.length = real("len", bar, 1.0, far), c.mute = whole("mute", 0, 0, 1), c.offset = real("off", 0.0, 0.0, far);
            c.key = text("key"), c.content = real("content", bar, 1.0, far), c.beats = real("beats", 0.0, 0.0, 100000.0), c.into = real("into", 0.0, 0.0, far);
            c.around = whole("around", 0, 0, 1);
            c.gain = static_cast<float>(real("gain", 0.0, -60.0, 24.0)), c.fadeIn = static_cast<float>(real("in", 0.0, 0.0, 60.0)), c.fadeOut = static_cast<float>(real("out", 0.0, 0.0, 60.0));
            std::istringstream each(f["notes"]);
            std::string one;
            while (std::getline(each, one, ',')) {
                Note n;
                if (std::sscanf(one.c_str(), "%lf:%lf:%d:%d", &n.at, &n.length, &n.pitch, &n.velocity) == 4 && sane(n.at, 0.0, far) && sane(n.length, 0.01, far) && n.pitch >= 0 && n.pitch <= 127 && n.velocity > 0 && n.velocity <= 127) c.list.push_back(n);
            }
            place(song.tracks.back(), std::move(c));
        } else if (what == "event") {
            Event e;
            e.at = real("at", 0.0, 0.0, far), e.what = whole("what", 0, 0, Event::whats - 1), e.a = whole("a", 1, 0, 16383), e.b = whole("b", 64, 0, 16383), e.key = text("key"), e.v = static_cast<float>(real("v", 0.5, 0.0, 1.0));
            song.tracks.back().events.push_back(std::move(e));
        }
    }
    for (Track& t : song.tracks) sort(t);
    std::stable_sort(song.markers.begin(), song.markers.end(), [](const Marker& x, const Marker& y) { return x.at < y.at; });
}
