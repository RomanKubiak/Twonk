#include "CellRack.hpp"

#include "MIXER/Effects.hpp"
#include "CORE/Parameters.hpp"
#include "CORE/Realtime.hpp"
#include "SynthCell.hpp"

#include <algorithm>
#include <iterator>
#include <cctype>

#include <cmath>
#include <cstdio>
#include <thread>

/// @file CellRack.cpp
/// @brief One cell per insert slot that has one; see CellRack.hpp.

namespace {

constexpr auto stopGrace = std::chrono::seconds(1);   ///< A stopped cell's host lives this long more.

/// @brief The insert types that are cells: the program, and the key in their values' ids.
struct Program {
    int type;
    const char* program;
    const char* key;
};
constexpr Program programs[] = {{fx::ladder, "filter", "ld"},       {fx::eq, "eq", "eq"},
                               {fx::comp, "comp", "cp"},           {fx::drive, "drive", "dr"},
                               {fx::reverb, "plate", "pl"},        {fx::stardust, "stardust_lpd", "sd"},
                               {fx::alienator, "alienator", "al"}, {fx::vacmod, "vacmod", "vm"},
                               {fx::tube2k2m, "tube2k2m", "tb"},   {fx::spring, "spring", "sp"},
                               {fx::bbd, "bbd", "bb"},             {fx::drop, "drop", "dp"},
                               {fx::grains, "grains", "gr"}, {fx::tresonator, "tresonator", "tr"},
                               {fx::glitch, "glitch", "gl"}, {fx::openrig, "openrig", "or"},
                               {fx::sher, "sher", "sh"}, {fx::tuner, "tuner", "tn"},
                               {fx::resonator, "resonator", "rs"}, {fx::comb, "comb", "cb"},
                               {fx::ps101, "ps101", "ps"},
                               {fx::metasonix, "metasonix", "ms"},
                               {fx::comp3630, "comp3630", "a3"}, {fx::bbe362, "bbe362", "be"}, {fx::quadraverb, "quadraverb", "qv"}, {fx::jd990, "jd990", "jd"},
                               {fx::lex224, "lex224", "lx"}, {fx::delay, "delay", "dd"}, {fx::riot, "riot", "ri"}, {fx::endless, "endless", "en"}, {fx::choruz, "choruz", "cz"}, {fx::fcomp, "fcomp", "fc"}, {fx::pulteq, "pulteq", "pu"}, {fx::openfilter, "openfilter", "of"}, {fx::tube2k2drive, "tube2k2drive", "kd"}, {fx::dingdong, "dingdong", "di"}};

/// @brief The drum machines, as types past every insert's.
constexpr int machineTypes = CellRack::machineType(0);
static_assert(fx::typeCount < machineTypes);
const Program* machineProgram(int machine)
{
    static const std::vector<Program> list = [] {
        std::vector<Program> l;
        for (int m = 0; m < drm::machines; ++m) l.push_back({machineTypes + m, drm::list[m].id, drm::list[m].key});
        return l;
    }();
    return machine >= 0 && machine < static_cast<int>(list.size()) ? &list[static_cast<std::size_t>(machine)] : nullptr;
}

/// @brief The synths that are the POLY page's alone, no inserts: types past the drum machines'.
struct Synth {
    Program program;
    const char* name;
};
constexpr Synth polySynths[] = {{{CellRack::synthType(0), "korgm1", "m1"}, "M1"}, {{CellRack::synthType(1), "virusc", "virus"}, "VIRUS C"}, {{CellRack::synthType(2), "valve", "valve"}, "VALVE"}, {{CellRack::synthType(3), "pro600", "p6"}, "PRO-600"}, {{CellRack::synthType(4), "dexed", "dx"}, "DEXED"}, {{CellRack::synthType(5), "ppg", "ppg"}, "PPG WAVE"}};
static_assert(drm::machines < CellRack::synthType(0) - machineTypes);

/// @brief The synths the POLY page can have, in its list's order (kept in sessions: add at the end).
constexpr int polyTypes[] = {fx::none, fx::jd990, CellRack::synthType(0), CellRack::synthType(1), CellRack::synthType(2), CellRack::synthType(3), CellRack::synthType(4), CellRack::synthType(5)};
constexpr int polyKinds = static_cast<int>(std::size(polyTypes));

constexpr Program rackProgram{CellRack::rackType, e99::program, e99::key};

const Program* programOf(int type)
{
    if (type == CellRack::rackType) return &rackProgram;
    for (const Synth& s : polySynths)
        if (s.program.type == type) return &s.program;
    if (type >= machineTypes) return machineProgram(type - machineTypes);
    for (const Program& p : programs)
        if (p.type == type)
            return &p;
    return nullptr;
}

}  // namespace

CellRack::CellRack(Parameters& p) : params(p)
{
    for (auto& h : bySlot) h.store(nullptr, std::memory_order_relaxed);
    for (auto& k : midiKinds) k.store(0, std::memory_order_relaxed);
    for (auto& t : sidechainTrack) t.store(-1, std::memory_order_relaxed);
    for (auto& l : lineSlot) l.store(-1, std::memory_order_relaxed);
    fx::setExternal(&CellRack::hook, this);
}

