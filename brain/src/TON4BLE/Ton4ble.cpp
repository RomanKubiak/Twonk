#include "Ton4ble.hpp"

#include "NOTES/KeyArp.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

/// @file Ton4ble.cpp
/// @brief The clips: their launching, playing, songs and session lines.

namespace {
std::size_t at(int i) { return static_cast<std::size_t>(i); }
constexpr double hair = 1e-6;
constexpr double lengthBars[Ton4ble::lengths] = {0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0};
constexpr double quantBars[Ton4ble::quants] = {1.0 / 16.0, 0.25, 0.5, 1.0, 2.0, 4.0};

std::string number(double v)
{
    char t[32];
    std::snprintf(t, sizeof t, "%.6g", v);
    return t;
}
std::string scaleWord(int s) { return Ton4ble::packed(std::string(KeyArp::scaleAt(s).group) + "/" + KeyArp::scaleAt(s).name); }
std::uint64_t mixed(std::int64_t n)
{
    std::uint64_t x = static_cast<std::uint64_t>(n + 1) * 0x9E3779B97F4A7C15ull;
    x ^= x >> 31, x *= 0xBF58476D1CE4E5B9ull;
    return x ^ x >> 29;
}
std::uint64_t wholeFrame(double f) { return static_cast<std::uint64_t>(std::max(1.0, std::round(f))); }
}  // namespace

std::string Ton4ble::packed(const std::string& s)
{
    std::string out;
    for (const char c : s) {
        if (c > ' ' && c != '%' && c != 127) { out += c; continue; }
        char hex[8];
        std::snprintf(hex, sizeof hex, "%%%02X", static_cast<unsigned>(static_cast<unsigned char>(c)));
        out += hex;
    }
    return out;
}
std::string Ton4ble::unpacked(const std::string& s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) out += static_cast<char>(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)), i += 2;
        else out += s[i];
    }
    return out;
}

const char* Ton4ble::kindName(int k)
{
    static constexpr const char* names[kinds] = {"NOTES", "ARP", "CURVE", "SOURCE"};
    return names[std::clamp(k, 0, kinds - 1)];
}
const char* Ton4ble::thenName(int t)
{
    static constexpr const char* names[thens] = {"LOOP", "THEN STOP", "THEN NEXT"};
    return names[std::clamp(t, 0, thens - 1)];
}
const char* Ton4ble::lengthName(int l)
{
    static constexpr const char* names[lengths] = {"1/4 BAR", "1/2 BAR", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS", "32 BARS"};
    return names[std::clamp(l, 0, lengths - 1)];
}
double Ton4ble::lengthTicks(int l) { return lengthBars[std::clamp(l, 0, lengths - 1)] * bar; }
const char* Ton4ble::quantName(int q)
{
    static constexpr const char* names[quants] = {"1/16", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS"};
    return names[std::clamp(q, 0, quants - 1)];
}
double Ton4ble::quantTicks(int q) { return quantBars[std::clamp(q, 0, quants - 1)] * bar; }

// --- a clip ---------------------------------------------------------------------------------------------
std::string Ton4ble::Target::save() const
{
    switch (where) {
    case engine: return "engine:" + std::to_string(number);
    case kit: return "kit:" + packed(name);
    case midi: return "midi:" + std::to_string(number) + ":" + std::to_string(channel);
    default: return "-";
    }
}
Ton4ble::Target Ton4ble::Target::load(const std::string& text)
{
    Target t;
    if (text.rfind("engine:", 0) == 0) t.where = engine, t.number = std::atoi(text.c_str() + 7);
    else if (text.rfind("kit:", 0) == 0) t.where = kit, t.name = unpacked(text.substr(4));
    else if (int n = 0, c = 1; std::sscanf(text.c_str(), "midi:%d:%d", &n, &c) >= 1) t.where = midi, t.number = n, t.channel = std::clamp(c, 1, 16);
    if (t.number < 0) t = {};
    return t;
}

double Ton4ble::Clip::ticks() const
{
    if (kind != notes) return lengthTicks(length);
    return KeyArp::divisionTicks(seq.division) * std::max(1, seq.length) * (seq.direction == PolySeq::pingPong ? 2 : 1);
}

float Ton4ble::Clip::value(double t) const
{
    const double long_ = lengthTicks(length), place = (t / long_ - std::floor(t / long_)) * points;
    const int i = std::clamp(static_cast<int>(place), 0, points - 1);
    float v = at[static_cast<std::size_t>(i)];
    // straight on to the next one; the last to the first, so that a loop has no corner of its own
    if (smooth) v += (at[static_cast<std::size_t>((i + 1) % points)] - v) * static_cast<float>(place - i);
    return std::clamp(low + (high - low) * v, 0.0f, 1.0f);
}

std::vector<int> Ton4ble::Clip::arpeggio() const { return KeyArp::sequence(chord, mode, scale, octaves); }

std::string Ton4ble::Clip::save() const
{
    std::string out = std::string("kind=") + kindName(kind) + " then=" + std::to_string(then) + " times=" + std::to_string(times);
    if (kind != notes) out += " len=" + std::to_string(length);
    if (kind == notes || kind == arp) out += " to=" + to.save();
    if (kind == arp) {
        out += std::string(" step=") + KeyArp::divisionName(division) + " mode=" + KeyArp::modeName(mode) + " scale=" + scaleWord(scale) + " oct=" + std::to_string(octaves) +
               " vel=" + std::to_string(velocity) + " gate=" + number(gate) + " chord=";
        for (std::size_t i = 0; i < chord.size(); ++i) out += (i ? "," : "") + std::to_string(chord[i]);
    } else if (kind == curve) {
        out += std::string(" smooth=") + (smooth ? "1" : "0") + " low=" + number(low) + " high=" + number(high) + " key=" + packed(key) + " at=";
        for (const float v : at) {   // two letters a point
            char t[4];
            std::snprintf(t, sizeof t, "%02x", static_cast<unsigned>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)) & 255u);
            out += t;
        }
    } else if (kind == source) {
        out += " from=" + packed(from);
    } else {
        out += " | " + seq.settings();
    }
    return out;
}

