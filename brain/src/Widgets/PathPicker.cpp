#include "Widgets/PathPicker.hpp"

#include "Theme.hpp"
#include "Widgets/Button.hpp"
#include "Widgets/Choice.hpp"
#include "Widgets/Common.hpp"
#include "Widgets/Overlay.hpp"
#include "Widgets/Text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

/// @file PathPicker.cpp
/// @brief See PathPicker.hpp.

namespace widgets {

namespace {

struct Node {
    std::string name;
    std::string key;           ///< what a leaf stands for
    bool leaf = false;
    std::vector<Node> below;
};

struct Paths {
    bool open = false;
    ImGuiContext* context = nullptr;   ///< the screen it was opened on
    std::string title, current;
    PathEntries entries;
    Node root;
    std::vector<std::string> at;       ///< the folders opened
    std::function<void(const std::string&)> picked;
    PathMeter meter;
    std::string query;
    bool searching = false;
    bool settle = false;               ///< just opened: what is chosen brought into sight
    ImGuiID owner = 0, pickedBy = 0;   ///< for @ref pathChoice
    std::string pickedKey;
};
Paths paths;

Node* folder(Node& in, const std::string& name)
{
    const auto it = std::find_if(in.below.begin(), in.below.end(), [&](const Node& n) { return !n.leaf && n.name == name; });
    return it == in.below.end() ? nullptr : &*it;
}

std::string joined(const std::vector<std::string>& path)
{
    std::string out;
    for (const std::string& p : path) out += (out.empty() ? "" : " > ") + p;
    return out;
}

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// @brief Every word of the query somewhere in the path: "trk 3 pan".
bool matches(const std::string& path, const std::string& query)
{
    const std::string in = lower(path);
    for (std::size_t at = 0; at < query.size();) {
        const std::size_t end = std::min(query.find(' ', at), query.size());
        if (end > at && in.find(query.substr(at, end - at)) == std::string::npos) return false;
        at = end + 1;
    }
    return true;
}

/// @brief Go into @p path, and on through folders that hold nothing but one other.
void enter(std::vector<std::string> path)
{
    paths.at.clear();
    Node* n = &paths.root;
    for (const std::string& name : path) {
        Node* next = folder(*n, name);
        if (!next) return;
        paths.at.push_back(name);
        n = next;
    }
    while (!paths.at.empty() && n->below.size() == 1 && !n->below.front().leaf) {
        n = &n->below.front();
        paths.at.push_back(n->name);
    }
}

void pick(const std::string& key)
{
    paths.open = false;
    if (const auto to = paths.picked) to(key);
}

/// @brief A finger's drag scrolls the column.
void dragScroll()
{
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
}

void entryButton(const std::string& name, const std::string& key, ImVec2 size)
{
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool chosen = key == paths.current;
    if (button("leaf", name.c_str(), size, chosen)) pick(key);
    if (chosen && paths.settle) ImGui::SetScrollFromPosY(a.y - ImGui::GetWindowPos().y, 0.5f);
    if (paths.meter && !key.empty()) {
        const float v = std::clamp(paths.meter(key), 0.0f, 1.0f), inset = Theme::px(8.0f), y1 = a.y + size.y - Theme::px(4.0f);
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(ImVec2(a.x + inset, y1 - Theme::px(3.0f)), ImVec2(a.x + size.x - inset, y1), Theme::ink(Theme::idleAlpha));
        d->AddRectFilled(ImVec2(a.x + inset, y1 - Theme::px(3.0f)), ImVec2(a.x + inset + (size.x - 2.0f * inset) * v, y1), Theme::ink(Theme::enabledAlpha));
    }
}

/// @brief One level: its folders, each opening the next column, and its values, in as many columns as fit.
void column(int level, const Node& node, ImVec2 pos, ImVec2 size, bool last)
{
    ImGui::PushID(level);
    // folder by folder a column of its own keeps its scroll
    const std::vector<std::string> here(paths.at.begin(), paths.at.begin() + level);
    ImGui::PushID(joined(here).c_str());
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("column", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float gap = Theme::px(6.0f), rowH = Theme::px(44.0f), room = size.x - ImGui::GetStyle().ScrollbarSize - gap;
    const std::string* opened = static_cast<int>(paths.at.size()) > level ? &paths.at[static_cast<std::size_t>(level)] : nullptr;
    // folders stand one under the other, where they stay when one of them opens; values fill the room
    const auto leaves = std::count_if(node.below.begin(), node.below.end(), [](const Node& b) { return b.leaf; });
    const bool grid = last && (leaves == static_cast<std::ptrdiff_t>(node.below.size()) || leaves > 12);
    const int across = grid ? std::max(1, static_cast<int>((room + gap) / Theme::px(220.0f))) : 1;
    const float w = std::min(grid ? room : Theme::px(250.0f) - ImGui::GetStyle().ScrollbarSize - gap, (room - gap * static_cast<float>(across - 1)) / static_cast<float>(across));
    std::string go;
    int n = 0;
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (std::size_t i = 0; i < node.below.size(); ++i) {
        const Node& b = node.below[i];
        const ImVec2 at(origin.x + static_cast<float>(n % across) * (w + gap), origin.y + static_cast<float>(n / across) * (rowH + gap));
        ++n;
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(static_cast<int>(i));
        if (b.leaf) {
            entryButton(b.name, b.key, ImVec2(w, rowH));
        } else {
            const bool on = opened && *opened == b.name;
            if (button("folder", b.name.c_str(), ImVec2(w, rowH), on)) go = b.name;
            if (on && paths.settle) ImGui::SetScrollFromPosY(at.y - ImGui::GetWindowPos().y, 0.5f);
            const float s = Theme::px(5.0f), cx = at.x + w - Theme::px(12.0f), cy = at.y + rowH * 0.5f;   // it opens: an arrow
            d->AddTriangleFilled(ImVec2(cx - s * 0.6f, cy - s), ImVec2(cx + s * 0.8f, cy), ImVec2(cx - s * 0.6f, cy + s), on ? Theme::onEnabled() : Theme::ink(Theme::labelAlpha));
        }
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + std::ceil(static_cast<float>(n) / static_cast<float>(across)) * (rowH + gap)));
    ImGui::Dummy(ImVec2(room, 1.0f));
    dragScroll();
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopID();
    if (!go.empty()) {
        std::vector<std::string> to = here;
        to.push_back(go);
        enter(std::move(to));
    }
}

/// @brief What the words typed are found in, each with its whole path.
void found(ImVec2 pos, ImVec2 size)
{
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("found", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float gap = Theme::px(6.0f), rowH = Theme::px(44.0f), w = size.x - ImGui::GetStyle().ScrollbarSize - gap;
    constexpr int most = 200;
    int n = 0;
    for (std::size_t i = 0; i < paths.entries.size() && n < most; ++i) {
        const std::string name = joined(paths.entries[i].path);
        if (!matches(name, paths.query)) continue;
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(n++) * (rowH + gap)));
        ImGui::PushID(static_cast<int>(i));
        const std::string key = paths.entries[i].key;
        entryButton(name, key, ImVec2(w, rowH));
        ImGui::PopID();
    }
    const char* note = n == 0 ? "NOTHING MATCHES" : n == most ? "AND MORE: TYPE ANOTHER WORD" : nullptr;
    const float y = origin.y + static_cast<float>(n) * (rowH + gap);
    if (note) textCentered(ImVec2(origin.x, y), ImVec2(origin.x + w, y + rowH), note, Theme::px(14.0f), Theme::ink(Theme::labelAlpha));
    ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
    ImGui::Dummy(ImVec2(w, note ? rowH : 1.0f));
    dragScroll();
    ImGui::EndChild();
}

}  // namespace