CellRack::~CellRack()
{
    fx::setExternal(nullptr, nullptr);
    for (auto& h : bySlot) h.store(nullptr, std::memory_order_release);
    if (midi)
        for (auto& [slot, c] : cells) midi->forget(*c.host);
    cells.clear();      // each host asks its cell to leave, and waits for it
    stopping.clear();
}

void CellRack::addSlot(int slot, const std::string& prefix, Parameter* type)
{
    if (slot >= 0 && slot < ChannelMixer::slotCount && type)
        slots.push_back({slot, prefix, type});
}

int CellRack::typeOf(const SlotInfo& s)
{
    if (s.type->retired()) return fx::none;
    if (s.slot == polySlot(rack99)) return s.type->boolValue() ? rackType : static_cast<int>(fx::none);
    if (s.slot >= polySlot(polyCount)) return s.type->boolValue() ? machineTypes + s.slot - polySlot(polyCount) : static_cast<int>(fx::none);
    return s.slot >= polySlot(0) ? polyType(s.type->intValue()) : s.type->intValue();
}

int CellRack::polyType(int synth) { return synth >= 0 && synth < polyKinds ? polyTypes[synth] : static_cast<int>(fx::none); }

std::vector<std::string> CellRack::polyNames()
{
    std::vector<std::string> names{"OFF"};
    for (int k = 1; k < polyKinds; ++k) {
        const auto s = std::find_if(std::begin(polySynths), std::end(polySynths), [&](const Synth& x) { return x.program.type == polyTypes[k]; });
        names.push_back(s != std::end(polySynths) ? s->name : fx::typeInfo(polyTypes[k]).name);
    }
    return names;
}

void CellRack::polyMidi(int index, const unsigned char* bytes, std::size_t count, bool addressed)
{
    if (count == 0 || count > 3 || bytes[0] < 0x80 || bytes[0] >= 0xF0) return;
    cell::MidiEvent e{};
    for (std::size_t i = 0; i < count; ++i) e.bytes[i] = bytes[i];
    e.bytes[3] = addressed ? 1 : 0;   // MidiEvent::addressed
    Poly& p = polys[static_cast<std::size_t>(index)];
    const std::lock_guard<std::mutex> lock(p.writers);
    const unsigned head = p.head.load(std::memory_order_relaxed);
    if (head - p.tail.load(std::memory_order_acquire) >= p.notes.size()) return;
    p.notes[head % p.notes.size()] = e;
    p.head.store(head + 1, std::memory_order_release);
}

void CellRack::polyMod(int index, int param, float depth, const float* source, unsigned int frames)
{
    if (param < 0 || param >= cell::modParams || !source || frames == 0) return;
    float sum = 0.0f;
    for (unsigned int f = 0; f < frames; ++f) sum += source[f];
    Poly& p = polys[static_cast<std::size_t>(index)];
    p.mods[static_cast<std::size_t>(param)] = depth * sum / static_cast<float>(frames);
    p.mask |= std::uint64_t{1} << param;
}

void CellRack::queue(int machine, const TimedNote& event)
{
    if (machine < 0 || machine >= drm::machines) return;
    Timed& t = timed[static_cast<std::size_t>(machine)];
    const std::lock_guard<std::mutex> lock(t.writers);
    const unsigned head = t.head.load(std::memory_order_relaxed);
    if (head - t.tail.load(std::memory_order_acquire) >= t.ring.size()) return;
    t.ring[head % t.ring.size()] = event;
    t.head.store(head + 1, std::memory_order_release);
}

void CellRack::machineNote(int machine, int note, int velocity, std::uint64_t frame, const hit::Shape& shape)
{
    queue(machine, {frame, static_cast<std::uint8_t>(std::clamp(note, 0, 127)), static_cast<std::uint8_t>(std::clamp(velocity, 1, 127)), shape});
}

void CellRack::machineLock(const Parameter& param, float value, std::uint64_t frame, std::uint32_t frames)
{
    if (param.role() != ParamRole::cellParam || frames == 0) return;
    const int slot = param.index() / cell::maxParams, ours = param.index() % cell::maxParams;
    const auto it = cells.find(slot);
    if (it == cells.end() || ours >= static_cast<int>(it->second.bound.size())) return;
    const int b = it->second.bound[static_cast<std::size_t>(ours)];
    if (b < 0) return;
    TimedNote n{frame, 0, 0, {}};
    n.param = b;
    n.value = value;
    n.frames = frames;
    queue(slot - polySlot(polyCount), n);
}

std::vector<plock::Choice> CellRack::machineChoices(int machine) const
{
    std::vector<plock::Choice> out;
    const auto it = cells.find(polySlot(polyCount + machine));
    if (it == cells.end() || !it->second.registered) return out;
    for (std::uint32_t i = 0; i < it->second.desc.paramCount; ++i) {
        const cell::ParamInfo& p = it->second.desc.params[i];
        out.push_back({it->second.prefix + "." + it->second.key + "." + p.id, p.label, p.group});
    }
    return out;
}