void Ton4ble::Clip::load(const std::string& line)
{
    *this = Clip{};
    seq.run = true;
    std::istringstream in(line);
    std::string field;
    while (in >> field) {
        if (field == "|") {
            std::string rest;
            std::getline(in, rest);
            seq.apply(rest);
            seq.run = true, seq.always = false;
            break;
        }
        const std::size_t equals = field.find('=');
        if (equals == std::string::npos) continue;
        const std::string name = field.substr(0, equals), value = field.substr(equals + 1);
        const int n = std::atoi(value.c_str());
        const auto share = [&] { return std::clamp(static_cast<float>(std::atof(value.c_str())), 0.0f, 1.0f); };
        if (name == "kind") {
            for (int k = 0; k < kinds; ++k)
                if (value == kindName(k)) kind = k;
        } else if (name == "then") then = std::clamp(n, 0, thens - 1);
        else if (name == "times") times = std::clamp(n, 1, 16);
        else if (name == "len") length = std::clamp(n, 0, lengths - 1);
        else if (name == "to") to = Target::load(value);
        else if (name == "oct") octaves = std::clamp(n, 1, 4);
        else if (name == "vel") velocity = std::clamp(n, 1, 127);
        else if (name == "gate") gate = std::max(0.05f, share());
        else if (name == "smooth") smooth = n != 0;
        else if (name == "low") low = share();
        else if (name == "high") high = share();
        else if (name == "key") key = unpacked(value);
        else if (name == "from") from = unpacked(value);
        else if (name == "step") {
            for (int d = 0; d < KeyArp::divisionCount; ++d)
                if (value == KeyArp::divisionName(d)) division = d;
        } else if (name == "mode") {
            for (int m = 0; m < KeyArp::modeCount; ++m)
                if (value == KeyArp::modeName(m)) mode = m;
        } else if (name == "scale") {
            for (int s = 0; s < KeyArp::scaleCount(); ++s)
                if (value == scaleWord(s)) scale = s;
        } else if (name == "chord") {
            chord.clear();
            std::istringstream list(value);
            std::string one;
            while (std::getline(list, one, ','))
                if (const int p = std::atoi(one.c_str()); !one.empty() && p >= 0 && p <= 127 && chord.size() < 16 && std::find(chord.begin(), chord.end(), p) == chord.end()) chord.push_back(p);
        } else if (name == "at") {
            for (int i = 0; i < points && static_cast<std::size_t>(2 * i + 1) < value.size(); ++i)
                at[static_cast<std::size_t>(i)] = static_cast<float>(std::strtol(value.substr(static_cast<std::size_t>(2 * i), 2).c_str(), nullptr, 16)) / 255.0f;
        }
    }
}

