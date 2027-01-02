#include "X0xView.hpp"

#include "MIXER/ChannelMixer.hpp"

#include "ParamLocks.hpp"
#include "CORE/Parameters.hpp"
#include "StepGrid.hpp"
#include "UI/Theme.hpp"
#include "TrackParams.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

/// @file X0xView.cpp
/// @brief The DRUMS screen's tabs and kits: see X0xView.hpp.

using namespace trackparams;

namespace {

constexpr double noticeSeconds = 4.0;

/// @brief The veil over the view and a centred panel of @p panel size; a tap outside it sets
///        @p outside. @return the panel's top left.
ImVec2 overlayPanel(const char* id, ImVec2 pos, ImVec2 size, ImVec2 panel, bool& outside)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 veil = (Theme::background() & ~IM_COL32_A_MASK) | (static_cast<ImU32>(210) << IM_COL32_A_SHIFT);
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), veil);
    const ImVec2 p0(pos.x + (size.x - panel.x) * 0.5f, pos.y + (size.y - panel.y) * 0.5f);
    const ImVec2 p1(p0.x + panel.x, p0.y + panel.y);
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();
    outside = false;
    if (ImGui::InvisibleButton(id, size) && widgets::isTap()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        outside = m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y;
    }
    drawList->AddRectFilled(p0, p1, Theme::background(), Theme::px(9.0f));
    drawList->AddRect(p0, p1, Theme::ink(Theme::outlineAlpha), Theme::px(9.0f), Theme::px(2.0f));
    return p0;
}

std::string upper(std::string text)
{
    for (char& c : text)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}