void CellRack::sendTimed(int machine, CellHost* host, std::uint64_t from, unsigned int frames)
{
    Timed& t = timed[static_cast<std::size_t>(machine)];
    const unsigned head = t.head.load(std::memory_order_acquire);
    unsigned tail = t.tail.load(std::memory_order_relaxed);
    for (; tail != head && t.count < t.waiting.size(); ++tail) {   // in order of their frames, and as they came on one
        const TimedNote n = t.ring[tail % t.ring.size()];
        std::size_t at = t.count++;
        for (; at > 0 && t.waiting[at - 1].frame > n.frame; --at) t.waiting[at] = t.waiting[at - 1];
        t.waiting[at] = n;
    }
    t.tail.store(tail, std::memory_order_release);
    std::size_t done = 0, kept = 0;
    int locks = 0;
    for (; done < t.count && t.waiting[done].frame < from + frames; ++done) {   // with no cell to take them they are let go
        const TimedNote n = t.waiting[done];
        if (!host) continue;
        const std::uint32_t at = n.frame <= from ? 0u : static_cast<std::uint32_t>(n.frame - from);
        if (n.param >= 0) {
            if (locks++ >= locksPerBlock) {   // the next block takes what is left of it
                const std::uint64_t end = n.frame + n.frames, next = from + frames;
                if (end <= next) continue;
                TimedNote& later = t.waiting[kept++];
                later = n;
                later.frame = next;
                later.frames = static_cast<std::uint32_t>(end - next);
                continue;
            }
            host->sendLock(0, at, n.param, n.value, n.frames);
            continue;
        }
        hit::write(n.shape, n.note, n.velocity, [&](std::uint8_t a, std::uint8_t b, std::uint8_t c) { host->sendMidi(0, {at, {a, b, c, 0}}); });
    }
    std::copy(t.waiting.begin() + static_cast<std::ptrdiff_t>(done), t.waiting.begin() + static_cast<std::ptrdiff_t>(t.count), t.waiting.begin() + static_cast<std::ptrdiff_t>(kept));
    t.count -= done - kept;
}

const float* CellRack::machineOut(int machine, int channel) const
{
    const Poly& p = polys[static_cast<std::size_t>(polyCount + machine)];
    return p.host ? p.host->output(0, channel) : nullptr;
}

void CellRack::polyBegin(int index, unsigned int frames, const cell::Transport& now, std::uint64_t blockStart)
{
    Poly& p = polys[static_cast<std::size_t>(index)];
    CellHost* host = bySlot[static_cast<std::size_t>(polySlot(index))].load(std::memory_order_acquire);
    const bool up = host && host->live();
    const unsigned head = p.head.load(std::memory_order_acquire);
    unsigned tail = p.tail.load(std::memory_order_relaxed);
    for (; tail != head; ++tail)   // with no synth to take them they are let go: not played minutes later
        if (up) host->sendMidi(0, p.notes[tail % p.notes.size()]);
    p.tail.store(tail, std::memory_order_release);
    if (index >= polyCount && index < rack99)   // a block behind it plays what is heard in the next block now: its hits are on time
        sendTimed(index - polyCount, up ? host : nullptr, blockStart + (up && !host->isSynchronous() ? frames : 0), frames);
    p.host = nullptr;
    if (up) {
        cell::Transport t = now;
        if (!host->isSynchronous()) {   // heard a block later
            t.beat += t.beatsPerFrame * frames;
            t.frame += frames;
        }
        CellHost::BlockOptions options;
        options.mod = p.mods.data();
        options.modMask = p.mask;
        std::array<const float*, cell::maxChannels> feeds{};
        if (index == rack99) {   // the strips it hears: their last block, as none has run yet
            for (std::size_t i = 0; i < rackFeeds.size(); ++i)
                if (const int track = rackFeeds[i].load(std::memory_order_relaxed) - 1; track >= 0) feeds[i] = fx::sidechainOf(track);
            options.feeds = feeds.data();
        }
        if (host->beginBlock(0, frames, t, options)) p.host = host;
    }
    p.mask = 0;
}

bool CellRack::polyEnd(int index, float* left, float* right, unsigned int frames, std::int64_t deadlineNs)
{
    Poly& p = polys[static_cast<std::size_t>(index)];
    return p.host && p.host->endBlock(0, left, right, frames, deadlineNs);
}

bool CellRack::rackMidi(cell::MidiEvent& e)
{
    CellHost* host = bySlot[static_cast<std::size_t>(polySlot(rack99))].load(std::memory_order_acquire);
    return host && host->receiveMidi(0, e);
}

bool CellRack::isCell(int type) { return programOf(type) != nullptr; }

