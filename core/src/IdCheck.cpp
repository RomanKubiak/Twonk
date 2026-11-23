/// @file IdCheck.cpp
/// @brief ImGui's item hooks, used to find ID conflicts without anyone touching the screen.
///
/// ImGui reports two items sharing an ID only when one is hovered, so a conflict shows on
/// the touchscreen the moment a finger lands on it and never in a screenshot. With
/// GROOVECAN_IDCHECK set, App turns the hooks on and every frame's items are counted by ID;
/// an ID submitted twice in one frame is printed once, with its label, window and place.
/// With it unset the hooks are never called: ImGui checks a flag before each.
#include "imgui.h"
#include "imgui_internal.h"

#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <unordered_map>

namespace {

struct Seen {
    ImRect bb;
    std::string label;
    std::string window;
    int count = 0;
};

struct State {
    int frame = -1;
    std::unordered_map<ImGuiID, Seen> seen;
    std::set<ImGuiID> reported;
};

std::map<ImGuiContext*, State> states;   ///< one per context: each window has its own

void flush(State& s)
{
    for (const auto& [id, item] : s.seen)
        if (item.count > 1 && s.reported.insert(id).second)
            std::fprintf(stderr, "imgui id conflict: '%s' x%d in %s at %.0f,%.0f (id %08X)\n", item.label.c_str(), item.count,
                         item.window.c_str(), static_cast<double>(item.bb.Min.x), static_cast<double>(item.bb.Min.y), id);
    s.seen.clear();
}

}  // namespace

void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData*)
{
    State& s = states[ctx];
    if (ctx->FrameCount != s.frame) {
        flush(s);
        s.frame = ctx->FrameCount;
    }
    if (id == 0)
        return;
    Seen& item = s.seen[id];
    if (++item.count == 1) {
        item.bb = bb;
        item.window = ctx->CurrentWindow ? ctx->CurrentWindow->Name : "";
    }
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags)
{
    State& s = states[ctx];
    const auto it = s.seen.find(id);
    if (it != s.seen.end() && it->second.label.empty() && label)
        it->second.label = label;
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
