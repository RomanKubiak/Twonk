#include "ChipView.hpp"

#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "GAME/ArcadeSynth.hpp"
#include "MIXER/ChannelMixer.hpp"
#include "NOTES/KeyArp.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

/// @file ChipView.cpp
/// @brief The CHIP page: its tabs, what can be added, the line over each chip's panel (ChipView.hpp).

using N = widgets::Neon;

namespace {
constexpr float W = 2000.0f;
std::string knobId(int slot, int k) { return "chip." + std::to_string(slot + 1) + ".p" + std::to_string(k); }

/// @brief Whether the files a chip needs are there: only the machines and the talking ones need any.
bool romsOf(chip::Type type)
{
    const std::filesystem::path roms = chip::romFolder();
    std::error_code ec;
    const auto there = [&](const char* name) { return std::filesystem::exists(roms / name, ec); };
    switch (type) {
    case chip::Type::esq1: return there("esq1");
    case chip::Type::sp0256: return there("al2.bin") || there("sp0256-al2.bin");
    case chip::Type::votrax: return there("sc01a.bin");
    case chip::Type::tms5220: return there("zankor");
    default: return true;
    }
}
}  // namespace

const std::vector<std::vector<int>>& chiplook::presets(chip::Type type)
{
    static std::array<std::vector<std::vector<int>>, static_cast<std::size_t>(chip::Type::count)> all;
    auto& t = all[static_cast<std::size_t>(type)];
    if (t.empty())
        for (int p = 0; p < static_cast<int>(chip::presets(type).size()); ++p) t.push_back(chip::presetValues(type, p));
    return t;
}

ImU32 chiplook::hue(chip::Type type)
{
    using T = chip::Type;
    switch (type) {
    case T::opl3: return N::cyan;
    case T::opll: return N::green;
    case T::opm: return N::pink;
    case T::opn2: return N::blue;
    case T::opz: return N::violet;
    case T::opq: return N::orange;
    case T::sid6581: return N::violet;
    case T::sid8580: return N::cyan;
    case T::ay: return N::green;
    case T::sn76489: return N::blue;
    case T::nes: return N::red;
    case T::gameboy: return N::green;
    case T::pokey: return N::orange;
    case T::scc: return N::pink;
    case T::cz: return N::cyan;
    case T::mt65: return N::yellow;
    case T::esq1: return N::red;
    default: return N::yellow;
    }
}

const char* chiplook::what(chip::Type type)
{
    using T = chip::Type;
    switch (type) {
    case T::opl3: return "SOUND BLASTER FM, 18 VOICES";
    case T::opll: return "MSX FM, 15 SOUNDS AND ONE OF YOUR OWN";
    case T::opm: return "DX21 AND X68000, 4 OPERATORS";
    case T::opn2: return "MEGA DRIVE, 4 OPERATORS";
    case T::opz: return "TX81Z, 4 OPERATORS, 8 WAVES";
    case T::opq: return "PSR-70, 4 OPERATORS";
    case T::sid6581: return "COMMODORE 64, THE ROUGH FILTER";
    case T::sid8580: return "COMMODORE 64C, THE CLEAN FILTER";
    case T::ay: return "SPECTRUM AND ATARI ST, BUZZERS";
    case T::sn76489: return "MASTER SYSTEM, SQUARES AND NOISE";
    case T::nes: return "PULSES, A TRIANGLE, NOISE";
    case T::gameboy: return "PULSES, A SMALL WAVETABLE";
    case T::pokey: return "ATARI 800, GRITTY DISTORTIONS";
    case T::scc: return "KONAMI'S MSX GAMES, 5 WAVETABLES";
    case T::cz: return "CZ-101, PHASE DISTORTION";
    case T::mt65: return "A HOME KEYBOARD'S SOFT ORGANS";
    case T::esq1: return "THE WHOLE MACHINE, 8 VOICES";
    case T::sp0256: return "WORDS FROM A LIST";
    case T::votrax: return "WORDS IN AN OLDER VOICE";
    case T::tms5220: return "A PINBALL MACHINE'S PHRASES";
    default: return "";
    }
}