namespace {
/// @brief A short message as the cells' rings carry it, and its cell::MidiKind (0: not one they carry).
std::uint32_t eventOf(const unsigned char* bytes, std::size_t count, cell::MidiEvent& e)
{
    if (count == 0 || bytes[0] < 0x80 || count > 3) return 0;
    e = cell::MidiEvent{};
    for (std::size_t i = 0; i < count; ++i) e.bytes[i] = bytes[i];
    const unsigned char status = bytes[0];
    switch (status & 0xF0) {
    case 0x80:
    case 0x90: return cell::midiNote;
    case 0xA0: return cell::midiPolyPressure;
    case 0xB0: return cell::midiControl;
    case 0xC0: return cell::midiProgram;
    case 0xD0: return cell::midiChannelPressure;
    case 0xE0: return cell::midiPitchBend;
    default: return status == 0xF8 || status == 0xFA || status == 0xFB || status == 0xFC || status == 0xF2 ? cell::midiClock : 0u;
    }
}
}  // namespace

void CellRack::sendTo(std::size_t s, const cell::MidiEvent& e, std::uint32_t kind)
{
    if ((midiKinds[s].load(std::memory_order_relaxed) & kind) == 0) return;
    if (CellHost* host = bySlot[s].load(std::memory_order_acquire))   // a host outlives its slot by a second
        host->sendMidi(0, e);
}

void CellRack::midiIn(const unsigned char* bytes, std::size_t count)
{
    cell::MidiEvent e;
    if (const std::uint32_t kind = eventOf(bytes, count, e))
        for (std::size_t s = 0; s < static_cast<std::size_t>(ChannelMixer::slotCount); ++s) sendTo(s, e, kind);   // the inserts'; POLY has a destination of its own
}

void CellRack::midiLine(int line, const unsigned char* bytes, std::size_t count)
{
    if (line < 0 || line >= fxlines::count) return;
    const int slot = lineSlot[static_cast<std::size_t>(line)].load(std::memory_order_acquire);
    cell::MidiEvent e;
    const std::uint32_t kind = slot >= 0 ? eventOf(bytes, count, e) : 0u;
    if (kind == 0) return;
    if (const int knob = kind == cell::midiControl && slot < ChannelMixer::slotCount ? cell::knobOf(e.bytes[1]) : -1; knob >= 0)
        if (Parameter* p = knobs[static_cast<std::size_t>(slot)][static_cast<std::size_t>(knob)].load(std::memory_order_acquire)) {
            p->setNormalized(static_cast<float>(e.bytes[2] & 127) / 127.0f);
            return;
        }
    e.bytes[3] = 1;   // MidiEvent::addressed
    sendTo(static_cast<std::size_t>(slot), e, kind);
}

void CellRack::giveLines()
{
    std::array<Cell*, fxlines::count> on{};
    std::array<int, fxlines::count> at{};
    at.fill(-1);
    std::vector<std::pair<int, Cell*>> without;
    for (auto& [slot, c] : cells) {
        if (!c.line || c.line->retired()) continue;
        const int l = c.line->intValue() - 1;
        if (l >= 0 && l < fxlines::count && !on[static_cast<std::size_t>(l)]) on[static_cast<std::size_t>(l)] = &c, at[static_cast<std::size_t>(l)] = slot;
        else without.emplace_back(slot, &c);   // new, or a copy of a slot with one: the first that is free
    }
    for (auto& [slot, c] : without) {
        std::size_t l = 0;
        while (l < on.size() && on[l]) ++l;
        const float line = l < on.size() ? static_cast<float>(l + 1) : 0.0f;
        if (c->line->value() != line) c->line->set(line);
        if (l < on.size()) on[l] = c, at[l] = slot;
    }
    for (std::size_t l = 0; l < on.size(); ++l) {
        lineSlot[l].store(at[l], std::memory_order_release);
        std::string name;
        if (on[l])
            for (const SlotInfo& s : slots)
                if (s.slot == at[l]) name = fx::typeInfo(typeOf(s)).name;
        if (fxlines::effects()[l] != name) fxlines::effects()[l] = name, ++linesChanged;
    }
}

std::vector<CellRack::Port> CellRack::ports() const
{
    std::vector<Port> out;
    for (const auto& [slot, c] : cells) {
        if (slot >= ChannelMixer::slotCount || (!c.sidechain && !c.line)) continue;
        for (const SlotInfo& s : slots)
            if (s.slot == slot) out.push_back({slot, c.prefix, typeOf(s), c.key, c.sidechain, c.line});
    }
    return out;
}

bool CellRack::isRouting(const std::string& id)
{
    const auto ends = [&id](const char* with, std::size_t n) { return id.size() >= n && id.compare(id.size() - n, n, with) == 0; };
    return ends("sc.track", 8) || ends("midi.line", 9);
}

const char* CellRack::program(int type)
{
    const Program* p = programOf(type);
    return p ? p->program : nullptr;
}

const char* CellRack::key(int type)
{
    const Program* p = programOf(type);
    return p ? p->key : nullptr;
}