std::string lower(std::string text)
{
    for (char& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

}  // namespace

X0xView::X0xView(Sequencer& sequencer, Parameters& params, SamplePacks& packs, DrumTabs& tabs)
    : SequencerView(sequencer, params)
    , sampler(sequencer, params, packs)
    , drums(sequencer, params)
    , midi(sequencer, params)
    , machine(sequencer, params)
    , packs(packs)
    , tabs(tabs)
{
}

SequencerView& X0xView::kindView(int index) const
{
    switch (Sequencer::kindOf(index)) {
    case Sequencer::Kind::drumSynth: return drums;
    case Sequencer::Kind::midi: return midi;
    case Sequencer::Kind::machine: return machine;
    default: return sampler;
    }
}

void X0xView::drawProperties(int index, ImVec2 pos, ImVec2 size)
{
    SequencerView& view = kindView(index);
    view.drawProperties(index, pos, size);
    // a picker its panel opened is shown by this screen, over the whole view, and answered by it
    if (view.pickerOpen) {
        view.pickerOpen = false;
        pickerOpen = true;
        pickerHost = &view;
        groovePicker = view.groovePicker;
        view.groovePicker = false;
        lockPicker = -2;
        pickerGroup = -1;
    }
}

// ---- which tracks the tab shows ---------------------------------------------------------------

std::vector<int> X0xView::listedTracks() const
{
    if (tabs.current >= 0 && tabs.current < static_cast<int>(tabs.tabs.size()))
        return tabs.tabs[static_cast<std::size_t>(tabs.current)].tracks;
    std::vector<int> main;   // MAIN: what no tab holds
    for (int t : sequencer.order())
        if (tabs.tabOf(t) < 0)
            main.push_back(t);
    return main;
}

bool X0xView::roomToAdd() const
{
    if (const int m = currentMachine(); m >= 0)   // a sound taken off its tab can come back
        return static_cast<int>(tabs.tabs[static_cast<std::size_t>(tabs.current)].tracks.size()) < drm::list[m].soundCount;
    return tabs.current < 0 ? SequencerView::roomToAdd() : freeSamplers() > 0;
}

int X0xView::currentMachine() const
{
    return tabs.current >= 0 && tabs.current < static_cast<int>(tabs.tabs.size()) ? drm::ofTab(tabs.tabs[static_cast<std::size_t>(tabs.current)].machine) : -1;
}

int X0xView::freeSamplers() const
{
    return Sequencer::samplerCapacity - static_cast<int>(sequencer.lane(Sequencer::Kind::sampler).size());
}

void X0xView::addTrackTapped()
{
    if (tabs.current < 0 || tabs.current >= static_cast<int>(tabs.tabs.size())) {
        SequencerView::addTrackTapped();   // MAIN: any kind, asked
        return;
    }
    DrumTab& tab = tabs.tabs[static_cast<std::size_t>(tabs.current)];
    if (const int m = currentMachine(); m >= 0) {   // the first of its sounds that is not there
        for (int i = 0; i < drm::list[m].soundCount; ++i)
            if (const int t = Sequencer::trackOf(Sequencer::Kind::machine, m * drm::tracksEach + i); sequencer.useTrack(t)) {
                tab.tracks.push_back(t);
                std::sort(tab.tracks.begin(), tab.tracks.end());
                return;
            }
        return;
    }
    if (packs.empty())
        return;
    // a kit's next sound not on the tab yet; on a custom tab, the sound after its last track's
    int machine = tab.machine.empty() ? -1 : packs.findMachine(tab.machine);
    int sound = 0;
    if (machine >= 0) {
        for (int s = 0; s < packs.soundCount(machine); ++s) {
            const bool used = std::any_of(tab.tracks.begin(), tab.tracks.end(), [&](int t) {
                return params.at(trackParamIndex(t, pMachine)).intValue() == machine && params.at(trackParamIndex(t, pSound)).intValue() == s;
            });
            if (!used) {
                sound = s;
                break;
            }
        }
    } else if (!tab.tracks.empty()) {
        const int last = tab.tracks.back();
        machine = packs.clampMachine(params.at(trackParamIndex(last, pMachine)).intValue());
        sound = (params.at(trackParamIndex(last, pSound)).intValue() + 1) % std::max(1, packs.soundCount(machine));
    } else {
        machine = 0;
    }
    const int track = sequencer.addTrack(Sequencer::Kind::sampler);
    if (track < 0)
        return;
    setTrackSound(track, machine, sound);
    tab.tracks.push_back(track);
}

void X0xView::setTrackSound(int track, int machine, int sound)
{
    const int m = packs.clampMachine(machine);
    if (m < 0)
        return;
    Parameter& machineParam = params.at(trackParamIndex(track, pMachine));
    Parameter& soundParam = params.at(trackParamIndex(track, pSound));
    machineParam.set(static_cast<float>(m));
    // the sound counts against the new machine, before it is set
    soundParam.setRange(0.0f, static_cast<float>(std::max(0, packs.soundCount(m) - 1)));
    const int s = packs.clampSound(m, sound);
    soundParam.set(static_cast<float>(s));
    if (s >= 0)
        params.at(trackParamIndex(track, pMidiNote)).set(static_cast<float>(packs.machines()[static_cast<std::size_t>(m)].sounds[static_cast<std::size_t>(s)].note));
}

// ---- the tabs ----------------------------------------------------------------------------------

int X0xView::addKitTab(int machine)
{
    const int m = packs.clampMachine(machine);
    if (m < 0)
        return 0;
    const Machine& kit = packs.machines()[static_cast<std::size_t>(m)];
    DrumTab tab;
    tab.machine = kit.name;
    tab.name = kit.displayName;
    for (int n = 2; std::any_of(tabs.tabs.begin(), tabs.tabs.end(), [&](const DrumTab& t) { return t.name == tab.name; }); ++n)
        tab.name = kit.displayName + " " + std::to_string(n);
    const std::vector<int> sounds = packs.tabSounds(m);
    for (const int s : sounds) {
        const int track = sequencer.addTrack(Sequencer::Kind::sampler);
        if (track < 0)
            break;   // no sampler track left
        setTrackSound(track, m, s);
        tab.tracks.push_back(track);
    }
    const int laid = static_cast<int>(tab.tracks.size());
    if (laid == static_cast<int>(sounds.size()) && laid < static_cast<int>(kit.sounds.size()))
        notify(std::to_string(laid) + " OF ITS " + std::to_string(kit.sounds.size()) + " SOUNDS LAID OUT: THE OTHERS ARE IN EACH TRACK'S PICKER");
    else if (laid < static_cast<int>(kit.sounds.size()))
        notify(std::to_string(laid) + " OF " + std::to_string(kit.sounds.size()) + " SOUNDS: NO MORE SAMPLER TRACKS FREE");
    groupKit(tab.tracks, tab.name);   // a sampler track's number is its mixer track's
    tabs.tabs.push_back(std::move(tab));
    tabs.current = static_cast<int>(tabs.tabs.size()) - 1;
    setExpanded(-1, false);
    return laid;
}

void X0xView::addMachineTab(int which)
{
    if (which < 0 || which >= drm::machines)
        return;
    for (std::size_t t = 0; t < tabs.tabs.size(); ++t)
        if (drm::ofTab(tabs.tabs[t].machine) == which) {   // one there is
            tabs.current = static_cast<int>(t);
            setExpanded(-1, false);
            return;
        }
    DrumTab tab;
    tab.machine = drm::tabMachine(which);
    tab.name = drm::list[which].name;
    for (int i = 0; i < drm::list[which].soundCount; ++i) {
        const int track = Sequencer::trackOf(Sequencer::Kind::machine, which * drm::tracksEach + i);
        sequencer.useTrack(track);
        tab.tracks.push_back(track);
    }
    std::vector<int> outs;
    for (int o = 0; o < drm::outsOf(which); ++o) outs.push_back(ChannelMixer::machineTrack(which, o));
    groupKit(outs, tab.name);
    tabs.tabs.push_back(std::move(tab));
    tabs.current = static_cast<int>(tabs.tabs.size()) - 1;
    setExpanded(-1, false);
}

void X0xView::groupKit(const std::vector<int>& tracks, const std::string& name)
{
    if (tracks.empty())
        return;
    const auto groupParam = [&](int track) { return params.find(mixerTrackOwner(track) + ".group"); };
    for (int g = 0; g < ChannelMixer::groupTracks; ++g) {
        bool used = false;
        for (int t = 0; t < ChannelMixer::trackCount && !used; ++t)
            if (const Parameter* q = groupParam(t)) used = q->intValue() == g + 1;
        if (used)
            continue;
        for (int t : tracks)
            if (Parameter* q = groupParam(t)) q->set(static_cast<float>(g + 1));
        if (Parameter* f = params.find(mixerTrackOwner(ChannelMixer::groupTrack(g)) + ".fold")) f->set(1.0f);
        if (groupNames) groupNames[g] = name;
        return;
    }
}

void X0xView::addEmptyTab()
{
    DrumTab tab;
    tab.name = tabs.customName();
    tabs.tabs.push_back(std::move(tab));
    tabs.current = static_cast<int>(tabs.tabs.size()) - 1;
    setExpanded(-1, false);
}

void X0xView::removeTab(int tab)
{
    if (tab < 0 || tab >= static_cast<int>(tabs.tabs.size()))
        return;
    const std::vector<int> tracks = tabs.tabs[static_cast<std::size_t>(tab)].tracks;
    for (int t : tracks) {
        sequencer.removeTrack(t);
        if (Sequencer::kindOf(t) == Sequencer::Kind::machine) continue;   // its strips go with the machine (App::updateLayout)
        // out of its group too, so the next sound on that track does not land in it
        if (Parameter* g = params.find(mixerTrackOwner(t) + ".group")) g->set(0.0f);
    }
    tabs.tabs.erase(tabs.tabs.begin() + tab);
    tabs.current = -1;
    setExpanded(-1, false);
}

void X0xView::script(const std::string& steps)
{
    std::size_t from = 0;
    while (from <= steps.size()) {
        const std::size_t comma = std::min(steps.find(',', from), steps.size());
        const std::string step = steps.substr(from, comma - from);
        from = comma + 1;
        if (step.empty())
            continue;
        if (step == "empty")
            addEmptyTab();
        else if (step[0] == '+') {   // "+", or "+KORG" at a category
            addTabAsk = true;
            addTabCategory = step.substr(1);
        } else if (step == "save") {
            saveAsk = true;
            saveName = tabs.current >= 0 ? lower(tabs.tabs[static_cast<std::size_t>(tabs.current)].name) : "";
        } else if (step == "remove")
            removeTabAsk = tabs.current;
        else if ((step == "machines" || step == "sounds") && !listedTracks().empty()) {   // the first track's picker
            setExpanded(listedTracks().front(), true, false);
            sampler.setPickerSound(step == "sounds");
            pickerHost = &sampler;
            pickerOpen = true;
        } else if (std::isdigit(static_cast<unsigned char>(step[0])))
            tabs.current = std::min(std::atoi(step.c_str()), static_cast<int>(tabs.tabs.size())) - 1;
        else if (drm::ofTab(step) >= 0)
            addMachineTab(drm::ofTab(step));
        else if (step == "edit" && !listedTracks().empty())   // the first track's own page
            setExpanded(listedTracks().front(), true, false);
        else if (step.rfind("lock", 0) == 0)   // once its cell is there: what can be locked comes with it
            waitingLocks.push_back(step.size() > 4 ? std::atoi(step.c_str() + 4) : -1);
        else if (step == "panel")
            panelShown = !panelShown;
        else if (packs.findMachine(step) >= 0)
            addKitTab(packs.findMachine(step));
    }
}

void X0xView::notify(const std::string& text)
{
    notice = text;
    noticeUntil = ImGui::GetTime() + noticeSeconds;
}

// ---- drawing -------------------------------------------------------------------------------------

void X0xView::draw(ImVec2 pos, ImVec2 size)
{
    tabs.prune(sequencer);
    if (!waitingLocks.empty() && locks && !listedTracks().empty()) {
        const int track = listedTracks().front();
        const std::vector<plock::Choice> all = locks->choices(track);
        if (all.size() > 1) {
            for (const int c : std::exchange(waitingLocks, {})) {
                if (c < 0) openLockPicker(track, -1);
                if (c < 0 || c >= static_cast<int>(all.size())) continue;
                plock::Lane lane;
                lane.param = all[static_cast<std::size_t>(c)].id;
                for (int s = c % 3; s < 16; s += 3) {
                    lane.turn(s, true);
                    lane.setValue(s, static_cast<float>(s) / 15.0f);
                    lane.step[static_cast<std::size_t>(s)].ratchet = s % 4 == 0 ? 4 : 1;
                }
                sequencer.tracks()[static_cast<std::size_t>(track)].locks().push_back(std::move(lane));
            }
        }
    }
    if (ownsTrack(editingTrack)) {   // a track's own page: the whole view, no tabs
        SequencerView::draw(pos, size);
    } else {
        const float barH = Theme::px(50.0f);
        drawTabBar(pos, ImVec2(size.x, barH));
        ImVec2 at(pos.x, pos.y + barH), room(size.x, size.y - barH);
        if (const int m = currentMachine(); m >= 0 && machinePanel) {   // its panel over its tracks, or in their place where there is no room for both
            const bool both = room.y >= Theme::px(700.0f);
            const float pad = Theme::px(4.0f), h = both ? std::min(room.y * 0.34f, room.x * 0.22f) : room.y;
            if (both || panelShown) {
                ImGui::PushID("machine");
                machinePanel(drm::list[m].id, ImVec2(at.x + pad, at.y + pad), ImVec2(room.x - 2.0f * pad, h - 2.0f * pad));
                ImGui::PopID();
                at.y += h;
                room.y -= h;
            }
        }
        if (room.y > Theme::px(60.0f)) SequencerView::draw(at, room);
    }
    if (addTabAsk)
        drawAddTab(pos, size);
    if (removeTabAsk >= 0)
        drawRemoveTab(pos, size);
    if (saveAsk)
        drawSave(pos, size);
    drawNotice(pos, size);
}

void X0xView::drawTabBar(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(6.0f);
    const float margin = StepGrid::margin();
    const float y = pos.y + Theme::px(4.0f);
    const float h = size.y - Theme::px(8.0f);
    const float right = pos.x + size.x - margin;
    const bool onTab = tabs.current >= 0;
    const float actionW = Theme::px(150.0f);
    const float actions = onTab ? 2.0f * (actionW + gap) : 0.0f;
    const float addW = Theme::px(104.0f);
    const int count = static_cast<int>(tabs.tabs.size()) + 1;
    const float room = right - actions - addW - gap - (pos.x + margin);
    const float tabW = std::clamp(room / static_cast<float>(count) - gap, Theme::px(110.0f), Theme::px(176.0f));
    const float strip = std::min(room, static_cast<float>(count) * (tabW + gap));

    // MAIN and the tabs: dragged sideways when there are more than fit
    ImGui::SetCursorScreenPos(ImVec2(pos.x + margin, y));
    ImGui::BeginChild("tabstrip", ImVec2(strip, h), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float x = origin.x;
    ImGui::SetCursorScreenPos(ImVec2(x, origin.y));
    if (widgets::button("tabmain", "MAIN", ImVec2(tabW, h), !onTab)) {
        tabs.current = -1;
        setExpanded(-1, false);
    }
    x += tabW + gap;
    for (int t = 0; t < static_cast<int>(tabs.tabs.size()); ++t) {
        ImGui::PushID(t);
        ImGui::SetCursorScreenPos(ImVec2(x, origin.y));
        if (widgets::button("tab", tabs.tabs[static_cast<std::size_t>(t)].name.c_str(), ImVec2(tabW, h), tabs.current == t)) {
            tabs.current = t;
            setExpanded(-1, false);
        }
        ImGui::PopID();
        x += tabW + gap;
    }
    ImGui::SetCursorScreenPos(ImVec2(x - gap, origin.y));
    ImGui::Dummy(ImVec2(1.0f, h));
    if (stripShows != tabs.current) {   // a tab newly shown is scrolled into the strip
        stripShows = tabs.current;
        const float left = static_cast<float>(tabs.current + 1) * (tabW + gap);
        if (left < ImGui::GetScrollX())
            ImGui::SetScrollX(left);
        else if (left + tabW > ImGui::GetScrollX() + strip)
            ImGui::SetScrollX(left + tabW - strip);
    }
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
        ImGui::SetScrollX(ImGui::GetScrollX() - ImGui::GetIO().MouseDelta.x);
    ImGui::EndChild();
    x = pos.x + margin + strip;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::button("tabadd", "+ TAB", ImVec2(addW, h)))
        addTabAsk = true;
    if (onTab) {
        ImGui::SetCursorScreenPos(ImVec2(right - 2.0f * actionW - gap, y));
        const bool empty = tabs.tabs[static_cast<std::size_t>(tabs.current)].tracks.empty();
        if (currentMachine() >= 0) {
            if (widgets::button("tabpanel", "PANEL", ImVec2(actionW, h), panelShown)) panelShown = !panelShown;
        } else if (widgets::button("tabsave", "SAVE AS PACK", ImVec2(actionW, h), false, empty)) {
            saveAsk = true;
            saveError.clear();
            saveName = lower(tabs.tabs[static_cast<std::size_t>(tabs.current)].name);
        }
        ImGui::SetCursorScreenPos(ImVec2(right - actionW, y));
        if (widgets::button("tabremove", "REMOVE TAB", ImVec2(actionW, h)))
            removeTabAsk = tabs.current;
    }
}

void X0xView::drawAddTab(ImVec2 pos, ImVec2 size)
{
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("addtab", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    const float pad = Theme::px(14.0f);
    const ImVec2 panel(std::min(size.x - 2.0f * pad, Theme::px(980.0f)), std::min(size.y - 2.0f * pad, Theme::px(780.0f)));
    bool outside = false;
    const ImVec2 p0 = overlayPanel("addtaboutside", pos, size, panel, outside);
    if (outside)
        addTabAsk = false;
    const ImVec2 p1(p0.x + panel.x, p0.y + panel.y);
    widgets::textCentered(ImVec2(p0.x, p0.y + pad), ImVec2(p1.x, p0.y + pad + Theme::px(24.0f)), "ADD A DRUM TAB", Theme::px(18.0f),
                          Theme::ink(Theme::textAlpha));
    const int free = freeSamplers();
    const std::string hint = std::to_string(free) + " SAMPLER TRACKS FREE  -  A KIT PUTS ITS SOUNDS ON TRACKS OF THEIR OWN";
    widgets::textCentered(ImVec2(p0.x, p0.y + pad + Theme::px(26.0f)), ImVec2(p1.x, p0.y + pad + Theme::px(44.0f)), hint.c_str(),
                          Theme::px(11.0f), Theme::ink(Theme::labelAlpha));

    // the categories down the left; EMPTY, the machines that are cells and the first category's packs, or
    // the packs of another, three to a row. Both scrolled by dragging when they do not fit.
    const float buttonH = Theme::px(56.0f);
    const float bottomH = Theme::px(48.0f);
    const float gap = Theme::px(8.0f);
    const float headH = Theme::px(22.0f);
    const float sideW = Theme::px(196.0f);
    const float top = p0.y + pad + Theme::px(54.0f);
    const float listH = p1.y - pad - bottomH - pad - top;
    const auto dragged = [] {
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
            ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
    };
    const std::vector<std::string> categories = packs.categories();
    if (std::find(categories.begin(), categories.end(), addTabCategory) == categories.end())
        addTabCategory = categories.empty() ? std::string() : categories.front();
    const bool first = categories.empty() || addTabCategory == categories.front();
    ImGui::SetCursorScreenPos(ImVec2(p0.x + pad, top));
    ImGui::BeginChild("addtabcategories", ImVec2(sideW, listH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    for (std::size_t c = 0; c < categories.size(); ++c) {
        ImGui::PushID(static_cast<int>(c));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, gap));
        const std::string name = categories[c];
        if (widgets::button("category", name.c_str(), ImVec2(sideW, Theme::px(44.0f)), name == addTabCategory)) {
            addTabCategory = name;
            addTabToTop = true;
        }
        ImGui::PopStyleVar();
        ImGui::PopID();
    }
    dragged();
    ImGui::EndChild();

    const ImVec2 listSize(panel.x - 3.0f * pad - sideW, listH);
    ImGui::SetCursorScreenPos(ImVec2(p0.x + 2.0f * pad + sideW, top));
    ImGui::BeginChild("addtablist", listSize, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    if (addTabToTop) ImGui::SetScrollY(0.0f);
    addTabToTop = false;
    const int columns = 3;
    const float buttonW = (listSize.x - static_cast<float>(columns - 1) * gap) / static_cast<float>(columns);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float y = origin.y;
    int column = 0;
    const auto place = [&](int id, const char* label, bool lit, bool off) {   // the next button
        if (column == columns) {
            column = 0;
            y += buttonH + gap;
        }
        ImGui::SetCursorScreenPos(ImVec2(origin.x + static_cast<float>(column++) * (buttonW + gap), y));
        ImGui::PushID(id);
        const bool tapped = widgets::button("kit", label, ImVec2(buttonW, buttonH), lit, off);
        ImGui::PopID();
        return tapped;
    };
    const auto heading = [&](const char* text) {
        if (column > 0) y += buttonH + gap;
        column = 0;
        widgets::textLeft(ImVec2(origin.x, y), ImVec2(origin.x + listSize.x, y + headH), text, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
        y += headH + Theme::px(4.0f);
    };
    if (first) {
        if (place(0, "EMPTY  (CUSTOM)", false, false)) {
            addTabAsk = false;
            addEmptyTab();
        }
        if (drm::machines > 0) heading("THE UNIT ITSELF, ITS OUTPUTS ON THE MIXER");
        for (int m = 0; m < drm::machines && addTabAsk; ++m) {   // the machines that are cells, once each
            const bool there = std::any_of(tabs.tabs.begin(), tabs.tabs.end(), [&](const DrumTab& t) { return drm::ofTab(t.machine) == m; });
            const std::string label = std::string(drm::list[m].name) + (there ? "  -  HERE" : "  -  " + std::to_string(drm::list[m].soundCount));
            if (place(-1 - m, label.c_str(), false, there)) {
                addTabAsk = false;
                addMachineTab(m);
            }
        }
    }
    if (!categories.empty()) heading(addTabCategory.c_str());
    for (std::size_t i = 0; i < packs.machines().size() && addTabAsk; ++i) {   // one tapped ends it
        const Machine& m = packs.machines()[i];
        if (m.category != addTabCategory) continue;
        const std::string label = m.displayName + "  -  " + std::to_string(m.sounds.size());
        if (place(static_cast<int>(i) + 1, label.c_str(), false, free == 0)) {
            addTabAsk = false;
            addKitTab(static_cast<int>(i));
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, y + buttonH + gap));
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
    dragged();
    ImGui::EndChild();

    ImGui::SetCursorScreenPos(ImVec2(p1.x - pad - Theme::px(160.0f), p1.y - pad - bottomH));
    if (widgets::button("addtabcancel", "CANCEL", ImVec2(Theme::px(160.0f), bottomH)))
        addTabAsk = false;
    ImGui::EndChild();
}

void X0xView::drawRemoveTab(ImVec2 pos, ImVec2 size)
{
    if (removeTabAsk >= static_cast<int>(tabs.tabs.size())) {
        removeTabAsk = -1;
        return;
    }
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("removetab", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    const ImVec2 panel(Theme::px(460.0f), Theme::px(150.0f));
    bool outside = false;
    const ImVec2 p0 = overlayPanel("removetaboutside", pos, size, panel, outside);
    if (outside)
        removeTabAsk = -1;
    const ImVec2 p1(p0.x + panel.x, p0.y + panel.y);
    const float pad = Theme::px(14.0f);
    const DrumTab& tab = tabs.tabs[static_cast<std::size_t>(std::max(0, removeTabAsk))];
    const std::string question = "REMOVE THE TAB " + tab.name + "?";
    const std::string detail = "ITS " + std::to_string(tab.tracks.size()) + " TRACKS GO, WITH THEIR STEPS, SOUNDS AND MIXER SETTINGS";
    widgets::textCentered(ImVec2(p0.x, p0.y + pad), ImVec2(p1.x, p0.y + pad + Theme::px(24.0f)), question.c_str(), Theme::px(18.0f),
                          Theme::ink(Theme::textAlpha));
    widgets::textCentered(ImVec2(p0.x, p0.y + pad + Theme::px(26.0f)), ImVec2(p1.x, p0.y + pad + Theme::px(44.0f)), detail.c_str(),
                          Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    const float buttonH = Theme::px(44.0f);
    const float buttonW = (panel.x - 3.0f * pad) * 0.5f;
    const float by = p1.y - pad - buttonH;
    ImGui::SetCursorScreenPos(ImVec2(p0.x + pad, by));
    if (widgets::button("removetabkeep", "KEEP", ImVec2(buttonW, buttonH)))
        removeTabAsk = -1;
    ImGui::SetCursorScreenPos(ImVec2(p0.x + 2.0f * pad + buttonW, by));
    if (widgets::button("removetabyes", "REMOVE", ImVec2(buttonW, buttonH), true) && removeTabAsk >= 0) {
        const int tab = removeTabAsk;
        removeTabAsk = -1;
        removeTab(tab);
    }
    ImGui::EndChild();
}

void X0xView::drawSave(ImVec2 pos, ImVec2 size)
{
    if (tabs.current < 0 || tabs.current >= static_cast<int>(tabs.tabs.size())) {
        saveAsk = false;
        return;
    }
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("savepack", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    const float pad = Theme::px(14.0f);
    const ImVec2 panel(std::min(size.x - 2.0f * pad, Theme::px(1000.0f)), std::min(size.y - 2.0f * pad, Theme::px(560.0f)));
    bool outside = false;
    const ImVec2 p0 = overlayPanel("saveoutside", pos, size, panel, outside);
    if (outside)
        saveAsk = false;
    const ImVec2 p1(p0.x + panel.x, p0.y + panel.y);
    DrumTab& tab = tabs.tabs[static_cast<std::size_t>(tabs.current)];
    const std::string title = "SAVE THE " + std::to_string(tab.tracks.size()) + " SOUNDS OF " + tab.name + " AS A DRUM PACK";
    widgets::textCentered(ImVec2(p0.x, p0.y + pad), ImVec2(p1.x, p0.y + pad + Theme::px(24.0f)), title.c_str(), Theme::px(18.0f),
                          Theme::ink(Theme::textAlpha));
    const char* detail = saveError.empty() ? "IT IS LISTED WITH THE OTHER PACKS FROM THEN ON: FOR + TAB, AND ANY TRACK'S MACHINE" : saveError.c_str();
    widgets::textCentered(ImVec2(p0.x, p0.y + pad + Theme::px(26.0f)), ImVec2(p1.x, p0.y + pad + Theme::px(44.0f)), detail,
                          Theme::px(11.0f), saveError.empty() ? Theme::ink(Theme::labelAlpha) : Theme::accent(1.0f));
    const float buttonH = Theme::px(48.0f);
    const ImVec2 keysPos(p0.x + pad, p0.y + pad + Theme::px(52.0f));
    const ImVec2 keysSize(panel.x - 2.0f * pad, p1.y - pad - buttonH - pad - keysPos.y);
    const int done = widgets::textKeyboard(keysPos, keysSize, saveName);   // ENTER, ESC

    const float buttonW = Theme::px(180.0f);
    ImGui::SetCursorScreenPos(ImVec2(p1.x - pad - 2.0f * buttonW - pad, p1.y - pad - buttonH));
    if (widgets::button("savecancel", "CANCEL", ImVec2(buttonW, buttonH)) || done < 0)
        saveAsk = false;
    ImGui::SetCursorScreenPos(ImVec2(p1.x - pad - buttonW, p1.y - pad - buttonH));
    if (widgets::button("saveyes", "SAVE", ImVec2(buttonW, buttonH), true) || done > 0) {
        std::string name = saveName;
        while (!name.empty() && name.back() == ' ')
            name.pop_back();
        std::vector<SoundPick> picks;
        for (int t : tab.tracks)
            picks.push_back({params.at(trackParamIndex(t, pMachine)).intValue(), params.at(trackParamIndex(t, pSound)).intValue()});
        if (name.empty()) {
            saveError = "TYPE A NAME FOR THE PACK";
        } else if (!savePack) {
            saveError = "SAVING PACKS IS NOT AVAILABLE HERE";
        } else if (const std::string error = savePack(name, picks); !error.empty()) {
            saveError = error;
        } else {
            tab.name = upper(name);
            saveAsk = false;
            notify("SAVED AS THE PACK " + upper(name));
        }
    }
    ImGui::EndChild();
}

void X0xView::drawNotice(ImVec2 pos, ImVec2 size)
{
    if (notice.empty() || ImGui::GetTime() > noticeUntil)
        return;
    const float h = Theme::px(40.0f);
    const float w = std::min(size.x - Theme::px(40.0f), Theme::px(720.0f));
    const ImVec2 p0(pos.x + (size.x - w) * 0.5f, pos.y + size.y - h - Theme::px(16.0f));
    const ImVec2 p1(p0.x + w, p0.y + h);
    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    drawList->AddRectFilled(p0, p1, Theme::ink(0.9f), Theme::px(9.0f));
    // on the same list as its box: a widget's text goes on the window's, under it
    ImFont* font = ImGui::GetFont();
    float px = Theme::px(14.0f);
    float textW = font->CalcTextSizeA(px, 1e9f, 0.0f, notice.c_str()).x;
    if (const float room = w - Theme::px(24.0f); textW > room) {
        px *= room / textW;
        textW = room;
    }
    drawList->AddText(font, px, ImVec2((p0.x + p1.x - textW) * 0.5f, (p0.y + p1.y - px) * 0.5f), Theme::background(), notice.c_str());
}