ChipView::ChipView(Engine& engine, Parameters& params)
    : engine(engine)
    , params(params)
    , hands([](int s) { return PolySeqView::device(PolySeq::polys + s); },
            [this](int s, const unsigned char* bytes, int) { this->engine.chips().note(s, bytes[1], (bytes[0] & 0xf0) == 0x90 ? bytes[2] : 0); }, false)
{
    // for the headless screenshots: what is under the chip
    if (const char* wanted = std::getenv("TWONK_CHIP_LOWER")) {
        const std::string w = wanted;
        lower = w == "none" ? none : w == "keys" ? keys : sequencer;
        full = w == "full";
    }
}

int ChipView::current() const
{
    if (engine.chips().type(slot) != chip::Type::none) return slot;
    for (int s = 0; s < ChipRack::slots; ++s)
        if (engine.chips().type(s) != chip::Type::none) return s;
    return -1;
}

void ChipView::load(int s, chip::Type type, int p)
{
    if (Parameter* t = params.find("chip." + std::to_string(s + 1) + ".type")) t->set(static_cast<float>(type));
    engine.chips().setType(s, type);   // now, not at the next look through the parameters: the page shows it at once
    const std::vector<chip::ParamSpec>& specs = chip::params(type);
    const std::vector<int> values = chip::presetValues(type, p);
    for (int k = 0; k < static_cast<int>(values.size()); ++k)
        if (Parameter* knob = params.find(knobId(s, k))) {
            const chip::ParamSpec& spec = specs[static_cast<std::size_t>(k)];
            knob->setRange(static_cast<float>(spec.min), static_cast<float>(spec.max));   // the last chip's would hold it back
            knob->set(static_cast<float>(values[static_cast<std::size_t>(k)]));
        }
    preset[static_cast<std::size_t>(s)] = p;
}

int ChipView::standing(int s, chip::Type type) const
{
    const auto& table = chiplook::presets(type);
    const auto is = [&](int p) {
        const std::vector<int>& v = table[static_cast<std::size_t>(p)];
        for (int k = 0; k < static_cast<int>(v.size()); ++k)
            if (const Parameter* q = params.find(knobId(s, k)); q && q->intValue() != v[static_cast<std::size_t>(k)]) return false;
        return true;
    };
    const int last = preset[static_cast<std::size_t>(s)], count = static_cast<int>(table.size());
    if (last < count && is(last)) return last;
    for (int p = 0; p < count; ++p)
        if (is(p)) return p;
    return -1;
}

int ChipView::add(chip::Type type)
{
    for (int s = 0; s < ChipRack::slots; ++s)
        if (engine.chips().type(s) == chip::Type::none) {
            load(s, type, 0);
            return s;
        }
    return -1;
}

void ChipView::remove(int s)
{
    const std::string p = "chip." + std::to_string(s + 1);
    hands.release();
    engine.chips().allNotesOff(s);
    rec::Recorder::get().arm(p, rec::off);
    KeyArp::of(Seq1601::chip1 + s).reset();
    PolySeq::of(PolySeq::polys + s).reset();
    for (int i = 0; i < params.count(); ++i) {
        Parameter& q = params.at(i);
        if (q.id().rfind(p + ".", 0) == 0 && !q.retired() && q.value() != q.defaultValue()) q.set(q.defaultValue());
    }
    engine.chips().setType(s, chip::Type::none);
    preset[static_cast<std::size_t>(s)] = 0;
}

void ChipView::demo()
{
    demoPending = true;
}