void CellRack::attach(const SlotInfo& s, int type)
{
    const Program* program = programOf(type);
    if (!program)
        return;
    if (static_cast<int>(cells.size()) >= maxCells) {
        if (!warnedFull)
            std::fprintf(stderr, "cells: %d already run; %s passes its signal\n", maxCells, s.prefix.c_str());
        warnedFull = true;
        return;
    }
    Cell& c = cells[s.slot];
    c.prefix = s.prefix;
    c.program = program->program;
    c.key = program->key;
    c.path = CellHost::defaultPath(c.program);
    std::string error;
    if (!cellui::readSections(c.path, c.sections, error))   // the cell will not start either; its host says why
        std::fprintf(stderr, "cells: %s\n", error.c_str());
    c.uiHost = std::make_unique<Host>();
    c.uiHost->rack = this;
    c.uiHost->cell = &c;
    c.host = std::make_unique<CellHost>(c.program + " " + s.prefix, c.path, realtime::cellPriority);
    c.host->setSynchronous(!pipelined(c.program));
    bySlot[static_cast<std::size_t>(s.slot)].store(c.host.get(), std::memory_order_release);
}

void CellRack::detach(int slot)
{
    const auto it = cells.find(slot);
    if (it == cells.end())
        return;
    midiKinds[static_cast<std::size_t>(slot)].store(0, std::memory_order_relaxed);
    if (slot < ChannelMixer::slotCount)
        for (auto& k : knobs[static_cast<std::size_t>(slot)]) k.store(nullptr, std::memory_order_release);
    sidechainTrack[static_cast<std::size_t>(slot)].store(-1, std::memory_order_relaxed);
    bySlot[static_cast<std::size_t>(slot)].store(nullptr, std::memory_order_release);
    Cell& c = it->second;
    if (midi)
        midi->forget(*c.host);
    for (std::size_t i = 0; i < c.ids.size(); ++i) params.retire(c.paramId(static_cast<int>(i)));
    if (c.sidechain)
        params.retire(c.sidechain->id());
    if (c.line)
        params.retire(c.line->id());
    stopping.emplace_back(std::chrono::steady_clock::now(), std::move(c.host));
    cells.erase(it);
    warnedFull = false;
}