// --- the grid ---------------------------------------------------------------------------------------------
Ton4ble::Clip* Ton4ble::clip(int column, int row) const
{
    if (column < 0 || column >= columns || row < 0 || row >= rows) return nullptr;
    return cells[at(cell(column, row))].get();
}
Ton4ble::Clip& Ton4ble::make(int column, int row, int kind)
{
    column = std::clamp(column, 0, columns - 1), row = std::clamp(row, 0, rows - 1);
    erase(column, row);
    std::unique_ptr<Clip>& c = cells[at(cell(column, row))];
    c = std::make_unique<Clip>();
    c->kind = std::clamp(kind, 0, kinds - 1);
    c->seq.run = true;
    for (int i = 0; i < points; ++i) c->at[at(i)] = static_cast<float>(i) / (points - 1);
    return *c;
}
void Ton4ble::put(int column, int row, const std::string& saved)
{
    if (column < 0 || column >= columns || row < 0 || row >= rows) return;
    make(column, row, notes).load(saved);
}
void Ton4ble::erase(int column, int row)
{
    if (!clip(column, row)) return;
    quiet(column, row, 0);
    std::vector<Span>& s = spans[at(column)];
    s.erase(std::remove_if(s.begin(), s.end(), [&](const Span& p) { return p.row == row; }), s.end());
    cells[at(cell(column, row))].reset();
}
bool Ton4ble::rowUsed(int row) const
{
    for (int c = 0; c < columns; ++c)
        if (clip(c, row)) return true;
    return false;
}

// --- notes out ------------------------------------------------------------------------------------------------
struct Ton4ble::Out final : PolySeq::Out {
    Ton4ble& all;
    int cell;
    const Target& to;
    Out(Ton4ble& all, int cell, const Target& to) : all(all), cell(cell), to(to) {}
    void on(int, int note, int velocity, std::uint64_t frame) override { all.noteOn(cell, to, note, velocity, frame); }
    void off(int, int note, std::uint64_t frame) override { all.noteOff(cell, note, frame); }
};
void Ton4ble::noteOn(int c, const Target& to, int note, int velocity, std::uint64_t frame)
{
    if (to.where == Target::none || !ports) return;
    noteOff(c, note, frame > 48 ? frame - 48 : frame);
    held[{c, note}] = to;
    ports->on(to, note, velocity, frame);
}
void Ton4ble::noteOff(int c, int note, std::uint64_t frame)
{
    const auto it = held.find({c, note});   // where it was struck: the clip may have been given another instrument since
    if (it == held.end()) return;
    ports->off(it->second, note, frame);
    held.erase(it);
}
void Ton4ble::quiet(int column, int row, std::uint64_t frame)
{
    Clip* c = clip(column, row);
    if (!c) return;
    const int which = cell(column, row);
    Out out(*this, which, c->to);
    c->seq.silence(out, frame);
    for (const Clip::Sounding& s : c->on) noteOff(which, s.note, frame);
    c->on.clear();
    c->going = false;
}