void ChipView::fillDemo()
{
    demoPending = false;
    static constexpr chip::Type first[] = {chip::Type::opz, chip::Type::sid6581, chip::Type::ay, chip::Type::opl3, chip::Type::gameboy, chip::Type::cz, chip::Type::esq1};
    for (int s = 0; s < 7; ++s) load(s, first[s], s == 1 || s == 2 ? 1 : 0);
    // TWONK_CHIP_SLOT picks the slot shown, for screenshots of the others; TWONK_CHIP_TYPE puts that chip in the first
    const char* shown = std::getenv("TWONK_CHIP_SLOT");
    slot = shown ? std::clamp(std::atoi(shown) - 1, 0, ChipRack::slots - 1) : 0;
    sfxShown = shown && std::atoi(shown) == ChipRack::slots + 1;   // one past the slots: GAME SFX
    if (const char* type = std::getenv("TWONK_CHIP_TYPE")) load(slot, static_cast<chip::Type>(std::clamp(std::atoi(type), 1, static_cast<int>(chip::Type::count) - 1)), 0);
    if (const char* view = std::getenv("TWONK_ESQ_VIEW")) esqView = std::clamp(std::atoi(view), 0, 2);   // and the ESQ-1's view
    if (lower == sequencer) {
        PolySeq& seq = PolySeq::of(PolySeq::polys + slot);
        static constexpr int line[] = {36, -1, 48, 36, -1, 39, 36, 51, 36, -1, 48, 34, -1, 46, 41, 43};
        for (int k = 0; k < 16; ++k)
            if (line[k] >= 0) seq.put(k, line[k] + 12, 1, k % 4 ? 85 : 115);
        for (const int p : {63, 67, 70}) seq.put(0, p, 6, 80);
    }
}

void ChipView::draw(ImVec2 pos, ImVec2 size)
{
    if (demoPending) fillDemo();
    const ChipRack& rack = engine.chips();
    std::vector<int> list;
    std::vector<widgets::DeviceTabs::Tab> names;
    int now = current(), at = -1;
    for (int s = 0; s < ChipRack::slots; ++s) {
        if (rack.type(s) == chip::Type::none) continue;
        if (s == now && !sfxShown) at = static_cast<int>(list.size());
        int same = 0;   // the second of a kind says so
        for (int o = 0; o < s; ++o) same += rack.type(o) == rack.type(s);
        std::string name = chip::typeName(rack.type(s));
        if (const std::size_t more = name.find(" ("); more != std::string::npos) name.resize(more);
        if (same) name += " " + std::to_string(same + 1);
        list.push_back(s);
        names.push_back({name, rack.sounding(s) > 0 ? 2 : 0});
    }
    const std::string name = at >= 0 ? names[static_cast<std::size_t>(at)].name : "";
    const float each = Theme::px(130.0f), between = Theme::px(4.0f);
    const int buttons = at >= 0 ? 3 : 1;   // GAME SFX is always there
    tabs.draw("chip", pos, size.x, names, at, at >= 0 ? name.c_str() : nullptr, static_cast<float>(buttons) * (each + between));
    const auto button = [&](int k, const char* label, bool lit) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - static_cast<float>(buttons - k) * (each + between), pos.y + Theme::px(3.0f)));
        ImGui::PushID(9320 + k);
        const bool tapped = widgets::button("lower", label, ImVec2(each, widgets::DeviceTabs::height() - Theme::px(6.0f)), lit);
        ImGui::PopID();
        return tapped;
    };
    if (at >= 0) {   // what is under it: the one lit touched again, nothing
        if (button(0, "KEYS", lower == keys)) lower = lower == keys ? none : keys, full = false;
        if (button(1, "SEQUENCER", lower == sequencer)) lower = lower == sequencer ? none : sequencer, full = false;
    }
    if (button(buttons - 1, "GAME SFX", sfxShown)) {
        sfxShown = !sfxShown;
        tabs.chosen();
    }
    if (tabs.adding && sfxShown) sfxShown = false;
    if (tabs.tapped >= 0) {
        slot = list[static_cast<std::size_t>(tabs.tapped)];
        now = slot, sfxShown = false, picking = -1;
        tabs.chosen();
    }
    if (tabs.removed && now >= 0) {
        remove(now);
        slot = std::max(0, current());
        picking = -1;
        tabs.chosen();
        return;
    }
    const float top = widgets::DeviceTabs::height(), pad = Theme::px(4.0f);
    const ImVec2 from(pos.x + pad, pos.y + top + pad), room(size.x - pad * 2.0f, size.y - top - pad * 2.0f);
    if (sfxShown || tabs.adding || now < 0) hands.release();
    if (sfxShown) {
        drawGameSfx(from, room);
        return;
    }
    if (tabs.adding || now < 0) {
        drawAdd(from, room);
        return;
    }
    romThere.clear();
    if (slot != now) slot = now, picking = -1;
    ImGui::PushID(9400 + now);
    // the keys or the sequencer from the page's foot, the panel over it
    ImVec2 above = room;
    const float gap = Theme::px(6.0f), tall = lower == none ? 0.0f : lower == keys ? std::clamp(room.y * 0.25f, Theme::px(150.0f), Theme::px(230.0f)) : full ? room.y : room.y * 0.46f;
    if (tall > 0.0f) above.y -= tall + gap;
    if (above.y > Theme::px(60.0f)) drawChip(from, above);
    const ImVec2 foot(from.x, from.y + room.y - tall), footSize(room.x, tall);
    if (lower == keys) hands.drawKeys(now, foot, footSize);
    else if (lower == sequencer) hands.drawSequencer(now, foot, footSize, full);
    else hands.release();
    ImGui::PopID();
}