void CellRack::bind(int slot, Cell& c)
{
    const auto room = std::make_unique<cell::Descriptor>();   // large for a thread's stack
    cell::Descriptor& d = *room;
    if (!c.host->descriptor(d))
        return;
    // what the cell has that is not registered yet (all of it, the first time)
    bool changedShape = !c.registered || d.paramCount != c.desc.paramCount || d.meterCount != c.desc.meterCount;
    for (std::uint32_t i = 0; i < d.paramCount; ++i) {
        const cell::ParamInfo& pi = d.params[i];
        if (!changedShape && std::string(pi.id) != c.desc.params[i].id)
            changedShape = true;
        if (std::find(c.ids.begin(), c.ids.end(), pi.id) != c.ids.end() || c.ids.size() >= static_cast<std::size_t>(cell::maxParams))
            continue;
        const int ours = static_cast<int>(c.ids.size());
        c.ids.push_back(pi.id);
        const std::string group = pi.group;
        const std::string label = group.empty() ? std::string(pi.label) : group.substr(0, group.find(' ')) + " " + pi.label;
        const int index = slot * cell::maxParams + ours;
        Parameter* p;
        if (pi.kind == cell::option) {
            std::vector<std::string> names;
            for (std::uint32_t o = 0; o < pi.options; ++o) names.push_back(pi.optionNames[o]);
            p = &params.add(c.paramId(ours), label, ParamKind::option, 0, static_cast<float>(std::max<std::uint32_t>(pi.options, 1) - 1), 1,
                            pi.def, ParamRole::cellParam, index, names);
        } else {
            p = &params.add(c.paramId(ours), label, ParamKind::real, pi.min, pi.max, (pi.max - pi.min) / 200.0f, pi.def,
                            ParamRole::cellParam, index);
        }
        p->setSection(group);
        c.values.push_back(p->value());   // a session's (from the stash), or the default
    }
    c.desc = d;
    c.registered = true;
    midiKinds[static_cast<std::size_t>(slot)].store(d.midiIn, std::memory_order_relaxed);
    // a cell that takes a sidechain (inputs 2-3): which track feeds it, a value of the slot's own
    // that the session keeps like the cell's (OFF: silence)
    if (d.channelsIn >= 4 && !c.sidechain) {
        std::vector<std::string> names{"OFF"};
        for (int t = 0; t < ChannelMixer::trackCount; ++t) names.push_back(ChannelMixer::trackName(t));
        c.sidechain = &params.add(c.prefix + "." + c.key + ".sc.track", "SC TRACK", ParamKind::option, 0,
                                  static_cast<float>(ChannelMixer::trackCount), 1, 0, ParamRole::none, slot, names);
    }
    if ((d.midiIn & (cell::midiNote | cell::midiKnobs)) != 0 && slot < ChannelMixer::slotCount && !c.line)   // one that takes notes, or controllers for its knobs: its line
        c.line = &params.add(c.prefix + "." + c.key + ".midi.line", "MIDI LINE", ParamKind::integer, 0, fxlines::count, 1, 0, ParamRole::none, slot);
    c.meters.assign(d.meterCount, 0.0f);
    for (std::uint32_t m = 0; m < d.meterCount; ++m) c.meters[m] = d.meters[m].kind == cell::gain ? 1.0f : 0.0f;

    // bind by id, and give it every value
    c.bound.assign(c.ids.size(), -1);
    c.ownVersion = ~std::uint64_t{0};
    for (std::size_t i = 0; i < c.ids.size(); ++i) {
        const int b = c.host->paramIndex(c.ids[i]);
        c.bound[i] = b;
        if (b >= 0)
            c.host->setParam(0, b, c.values[i]);
        if ((d.midiIn & cell::midiKnobs) != 0 && slot < ChannelMixer::slotCount && b >= 0 && static_cast<std::size_t>(b) < knobs[0].size())
            knobs[static_cast<std::size_t>(slot)][static_cast<std::size_t>(b)].store(params.find(c.paramId(static_cast<int>(i))), std::memory_order_release);
    }
    // the panel: made the first time, and again when the cell is not the one it was made for
    if (!c.ui || changedShape)
        c.ui = std::make_unique<CellUi>(d, c.sections, *c.uiHost, c.program);
}
void CellRack::poll(unsigned int engineRate)
{
    this->engineRate.store(static_cast<double>(engineRate), std::memory_order_relaxed);
    for (InstrumentCell* i : instruments) i->poll(engineRate);
    for (const SlotInfo& s : slots) {
        const int type = typeOf(s);
        const auto it = cells.find(s.slot);
        const bool wanted = programOf(type) != nullptr;
        if (it != cells.end() && (!wanted || it->second.program != programOf(type)->program))
            detach(s.slot);
        if (wanted && cells.count(s.slot) == 0)
            attach(s, type);
    }

    for (auto& [slot, c] : cells) {
        CellHost& host = *c.host;
        if (engineRate > 0)
            host.setSampleRate(engineRate);
        const bool live = host.live();
        const unsigned int g = host.generation();
        if (live && g != c.boundGeneration) {   // a cell has (re)started
            c.boundGeneration = g;
            bind(slot, c);
        }
        if (live && midi && c.registered && (c.desc.wantsDevices || c.desc.rawMidiIn || c.desc.rawMidiOut))
            midi->serve(host, c.desc);
        if (live && !c.meters.empty()) {
            float m[cell::maxMeters];
            const int n = host.takeMeters(0, m, cell::maxMeters);
            for (int i = 0; i < n && i < static_cast<int>(c.meters.size()); ++i) c.meters[static_cast<std::size_t>(i)] = m[i];
        }
        if (c.ui)
            c.ui->tick();
        sidechainTrack[static_cast<std::size_t>(slot)].store(c.sidechain && !c.sidechain->retired() ? c.sidechain->intValue() - 1 : -1,
                                                             std::memory_order_relaxed);
    }
    giveLines();
    for (std::size_t i = 0; i < rackFeeds.size(); ++i) rackFeeds[i].store(rackInputs[i] ? rackInputs[i]->intValue() : 0, std::memory_order_relaxed);

    // stopped cells: destroyed once no block can be in them, on a thread of their own (a host
    // waits up to a second and a half for its cell to leave)
    const auto now = std::chrono::steady_clock::now();
    for (auto it = stopping.begin(); it != stopping.end();) {
        if (now - it->first < stopGrace) {
            ++it;
            continue;
        }
        std::thread([h = std::move(it->second)]() mutable { h.reset(); }).detach();
        it = stopping.erase(it);
    }
}

void CellRack::setParam(int slot, int index, float value)
{
    const auto it = cells.find(slot);
    if (it == cells.end() || index < 0 || index >= static_cast<int>(it->second.ids.size()))
        return;
    Cell& c = it->second;
    c.values[static_cast<std::size_t>(index)] = value;
    const int b = c.bound[static_cast<std::size_t>(index)];
    if (b >= 0 && c.boundGeneration == c.host->generation())
        c.host->setParam(0, b, value);
    if (c.ui && b >= 0)
        c.ui->changed(b);
}

bool CellRack::hasRack(int type)
{
    const char* name = program(type);
    if (!name) return false;
    static std::map<int, bool> known;
    const auto it = known.find(type);
    if (it != known.end()) return it->second;
    cellui::Sections sections;
    std::string error;
    return known[type] = cellui::readSections(CellHost::defaultPath(name), sections, error) && sections.lua.find("function onRack(") != std::string::npos;
}

CellRack::Panel CellRack::panel(const std::string& prefix)
{
    Panel p;
    for (auto& [slot, c] : cells)
        if (c.prefix == prefix) {
            p.ui = c.ui.get();
            p.host = c.uiHost.get();
            p.live = c.host->live();
            p.sidechain = c.sidechain;
            p.line = c.line;
            if (!p.live)
                p.event = c.host->lastEvent();
            break;
        }
    return p;
}