void openPaths(const std::string& title, PathEntries entries, const std::string& current, std::function<void(const std::string&)> picked, PathMeter meter)
{
    paths.open = true;
    paths.context = ImGui::GetCurrentContext();
    paths.title = title;
    paths.current = current;
    paths.entries = std::move(entries);
    paths.picked = std::move(picked);
    paths.meter = std::move(meter);
    paths.query.clear();
    paths.searching = false;
    paths.settle = true;
    paths.owner = paths.pickedBy = 0;
    paths.root = Node{};
    std::vector<std::string> at;
    for (const PathEntry& e : paths.entries) {
        if (e.path.empty()) continue;
        Node* n = &paths.root;
        for (std::size_t i = 0; i + 1 < e.path.size(); ++i) {
            Node* next = folder(*n, e.path[i]);
            if (!next) {
                n->below.push_back(Node{e.path[i], "", false, {}});
                next = &n->below.back();
            }
            n = next;
        }
        n->below.push_back(Node{e.path.back(), e.key, true, {}});
        if (e.key == current) at.assign(e.path.begin(), e.path.end() - 1);
    }
    enter(std::move(at));
}

bool pathsOpen() { return paths.open && paths.context == ImGui::GetCurrentContext(); }

bool pathChoice(const char* id, const char* title, std::string& key, const std::vector<std::string>& path,
                const std::function<PathEntries()>& entries, ImVec2 size, const PathMeter& meter)
{
    ImGui::PushID(id);
    const ImGuiID self = ImGui::GetID("path");
    bool changed = false;
    if (paths.pickedBy == self) {
        changed = paths.pickedKey != key;
        key = paths.pickedKey;
        paths.pickedBy = 0;
    }
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + size.x, a.y + size.y);
    if (ImGui::InvisibleButton("field", size) && isTap()) {
        openPaths(title, entries(), key, [self](const std::string& k) { paths.pickedBy = self, paths.pickedKey = k; }, meter);
        paths.owner = self;
    }
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsItemActive() || (pathsOpen() && paths.owner == self)) d->AddRectFilled(a, b, Theme::ink(Theme::touchedAlpha * 0.5f), Theme::px(detail::rounding));
    d->AddRect(a, b, Theme::ink(Theme::groupAlpha), Theme::px(detail::rounding));
    // where it is, small, over its name; on one line when it is nowhere
    const float pad = Theme::px(8.0f);
    d->PushClipRect(a, b, true);
    const std::vector<std::string> where(path.begin(), path.empty() ? path.end() : path.end() - 1);
    const std::string name = path.empty() ? key : path.back();
    if (where.empty()) {
        textLeft(ImVec2(a.x + pad, a.y), ImVec2(b.x - pad, b.y), name.c_str(), ImGui::GetFontSize(), Theme::ink(name == "OFF" ? Theme::labelAlpha : Theme::textAlpha));
    } else {
        const float split = a.y + size.y * 0.44f;
        textLeft(ImVec2(a.x + pad, a.y), ImVec2(b.x - pad, split), joined(where).c_str(), Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
        textLeft(ImVec2(a.x + pad, split - Theme::px(2.0f)), ImVec2(b.x - pad, b.y - Theme::px(2.0f)), name.c_str(), ImGui::GetFontSize(), Theme::ink(Theme::textAlpha));
    }
    d->PopClipRect();
    ImGui::PopID();
    return changed;
}

