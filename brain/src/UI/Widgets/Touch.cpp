#include "Touch.hpp"

#include "imgui_internal.h"

#include <algorithm>
#include <vector>

/// @file Touch.cpp
/// @brief The fingers past the first, and what each holds.

namespace widgets::touch {

namespace {
std::vector<Finger> fingers;   ///< the UI thread's: events and frames both come there

Finger* find(ImGuiContext* context, long long id)
{
    for (Finger& f : fingers)
        if (f.context == context && f.id == id && !f.lifted) return &f;
    return nullptr;
}
}  // namespace

void down(ImGuiContext* context, long long id, ImVec2 pos)
{
    if (find(context, id)) return;
    Finger f;
    f.id = id;
    f.context = context;
    f.pos = f.start = pos;
    fingers.push_back(f);
}

void move(ImGuiContext* context, long long id, ImVec2 pos)
{
    if (Finger* f = find(context, id)) {
        f->delta.x += pos.x - f->pos.x;
        f->delta.y += pos.y - f->pos.y;
        f->pos = pos;
    }
}

void up(ImGuiContext* context, long long id, ImVec2 pos)
{
    if (Finger* f = find(context, id)) {
        move(context, id, pos);
        f->lifted = true;   // its last movement still reaches its control this frame
    }
}

void endFrame(ImGuiContext* context)
{
    fingers.erase(std::remove_if(fingers.begin(), fingers.end(), [&](const Finger& f) { return f.context == context && f.lifted; }), fingers.end());
    for (Finger& f : fingers)
        if (f.context == context) f.delta = ImVec2(0.0f, 0.0f), f.fresh = false;
}

std::vector<const Finger*> down()
{
    std::vector<const Finger*> out;
    ImGuiContext* context = ImGui::GetCurrentContext();
    for (const Finger& f : fingers)
        if (f.context == context && !f.lifted) out.push_back(&f);
    return out;
}

const Finger* drag()
{
    ImGuiContext* context = ImGui::GetCurrentContext();
    const ImGuiID item = ImGui::GetItemID();
    if (!context || item == 0) return nullptr;
    for (const Finger& f : fingers)
        if (f.context == context && f.owner == item) return &f;
    // a finger that has just gone down on it takes it - not through an open list or dialog
    if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) return nullptr;
    const ImRect rect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    for (Finger& f : fingers)
        if (f.context == context && f.fresh && f.owner == 0 && rect.Contains(f.start) && ImGui::IsItemVisible()) {
            f.owner = item;
            return &f;
        }
    return nullptr;
}

Hold hold()
{
    Hold h;
    const Finger* const f = drag();   // asked always: one that lands while the pointer holds it is taken, and goes on after it
    if (ImGui::IsItemActive() || ImGui::IsItemDeactivated() || !f) {
        h.held = ImGui::IsItemActive();
        h.began = ImGui::IsItemActivated();
        h.ended = ImGui::IsItemDeactivated();
        h.pos = ImGui::GetIO().MousePos;
        h.delta = ImGui::GetIO().MouseDelta;
    } else {
        h.held = !f->lifted;
        h.began = f->fresh;
        h.ended = f->lifted;
        h.pos = f->pos;
        h.delta = f->delta;
    }
    return h;
}

bool button(const char* id, ImVec2 size)
{
    if (ImGui::InvisibleButton(id, size)) return true;
    const Finger* const f = drag();
    return f && f->lifted && ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()).Contains(f->pos);
}

std::vector<const Finger*> dragAll()
{
    std::vector<const Finger*> out;
    ImGuiContext* context = ImGui::GetCurrentContext();
    const ImGuiID item = ImGui::GetItemID();
    if (!context || item == 0) return out;
    const bool popup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    const ImRect rect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    for (Finger& f : fingers) {
        if (f.context != context) continue;
        if (f.owner == 0 && f.fresh && !popup && rect.Contains(f.start) && ImGui::IsItemVisible()) f.owner = item;
        if (f.owner == item && !f.lifted) out.push_back(&f);
    }
    return out;
}

float* kept(const Finger& f, float value)
{
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID key = f.owner ^ 0x7E57C0DEu;   // apart from what the item itself keeps
    if (f.fresh) storage->SetFloat(key, value);
    return storage->GetFloatRef(key, value);
}

}  // namespace widgets::touch