Parameter* CellRack::Host::param(int index)
{
    // the cell's index -> ours: a panel asks for hundreds a frame, so they are looked up once
    if (const std::uint64_t now = rack->params.layoutVersion(); cell->ownVersion != now) {
        cell->ownVersion = now;
        cell->own.assign(static_cast<std::size_t>(cell::maxParams), nullptr);
        for (std::size_t i = 0; i < cell->bound.size(); ++i)
            if (cell->bound[i] >= 0) cell->own[static_cast<std::size_t>(cell->bound[i])] = rack->params.find(cell->paramId(static_cast<int>(i)));
    }
    return index >= 0 && index < static_cast<int>(cell->own.size()) ? cell->own[static_cast<std::size_t>(index)] : nullptr;
}

float CellRack::Host::value(int index)
{
    const Parameter* p = param(index);
    return p ? p->value() : 0.0f;
}

void CellRack::Host::setValue(int index, float value)
{
    if (Parameter* p = param(index))
        p->set(value);
}

float CellRack::Host::stands(int index)
{
    // only for one that follows: any other is where it was set, and this frame's setting has not been to the cell yet
    float v = value(index);
    if (index >= 0 && index < static_cast<int>(cell->desc.paramCount) && cell->desc.params[index].follows && v < 0.0f)
        cell->host->stands(0, index, v);
    return v;
}
std::string CellRack::Host::text(int index)
{
    char out[cell::textSize + 1];
    if (cell->host->live() && cell->host->paramText(0, index, out, sizeof out))
        return out;
    // the cell is down: the option's name, or the number
    const Parameter* p = param(index);
    if (!p || index < 0 || index >= static_cast<int>(cell->desc.paramCount))
        return "";
    const cell::ParamInfo& pi = cell->desc.params[index];
    if (pi.kind == cell::option)
        return p->intValue() >= 0 && p->intValue() < static_cast<int>(pi.options) ? pi.optionNames[p->intValue()] : "";
    if (pi.min == 0.0f && pi.max == 1.0f)
        std::snprintf(out, sizeof out, "%.0f%%", static_cast<double>(p->value()) * 100.0);
    else
        std::snprintf(out, sizeof out, "%.2f", static_cast<double>(p->value()));
    return out;
}

float CellRack::Host::meter(int index)
{
    return index >= 0 && index < static_cast<int>(cell->meters.size()) ? cell->meters[static_cast<std::size_t>(index)] : 0.0f;
}

int CellRack::Host::trace(int index, float* out, int capacity) { return cell->host ? cell->host->trace(0, index, out, capacity) : 0; }

std::string CellRack::Host::folder()
{
    const auto end = cell->path.rfind('/');
    return end == std::string::npos ? "." : cell->path.substr(0, end);
}

bool CellRack::Host::coreValue(const std::string& id, float& value)
{
    const Parameter* p = rack->params.find(id);
    if (!p || p->retired())
        return false;
    value = p->value();
    return true;
}

bool CellRack::Host::setCoreValue(const std::string& id, float value)
{
    // the slot's own values only (its SEND, RETURN, its cell's): a panel reaches no further
    if (id.rfind(cell->prefix + ".", 0) != 0)
        return false;
    Parameter* p = rack->params.find(id);
    if (!p || p->retired())
        return false;
    p->set(value);
    return true;
}

double CellRack::Host::tempo() { return rack->tempo; }
double CellRack::Host::beat() { return rack->beat; }
bool CellRack::Host::running() { return rack->running; }

std::string CellRack::Host::slot() { return cell->prefix; }
void CellRack::Host::play(int note, int velocity)
{
    for (const SlotInfo& s : rack->slots) {
        const int index = s.slot - polySlot(0);
        if (index < 0 || (index >= polyCount && index != rack99) || s.prefix != cell->prefix) continue;
        const unsigned char bytes[3] = {static_cast<unsigned char>(velocity > 0 ? 0x90 : 0x80), static_cast<unsigned char>(note & 127), static_cast<unsigned char>(velocity)};
        return rack->polyMidi(index, bytes, 3, true);
    }
    if (velocity > 0) rack->machineNote(drm::find(cell->prefix), note, velocity, 0);   // no machine: nothing
}

unsigned int CellRack::Host::presetsVersion() { return rack->shelf ? rack->shelf->version() : 0u; }
std::vector<CellUi::Host::Preset> CellRack::Host::presets() { return rack->shelf ? rack->shelf->kept(cell->program) : std::vector<Preset>{}; }
bool CellRack::Host::savePreset(const std::string& name, std::vector<std::pair<std::string, float>> values)
{
    return rack->shelf && rack->shelf->keep(cell->program, name, std::move(values));
}
void CellRack::Host::removePreset(const std::string& name)
{
    if (rack->shelf) rack->shelf->drop(cell->program, name);
}