void drawPathPicker(ImVec2 pos, ImVec2 size)
{
    if (!pathsOpen()) return;
    bool open = true;
    const ImVec4 in = beginOverlay("pathpicker", pos, size, paths.title.c_str(), open);
    const float gap = Theme::px(8.0f), headH = Theme::px(38.0f);

    // the path so far, each part a way back to it; SEARCH at the end
    const float searchW = Theme::px(110.0f);
    ImGui::SetCursorScreenPos(ImVec2(in.z - searchW, in.y));
    if (button("search", "SEARCH", ImVec2(searchW, headH), paths.searching)) {
        paths.searching = !paths.searching;
        paths.query.clear();
    }
    float x = in.x;
    int back = -1;
    for (int i = 0; i <= static_cast<int>(paths.at.size()); ++i) {
        const std::string name = i == 0 ? std::string("ALL") : paths.at[static_cast<std::size_t>(i - 1)];
        const float w = ImGui::CalcTextSize(name.c_str()).x + Theme::px(28.0f);
        if (x + w > in.z - searchW - gap) break;
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        ImGui::PushID(i);
        if (button("crumb", name.c_str(), ImVec2(w, headH), false)) back = i;
        ImGui::PopID();
        x += w;
        if (i < static_cast<int>(paths.at.size())) textCentered(ImVec2(x, in.y), ImVec2(x + Theme::px(20.0f), in.y + headH), ">", Theme::px(15.0f), Theme::ink(Theme::labelAlpha));
        x += Theme::px(20.0f);
    }
    if (back >= 0) {
        paths.at.resize(static_cast<std::size_t>(back));
        paths.searching = false;
    }

    const ImVec2 at(in.x, in.y + headH + gap), room(in.z - in.x, in.w - in.y - headH - gap);
    if (paths.searching) {
        const ScrollStyle scroll;   // let go of before the overlay ends
        const float keysW = std::min(Theme::px(440.0f), room.x * 0.55f);
        textKeyboard(ImVec2(in.z - keysW, at.y), ImVec2(keysW, room.y), paths.query);
        found(at, ImVec2(room.x - keysW - gap, room.y));
    } else {
        const ScrollStyle scroll;
        // the levels from the left, the deepest with what room is left; more than fit: the first ones go (the path above has them)
        const int levels = static_cast<int>(paths.at.size()) + 1;
        const float each = std::min(Theme::px(250.0f), room.x * 0.5f);
        const int fit = std::max(2, static_cast<int>((room.x + gap) / (each + gap)));
        const int from = std::max(0, levels - fit);
        const std::vector<std::string> now = paths.at;   // a tap changes it on the way
        const Node* node = &paths.root;
        float cx = at.x;
        for (int level = 0; level < levels && node; ++level) {
            const bool last = level == levels - 1;
            if (level >= from) {
                const float w = last ? in.z - cx : each;
                column(level, *node, ImVec2(cx, at.y), ImVec2(w, room.y), last);
                cx += w + gap;
                if (!last) ImGui::GetWindowDrawList()->AddLine(ImVec2(cx - gap * 0.5f, at.y), ImVec2(cx - gap * 0.5f, at.y + room.y), Theme::ink(Theme::outlineAlpha), Theme::px(1.0f));
            }
            if (paths.at != now || !paths.open) break;
            node = last ? nullptr : folder(const_cast<Node&>(*node), now[static_cast<std::size_t>(level)]);
        }
        paths.settle = false;
    }
    ImGui::EndChild();  // overlay
    if (!open) paths.open = false;
}

}  // namespace widgets