void ChipView::drawAdd(ImVec2 pos, ImVec2 size)
{
    using T = chip::Type;
    if (romThere.empty())
        for (int t = 0; t < static_cast<int>(T::count); ++t) romThere.push_back(romsOf(static_cast<T>(t)));
    const float tall = W * size.y / size.x;
    ui.fit(pos, size, W, tall);
    ui.fill(0, 0, W, tall, N::night);
    std::array<int, static_cast<std::size_t>(T::count)> here{};
    int used = 0;
    for (int s = 0; s < ChipRack::slots; ++s)
        if (const T t = engine.chips().type(s); t != T::none) ++here[static_cast<std::size_t>(t)], ++used;
    const bool space = used < ChipRack::slots;
    const float jump = N::share(static_cast<int>(ImGui::GetTime() * 9.0)) > 0.93f ? 8.0f : 2.0f;
    ui.torn("ADD A CHIP", 30, 42, 700, 7.0f, N::white, jump);
    ui.write(space ? "TAP ONE. THE SAME ONE CAN BE THERE MORE THAN ONCE" : "ALL EIGHT PLACES ARE TAKEN: REMOVE ONE FIRST", 760, 42, W - 800, 3.0f, space ? N::dim : N::red, 1);
    struct Family { const char* name; ImU32 c; std::vector<T> chips; };
    static const std::vector<Family> families = {
        {"FREQUENCY MODULATION", N::pink, {T::opl3, T::opll, T::opm, T::opn2, T::opz, T::opq}},
        {"COMPUTERS AND CONSOLES", N::cyan, {T::sid6581, T::sid8580, T::ay, T::sn76489, T::nes, T::gameboy, T::pokey, T::scc}},
        {"KEYBOARDS", N::yellow, {T::cz, T::mt65, T::esq1}},
        {"THEY TALK", N::green, {T::sp0256, T::votrax, T::tms5220}}};
    constexpr int across = 4;
    int rows = 0;
    for (const Family& f : families) rows += (static_cast<int>(f.chips.size()) + across - 1) / across;
    const float x0 = 24.0f, y0 = 88.0f, gap = 10.0f, head = 30.0f;
    const float w = (W - 2.0f * x0 - gap * (across - 1)) / across, h = std::min(120.0f, (tall - y0 - 12.0f - head * static_cast<float>(families.size())) / static_cast<float>(rows) - gap);
    float y = y0;
    for (const Family& f : families) {
        ui.write(f.name, x0, y + head * 0.5f, 700, 2.5f, f.c, -1, 4.0f);
        ui.line(x0 + 420, y + head * 0.5f, W - x0, y + head * 0.5f, N::tint(f.c, 0.35f), 2.0f);
        y += head;
        for (std::size_t k = 0; k < f.chips.size(); ++k) {
            const T t = f.chips[k];
            const std::size_t i = static_cast<std::size_t>(t);
            const float x = x0 + static_cast<float>(k % across) * (w + gap), cy = y + static_cast<float>(k / across) * (h + gap);
            const bool once = t == T::esq1 && here[i] > 0, can = space && romThere[i] && !once;
            const ImU32 c = can ? chiplook::hue(t) : N::tint(N::dim, 0.5f);
            ImGui::PushID(static_cast<int>(i));
            if (ui.button("add", "", x, cy, w, h, c, false, 3.0f, can))
                if (const int s = add(t); s >= 0) {
                    slot = s, picking = -1;
                    tabs.chosen();
                }
            ImGui::PopID();
            ui.write(chip::typeName(t), x + 16, cy + h * 0.33f, w - 110, 4.0f, can ? N::white : c, -1, can ? 4.0f : 0.0f);
            ui.write(!romThere[i] ? "ITS ROM IS NOT HERE" : once ? "THERE IS ONE ALREADY" : chiplook::what(t), x + 16, cy + h * 0.73f, w - 32, 2.0f, can ? N::mix(c, N::white, 0.3f) : c, -1);
            if (here[i] > 0) ui.write(std::to_string(here[i]) + " HERE", x + w - 100, cy + h * 0.33f, 88, 2.0f, N::green, 1);
        }
        y += static_cast<float>((static_cast<int>(f.chips.size()) + across - 1) / across) * (h + gap);
    }
    ui.scanlines(0, 0, W, tall);
}