// --- launching ---------------------------------------------------------------------------------------------------
double Ton4ble::line(double grid) const
{
    return std::ceil((running ? settled : tick) / grid - hair) * grid;
}
void Ton4ble::cut(int column, double t)
{
    std::vector<Span>& s = spans[at(column)];
    while (!s.empty() && s.back().from >= t - hair) s.pop_back();
    if (!s.empty()) s.back().to = std::min(s.back().to, t);
}
void Ton4ble::launch(int column, int row)
{
    const Clip* c = clip(column, row);
    if (!c || !ports) return;
    const double t = line(quantTicks(quant));
    cut(column, t);
    spans[at(column)].push_back({row, t, t});
    if (c->kind == source) ports->sourceStarts(c->from);
    if (!running) ports->start();
}
void Ton4ble::launchSet(int row)
{
    for (int c = 0; c < columns; ++c) {
        if (clip(c, row)) launch(c, row);
        else if (emptyStops) stop(c);
    }
}
void Ton4ble::stop(int column)
{
    if (column < 0 || column >= columns) return;
    if (!running) spans[at(column)].clear();
    else cut(column, line(quantTicks(quant)));
}
void Ton4ble::stopAll()
{
    songOn = false;
    for (int c = 0; c < columns; ++c) stop(c);
}
void Ton4ble::press(int column, int row)
{
    switch (state(column, row)) {
    case waiting: {   // let be, if that is still possible; what it was to end goes on
        std::vector<Span>& s = spans[at(column)];
        if (!running) { s.clear(); break; }
        if (s.back().row != row || s.back().from <= settled) break;
        const double t = s.back().from;
        s.pop_back();
        if (!s.empty() && s.back().to == t) s.back().to = forever, s.back().song = false;
        break;
    }
    case playing: stop(column); break;
    default: launch(column, row); break;
    }
}
Ton4ble::State Ton4ble::state(int column, int row) const
{
    if (column < 0 || column >= columns) return idle;
    State found = idle;
    for (const Span& s : spans[at(column)]) {
        if (s.row != row || tick >= s.to) continue;
        if (!running || tick < s.from) { if (found == idle || found == ending) found = waiting; }
        else found = s.to < forever && !s.song ? ending : playing;
    }
    return found;
}
int Ton4ble::playingRow(int column) const
{
    if (running)
        for (const Span& s : spans[at(column)])
            if (tick >= s.from && tick < s.to) return s.row;
    return -1;
}
double Ton4ble::phase(int column, int row) const
{
    const Clip* c = clip(column, row);
    if (c && running)
        for (const Span& s : spans[at(column)])
            if (s.row == row && tick >= s.from && tick < s.to) {
                const double turns = (tick - s.origin) / std::max(1.0, c->ticks());
                return turns - std::floor(turns);
            }
    return -1.0;
}

bool Ton4ble::passes(const std::string& key, double t) const
{
    bool owned = false;
    for (int i = 0; i < columns * rows; ++i) {
        const Clip* c = cells[at(i)].get();
        if (!c || c->kind != source || c->from != key) continue;
        owned = true;
        for (const Span& s : spans[at(i % columns)])
            if (s.row == i / columns && t >= s.from - 0.01 && t < s.to - 0.01) return true;
    }
    return !owned;
}

bool Ton4ble::owns(const std::string& key) const
{
    return std::any_of(cells.begin(), cells.end(), [&](const std::unique_ptr<Clip>& c) { return c && c->kind == source && c->from == key; });
}

bool Ton4ble::hasSources() const
{
    return std::any_of(cells.begin(), cells.end(), [](const std::unique_ptr<Clip>& c) { return c && c->kind == source; });
}

std::optional<float> Ton4ble::standing(const std::string& parameter) const
{
    const auto it = turned.find("param:" + parameter);
    return it == turned.end() ? std::nullopt : it->second.stood;
}

// --- playing ------------------------------------------------------------------------------------------------------
void Ton4ble::silence()
{
    for (int i = 0; i < columns * rows; ++i)
        if (cells[at(i)]) quiet(i % columns, i / columns, 0);
    turnCurves(false);
}

void Ton4ble::rewind()
{
    // the transport went back to its start: what played begins again there, a song from its first bar
    for (std::vector<Span>& s : spans) {
        const auto open = std::find_if(s.rbegin(), s.rend(), [](const Span& p) { return p.to == forever && !p.song; });
        if (open != s.rend() && !songOn) s = {{open->row, 0.0, 0.0}};
        else s.clear();
    }
    songFrom = 0.0, songDone = -1.0;
}

