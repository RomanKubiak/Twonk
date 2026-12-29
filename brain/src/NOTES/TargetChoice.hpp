#pragma once

#include "HIVE/HiveView.hpp"
#include "SEQ1601/Seq1601.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <vector>

/// @file TargetChoice.hpp
/// @brief The list of what a NOTES sequencer can play: the targets there are now (Seq1601::targetOffered).
namespace widgets {

/// @brief A choice over the targets @p offered of 0..@p count - 1, and the one it is on;
///        @p name(target) is its label. @return whether @p target was changed.
template <class Offered, class Name>
bool offeredChoice(const char* id, const char* title, int& target, int count, Offered offered, Name name, ImVec2 size)
{
    std::vector<int> list;
    for (int t = 0; t < count; ++t)
        if (t == target || offered(t)) list.push_back(t);
    int at = static_cast<int>(std::find(list.begin(), list.end(), target) - list.begin());
    if (at >= static_cast<int>(list.size())) at = 0;
    if (!choice(id, title, at, static_cast<int>(list.size()), [&](int i) { return name(list[static_cast<std::size_t>(i)]); }, size)) return false;
    target = list[static_cast<std::size_t>(at)];
    return true;
}

/// @brief A choice over the engines there are now. @p target is a Seq1601::Target. @return whether it was changed.
inline bool targetChoice(const char* id, const char* title, int& target, ImVec2 size)
{
    return offeredChoice(id, title, target, Seq1601::targetCount, Seq1601::targetOffered, Seq1601::targetName, size);
}

/// @brief A HIVE octagon's: the samplers and drums as well.
inline bool hiveTargetChoice(const char* id, const char* title, int& target, ImVec2 size)
{
    return offeredChoice(id, title, target, HiveView::targetCount(), [](int t) {
        int index = 0;
        return HiveView::targetKind(t, index) != HiveView::synth || Seq1601::targetOffered(index);
    }, [](int t) { return "> " + HiveView::targetName(t); }, size);
}
}  // namespace widgets