void ChipView::drawChip(ImVec2 pos, ImVec2 size)
{
    const chip::Type type = engine.chips().type(slot);
    const ImU32 c = chiplook::hue(type);
    const float tall = W * size.y / size.x;
    ui.fit(pos, size, W, tall);
    ui.fill(0, 0, W, tall, N::night);
    // the line along the top: what it is, its preset, how it is sounding
    const float jump = N::share(static_cast<int>(ImGui::GetTime() * 9.0)) > 0.93f ? 7.0f : 2.0f;
    std::string title = chip::typeName(type);
    if (const std::size_t more = title.find(" ("); more != std::string::npos) title.resize(more);
    ui.torn(title, 16, 31, 420, 6.0f, N::white, jump);
    const std::vector<chip::Preset>& list = chip::presets(type);
    constexpr float y = 7.0f, h = 48.0f;
    if (!list.empty()) {
        const int count = static_cast<int>(list.size()), at = standing(slot, type), last = std::clamp(preset[static_cast<std::size_t>(slot)], 0, count - 1);
        if (ui.button("before", "<", 460, y, 54, h, c, false, 4.0f)) load(slot, type, (last + count - 1) % count);
        if (ui.button("preset", list[static_cast<std::size_t>(at >= 0 ? at : last)].name + std::string(at >= 0 ? "" : " *"), 520, y, 420, h, c, picking == -2, 3.5f)) picking = picking == -2 ? -1 : -2;
        if (ui.button("after", ">", 946, y, 54, h, c, false, 4.0f)) load(slot, type, (last + 1) % count);
    }
    std::string about = chip::typeTitle(type);
    if (const std::size_t semi = about.find(';'); semi != std::string::npos) about.resize(semi);
    for (char& l : about) l = static_cast<char>(std::toupper(static_cast<unsigned char>(l)));
    // the longest without their comma's second half, not in smaller letters
    if (const std::size_t comma = about.rfind(','); comma != std::string::npos && about.size() > 50) about.resize(comma);
    ui.write(about, 1016, 20, 700, 2.0f, N::mix(c, N::white, 0.4f), -1);
    ui.write("MIDI: CHIP, CHANNEL " + std::to_string(slot + 1) + ". IN THE SEQUENCERS: CHIP " + std::to_string(slot + 1), 1016, 43, 700, 2.0f, N::dim, -1);
    const chip::Chip* const machine = engine.chips().chip(slot);
    const int voices = machine ? std::clamp(machine->voices(), 1, 18) : 1, on = engine.chips().sounding(slot);
    const float each = 130.0f / static_cast<float>(std::max(4, voices));
    for (int v = 0; v < voices; ++v) ui.fill(1730 + static_cast<float>(v) * each, 12, each - 2.0f, 18, v < on ? N::green : N::tint(N::green, 0.15f));
    ui.write(std::to_string(on) + " OF " + std::to_string(voices), 1730, 43, 130, 2.0f, on ? N::green : N::dim, -1);
    const auto level = engine.trackLevels(ChannelMixer::chipTrack(slot));
    const float loud = std::clamp(1.0f + std::log10(std::max(1e-4f, std::max(level.peak[0], level.peak[1]))) / 2.5f, 0.0f, 1.0f);
    for (int k = 0; k < 12; ++k) ui.fill(1880 + static_cast<float>(k) * 9.0f, 12, 7, 18, N::tint(k > 9 ? N::red : k > 7 ? N::yellow : N::green, static_cast<float>(k) / 12.0f < loud ? 1.0f : 0.15f));
    ui.write("OUT", 1880, 43, 110, 2.0f, N::dim, -1);
    ui.line(0, 62, W, 62, N::tint(c, 0.6f), 2.0f, 4.0f);

    constexpr float top = 72.0f;
    if (picking == -2) drawPresets(top, tall);
    else if (picking >= 0) drawNames(top, tall);
    else {
        chip::Chip::PanelText text;
        switch (type) {
        case chip::Type::opl3: case chip::Type::opll: case chip::Type::opm: case chip::Type::opn2: case chip::Type::opz: case chip::Type::opq: drawFm(top, tall); break;
        case chip::Type::sid6581: case chip::Type::sid8580: drawSid(top, tall); break;
        case chip::Type::cz: drawCz(top, tall); break;
        case chip::Type::sp0256: case chip::Type::votrax: case chip::Type::tms5220: drawSpeech(top, tall); break;
        case chip::Type::esq1:
            if (chip::Chip* m = engine.chips().chip(slot); m && m->panelText(text)) {
                const ImVec2 a = ui.at(8, top), b = ui.at(W - 8, tall - 6);
                drawEsq(*m, text, ImVec4(a.x, a.y, b.x, b.y));
                break;
            }
            [[fallthrough]];
        default: drawPlain(top, tall); break;
        }
    }
    ui.scanlines(0, 0, W, tall, 0.08f);
}

void ChipView::drawPresets(float top, float tall)
{
    const chip::Type type = engine.chips().type(slot);
    const std::vector<chip::Preset>& list = chip::presets(type);
    const int count = static_cast<int>(list.size()), across = 4, rows = std::max(4, (count + across - 1) / across), at = standing(slot, type);
    const float gap = 8.0f, w = (W - 24.0f - gap * 3.0f) / 4.0f, h = std::min(84.0f, (tall - top - 8.0f) / static_cast<float>(rows) - gap);
    for (int p = 0; p < count; ++p) {
        ImGui::PushID(p);
        std::string word = list[static_cast<std::size_t>(p)].name;
        for (char& l : word) l = static_cast<char>(std::toupper(static_cast<unsigned char>(l)));
        if (ui.button("p", word, 12 + static_cast<float>(p % across) * (w + gap), top + static_cast<float>(p / across) * (h + gap), w, h, chiplook::hue(type), p == at, 4.0f)) load(slot, type, p);
        ImGui::PopID();
    }
}

View::LiveTarget ChipView::liveTarget() const
{
    const int now = current();
    if (now < 0) return {};
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    t.target = Seq1601::chip1 + now;
    return t;
}