std::vector<CellRack::Status> CellRack::status() const
{
    std::vector<Status> out;
    for (const auto& [slot, c] : cells) {
        Status s;
        s.slot = c.prefix;
        s.program = c.program;
        s.live = c.host->live();
        s.pid = c.host->pid();
        s.restarts = c.host->restarts();
        s.late = c.host->lateBlocks();
        s.synchronous = c.host->isSynchronous();
        s.behind = c.host->fellBehind();
        s.event = c.host->lastEvent();
        out.push_back(std::move(s));
    }
    for (const InstrumentCell* i : instruments) {
        const CellHost* host = i->cell();
        if (!host) continue;
        Status s;
        s.slot = i->slot();
        s.program = i->program();
        s.live = host->live();
        s.pid = host->pid();
        s.restarts = host->restarts();
        s.late = host->lateBlocks();
        s.synchronous = host->isSynchronous();
        s.event = host->lastEvent();
        out.push_back(std::move(s));
    }
    if (others) others(out);
    return out;
}

void CellRack::restartAll()
{
    for (auto& [slot, c] : cells) c.host->restart();
    for (InstrumentCell* i : instruments) i->restart();
    if (restartOthers) restartOthers();
}

void CellRack::setPipelined(const std::string& program, bool on)
{
    if (alwaysPipelined(program)) return;
    if (on) pipelinedPrograms.insert(program);
    else pipelinedPrograms.erase(program);
    for (auto& [slot, c] : cells)
        if (c.program == program) c.host->setSynchronous(!on);
    for (InstrumentCell* i : instruments)
        if (i->program() == program) i->setPipelined(on);
}

std::string CellRack::pipelinedList() const
{
    std::string out;
    for (const std::string& p : pipelinedPrograms) out += (out.empty() ? "" : ",") + p;
    return out;
}

void CellRack::setPipelinedList(const std::string& list)
{
    pipelinedPrograms.clear();
    std::size_t at = 0;
    while (at <= list.size()) {
        const std::size_t comma = std::min(list.find(',', at), list.size());
        if (comma > at) pipelinedPrograms.insert(list.substr(at, comma - at));
        at = comma + 1;
    }
    for (auto& [slot, c] : cells) c.host->setSynchronous(!pipelined(c.program));
    for (InstrumentCell* i : instruments) i->setPipelined(pipelined(i->program()));
}

std::vector<std::string> CellRack::modNames(int slot) const
{
    std::vector<std::string> out;
    const auto it = cells.find(slot);
    if (it == cells.end() || !it->second.registered)
        return out;
    const cell::Descriptor& d = it->second.desc;
    for (std::uint32_t i = 0; i < d.paramCount && i < static_cast<std::uint32_t>(cell::modParams); ++i) {
        if (it->second.program == e99::program && std::string(d.params[i].id).find(".at") != std::string::npos) break;   // past the rack's knobs: places, switches, cables
        std::string name = d.params[i].id;   // the id: unique where labels repeat ("mb.thresh", "wb.thresh")
        for (char& ch : name) ch = ch == '.' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        out.push_back(std::move(name));
    }
    return out;
}

bool CellRack::hook(void* context, int slot, float* left, float* right, unsigned int frames, const fx::Timing& timing, const float* mod,
                    std::uint64_t modMask)
{
    if (slot < 0 || slot >= ChannelMixer::slotCount)
        return false;
    CellRack* rack = static_cast<CellRack*>(context);
    CellHost* host = rack->bySlot[static_cast<std::size_t>(slot)].load(std::memory_order_acquire);
    if (!host)
        return false;
    // the time the block is heard at: now when the cell is waited for, else a block later
    const bool sync = host->isSynchronous();
    const unsigned int ahead = sync ? 0u : frames;
    cell::Transport t{};
    t.beatsPerFrame = timing.beatsPerFrame;
    t.beat = timing.beat + timing.beatsPerFrame * ahead;
    t.tempo = timing.bpm;
    t.frame = timing.frame + ahead;
    t.beatsPerBar = t.beatUnit = 4;
    t.flags = timing.running ? cell::transportRunning : 0u;
    CellHost::BlockOptions options;
    options.mod = mod;
    options.modMask = mod ? modMask : 0u;
    const int sc = rack->sidechainTrack[static_cast<std::size_t>(slot)].load(std::memory_order_relaxed);
    if (sc >= 0)
        options.sidechain = fx::sidechainOf(sc);   // before its fader, this block's (or the last)
    if (sync) {   // done by insertShare of the block's time, counted from its start
        const double rate = rack->engineRate.load(std::memory_order_relaxed);
        const double seconds = (rate > 0.0 ? frames / rate : frames / 48000.0) * insertShare;
        const std::int64_t start = timing.startNs ? timing.startNs : CellHost::nowNs();
        options.deadlineNs = start + static_cast<std::int64_t>(seconds * 1e9);
    }
    return host->process(0, left, right, frames, t, options);
}