void Ton4ble::pump(std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& l)
{
    if (!ports) return;
    const double t = l.tickAt(now);
    if (std::max(0.0, t) < tick - (l.running && running ? 6.0 : 0.01)) {
        if (recording()) finishRecording(std::ceil(tick / bar - hair) * bar);
        silence();
        rewind();
    }
    if (!l.running) {
        if (running) silence();
        running = false;
        tick = settled = t;
        return;
    }
    running = true;
    tick = t;
    settled = std::max(l.tickAt(now + static_cast<std::int64_t>(ahead * l.rate)), l.tickAt(horizon));
    if (hasSources()) settled = std::max(settled, l.tickAt(now + static_cast<std::int64_t>(0.1 * l.rate)) + 3.5);   // a drum track's sixteenths are looked at half a step early
    if (songOn) songAhead(settled);
    for (int c = 0; c < columns; ++c) {
        std::vector<Span>& list = spans[at(c)];
        if (list.empty()) continue;
        // what follows a clip that is not to go on for ever
        if (const Span last = list.back(); last.to == forever && !last.song)
            if (const Clip* k = clip(c, last.row); k && k->then != loop) {
                const double each = std::max(1.0, k->ticks());
                const double end = last.origin + each * std::max<double>(k->times, std::ceil((l.tickAt(horizon) - last.origin) / each));
                if (end <= settled) {
                    list.back().to = end;
                    if (k->then == next) {   // the one under it, or the first of those above that touch it
                        int r = last.row + 1;
                        if (!clip(c, r))
                            for (r = last.row; clip(c, r - 1); --r) {}
                        list.push_back({r, end, end});
                        if (const Clip* n = clip(c, r); n->kind == source) ports->sourceStarts(n->from);
                    }
                }
            }
        for (Span& s : list)
            if (!s.ended) playSpan(c, s, now, horizon, l);
        // gone by: into the recording, and forgotten
        for (std::size_t i = 0; i < list.size();) {
            if (!list[i].ended || list[i].to > tick - bar) { ++i; continue; }
            log(c, list[i], forever);
            list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    turnCurves(true);
    if (recording() && tick >= recTo) finishRecording(recTo);
}

void Ton4ble::playSpan(int column, Span& s, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& l)
{
    Clip* c = clip(column, s.row);
    if (!c) { s.ended = true; return; }
    const bool closes = s.to <= l.tickAt(horizon);
    if (c->kind == notes || c->kind == arp) {
        const auto first = static_cast<std::int64_t>(std::floor(l.frameAt(s.from) + hair));
        if (horizon < first) return;
        const std::int64_t from = std::max(now, first), until = closes ? static_cast<std::int64_t>(std::ceil(l.frameAt(s.to))) - 1 : horizon;
        TransportLine::Snapshot mine = l;
        mine.anchorTick -= s.origin;
        if (until >= from) {
            if (c->kind == notes) {
                Out out(*this, cell(column, s.row), c->to);
                c->seq.pump(out, from, until, mine);
            } else {
                playArp(cell(column, s.row), *c, from, until, mine);
            }
        }
    }
    if (closes) {
        const double end = l.frameAt(s.to) - 0.001 * l.rate;
        quiet(column, s.row, end <= static_cast<double>(now) ? 0 : wholeFrame(end));
        s.ended = true;
    }
}

void Ton4ble::playArp(int which, Clip& c, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& l)
{
    const double step = KeyArp::divisionTicks(c.division), here = l.tickAt(now), until = l.tickAt(horizon);
    if (!c.going || c.done < here - step || c.done > until + step) c.done = here - 1e-5;
    c.going = true;
    const auto endUpTo = [&](double t) {
        c.on.erase(std::remove_if(c.on.begin(), c.on.end(), [&](const Clip::Sounding& s) {
            if (s.end > t + hair) return false;
            noteOff(which, s.note, s.end < here ? 0 : wholeFrame(l.frameAt(s.end) - 0.001 * l.rate));
            return true;
        }), c.on.end());
    };
    const std::vector<int> line = c.arpeggio();
    const auto count = static_cast<std::int64_t>(line.size());
    for (std::int64_t n = static_cast<std::int64_t>(std::floor(c.done / step + 1e-9)) + 1; static_cast<double>(n) * step <= until; ++n) {
        const double t = static_cast<double>(n) * step;
        endUpTo(t);
        if (n < 0 || count == 0) continue;
        std::int64_t i = n % count;
        if (c.mode == KeyArp::random) i = static_cast<std::int64_t>(mixed(n) % static_cast<std::uint64_t>(count));
        if (c.mode == KeyArp::walk) {   // up and down by chance from the start of every 64, the same each time
            i = 0;
            for (std::int64_t k = n / 64 * 64; k < n; ++k) {
                i += mixed(k) >> 20 & 1 ? 1 : -1;
                if (i < 0) i = std::min<std::int64_t>(1, count - 1);
                if (i >= count) i = std::max<std::int64_t>(0, count - 2);
            }
        }
        const int note = line[static_cast<std::size_t>(i)];
        c.on.erase(std::remove_if(c.on.begin(), c.on.end(), [&](const Clip::Sounding& s) { return s.note == note; }), c.on.end());   // noteOn ends it
        noteOn(which, c.to, note, c.velocity, wholeFrame(l.frameAt(t)));
        c.on.push_back({note, t + std::clamp(static_cast<double>(c.gate), 0.05, 1.0) * step});
    }
    endUpTo(until);
    c.done = std::max(c.done, until);
}

void Ton4ble::turnCurves(bool on)
{
    std::map<std::string, float> now;
    if (on)
        for (int c = 0; c < columns; ++c) {
            for (Span& s : spans[at(c)])
                if (const Clip* k = clip(c, s.row); k && k->kind == curve && !k->key.empty() && tick >= s.from && tick < s.to) now[k->key] = k->value(tick - s.origin);
        }
    for (auto it = turned.begin(); it != turned.end();) {   // let go of: back to where it stood
        if (now.count(it->first)) { ++it; continue; }
        if (it->second.stood) ports->putBack(it->first, *it->second.stood);
        it = turned.erase(it);
    }
    for (const auto& [key, value] : now) {
        const auto [it, fresh] = turned.try_emplace(key);
        if (fresh) it->second.stood = ports->stands(key);
        if (std::fabs(it->second.sent - value) < 1e-4f) continue;
        ports->turn(key, it->second.sent = value);
    }
}

// --- the songs ------------------------------------------------------------------------------------------------------
void Ton4ble::placeBlock(Song& s, Block b)
{
    b.column = std::clamp(b.column, 0, columns - 1), b.row = std::clamp(b.row, 0, rows - 1);
    b.from = std::max(0.0, b.from);
    if (b.to - b.from < 1.0) return;
    std::vector<Block> kept;
    for (const Block& o : s.blocks) {
        if (o.column != b.column || o.to <= b.from + hair || o.from >= b.to - hair) { kept.push_back(o); continue; }
        if (o.from < b.from - hair) kept.push_back({o.column, o.row, o.from, b.from, o.offset});
        if (o.to > b.to + hair) kept.push_back({o.column, o.row, b.to, o.to, o.offset + b.to - o.from});
    }
    kept.push_back(b);
    std::sort(kept.begin(), kept.end(), [](const Block& x, const Block& y) { return x.from != y.from ? x.from < y.from : x.column < y.column; });
    s.blocks = std::move(kept);
    s.length = std::max(s.length, std::ceil(b.to / bar - hair) * bar);
}

void Ton4ble::playSong(double from)
{
    const Song& s = songList[at(song)];
    if (s.length < 1.0 || !ports) return;
    from = std::clamp(from, 0.0, s.length - 1.0);
    const double t = line(bar);
    for (int c = 0; c < columns; ++c) cut(c, t);
    songFrom = t - from, songDone = t - 1e-3;
    for (const Block& b : s.blocks)   // what is in the middle of its way there
        if (b.from < from - 1e-3 && b.to > from + 1e-3) spans[at(b.column)].push_back({b.row, t, songFrom + b.from - b.offset, songFrom + std::min(b.to, s.length), true});
    songOn = true;
    if (!running) ports->start();
}
void Ton4ble::stopSong()
{
    if (songOn) stopAll();
}
double Ton4ble::songAt() const { return songOn && running && tick >= songFrom ? tick - songFrom : -1.0; }

void Ton4ble::songAhead(double until)
{
    const Song& s = songList[at(song)];
    if (s.length < 1.0) { songOn = false; return; }
    for (;;) {
        for (const Block& b : s.blocks) {
            const double t = songFrom + b.from;
            if (b.from >= s.length - hair || t <= songDone || t > until) continue;
            const Clip* c = clip(b.column, b.row);
            if (!c) continue;
            cut(b.column, t);   // the hand on the grid has a column until the song's next clip in it
            spans[at(b.column)].push_back({b.row, t, t - b.offset, songFrom + std::min(b.to, s.length), true});
            if (c->kind == source) ports->sourceStarts(c->from);
        }
        const double end = songFrom + s.length;
        songDone = std::min(until, end - 1e-3);
        if (end > until) return;
        if (!songLoops) {
            if (tick >= end) songOn = false;
            return;
        }
        songFrom = end;
    }
}

void Ton4ble::record()
{
    if (recording()) {
        if (!running || tick <= recFrom) recFrom = -1.0, taken.clear();   // not begun
        else recTo = std::max(recFrom + bar, std::ceil(tick / bar - hair) * bar);
        return;
    }
    recFrom = line(bar), recTo = forever;
    taken.clear();
}
double Ton4ble::recorded() const { return recording() ? tick - recFrom : -1.0; }

void Ton4ble::log(int column, const Span& s, double until)
{
    if (!recording()) return;
    const double from = std::max(s.from, recFrom), to = std::min(s.to, until);
    if (to - from < 1.0 || !clip(column, s.row)) return;
    taken.push_back({column, s.row, from - recFrom, to - recFrom, from - s.origin});
}
void Ton4ble::finishRecording(double end)
{
    for (int c = 0; c < columns; ++c)
        for (const Span& s : spans[at(c)]) log(c, s, end);
    Song made;
    for (const Block& b : taken) placeBlock(made, b);
    if (!made.blocks.empty()) {
        made.length = std::max(bar, end - recFrom);
        int where = song;
        for (int k = songs - 1; k >= 0; --k)
            if (songList[at(k)].blocks.empty()) where = k;
        songList[at(where)] = std::move(made);
        if (!songOn) song = where;
    }
    recFrom = -1.0, recTo = forever;
    taken.clear();
}

// --- the session ------------------------------------------------------------------------------------------------------
std::string Ton4ble::capture() const
{
    std::string out;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c)
            if (const Clip* k = clip(c, r)) out += "ton4ble clip " + std::to_string(c + 1) + " " + std::to_string(r + 1) + " " + k->save() + "\n";
    for (int n = 0; n < songs; ++n) {
        const Song& s = songList[at(n)];
        if (s.length <= 0.0) continue;
        out += "ton4ble song " + std::to_string(n + 1) + " " + number(s.length) + " ";
        for (std::size_t i = 0; i < s.blocks.size(); ++i) {
            const Block& b = s.blocks[i];
            out += (i ? "," : "") + std::to_string(b.column + 1) + ":" + std::to_string(b.row + 1) + ":" + number(b.from) + ":" + number(b.to) + ":" + number(b.offset);
        }
        out += "\n";
    }
    if (quant != 3 || !emptyStops || song != 0 || songLoops)
        out += "ton4ble set quant=" + std::to_string(quant) + " empty=" + (emptyStops ? "1" : "0") + " song=" + std::to_string(song + 1) + " loop=" + (songLoops ? "1" : "0") + "\n";
    return out;
}

void Ton4ble::apply(const std::string& body)
{
    if (ports) silence();
    held.clear();
    for (std::unique_ptr<Clip>& c : cells) c.reset();
    for (std::vector<Span>& s : spans) s.clear();
    songList = {};
    songOn = songLoops = false, song = 0, quant = 3, emptyStops = true;
    recFrom = -1.0, recTo = forever;
    taken.clear();
    std::istringstream in(body);
    std::string line, word, what;
    while (std::getline(in, line)) {
        if (line.rfind("ton4ble ", 0) != 0) continue;
        std::istringstream fields(line);
        fields >> word >> what;
        if (what == "clip") {
            int c = 0, r = 0;
            std::string rest;
            if (fields >> c >> r && std::getline(fields, rest)) put(c - 1, r - 1, rest);
        } else if (what == "song") {
            int n = 0;
            double length = 0.0;
            std::string list, one;
            if (!(fields >> n >> length) || n < 1 || n > songs || !(length > 0.0 && length < 1e7)) continue;
            Song& s = songList[at(n - 1)];
            fields >> list;
            std::istringstream blocks(list);
            while (std::getline(blocks, one, ',')) {
                Block b;
                if (std::sscanf(one.c_str(), "%d:%d:%lf:%lf:%lf", &b.column, &b.row, &b.from, &b.to, &b.offset) != 5) continue;
                if (--b.column < 0 || b.column >= columns || --b.row < 0 || b.row >= rows || !(b.from >= 0.0 && b.to < 1e7)) continue;
                placeBlock(s, b);
            }
            s.length = length;
        } else if (what == "set") {
            while (fields >> word) {
                const std::size_t equals = word.find('=');
                if (equals == std::string::npos) continue;
                const int n = std::atoi(word.c_str() + equals + 1);
                word.resize(equals);
                if (word == "quant") quant = std::clamp(n, 0, quants - 1);
                else if (word == "empty") emptyStops = n != 0;
                else if (word == "song") song = std::clamp(n - 1, 0, songs - 1);
                else if (word == "loop") songLoops = n != 0;
            }
        }
    }
}
