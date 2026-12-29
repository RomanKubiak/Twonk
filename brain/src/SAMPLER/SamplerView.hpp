#pragma once

#include "SamplePacks.hpp"
#include "DRUMS/SequencerView.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class Parameter;

/// @file SamplerView.hpp
/// @brief The sampler tracks on the DRUMS screen.

/// @brief The SAMPLER screen: tracks playing drum-machine SFZ packs.
class SamplerView : public SequencerView {
public:
    /// @brief Construct over the sequencer, parameters and sample-pack catalog (none owned).
    SamplerView(Sequencer& sequencer, Parameters& params, SamplePacks& packs);

    const char* name() const override { return "SAMPLER"; }
    /// @brief Which list the picker shows when it opens: the machines, or the machine's sounds.
    void setPickerSound(bool sounds) { pickerSound = sounds; }
    /// @brief What plays a track once, for its sound picker, which stays open to hear the next.
    void setAudition(std::function<void(int track)> play) { audition = std::move(play); }
    /// @brief The TR-808's step buttons in their four groups: red, orange, yellow, cream.
    TabColours tabColours() const override
    {
        return {{IM_COL32(214, 52, 38, 255), IM_COL32(240, 138, 30, 255), IM_COL32(244, 200, 36, 255),
                 IM_COL32(236, 230, 214, 255)}, 4};
    }

protected:
    TrackNames trackNames(int index) const override;
    const TrackPalette& trackPalette(int index) const override;
    void drawProperties(int index, ImVec2 pos, ImVec2 size) override;
    const char* pickerTitle() const override;
    std::string pickerListKey(int index) const override;
    int pickerCount(int index) const override;
    int pickerCurrent(int index) const override;
    std::string pickerName(int index, int item) const override;
    void pickerChoose(int index, int item) override;
    /// @brief A machine chosen leads to its sounds, and those stay for the next one.
    bool pickerStaysOpen(int) const override { return pickerSound; }
    std::string pickerBackName(int) const override { return pickerSound ? "< MACHINES" : ""; }
    void pickerBack(int) override { pickerSound = false; }
    int pickerGroupCount(int index) const override;
    std::string pickerGroupName(int index, int group) const override;
    int pickerGroupOf(int index, int item) const override;

private:
    /// @brief The sound a track plays, or nullptr when no packs are installed.
    const Sound* trackSound(int index) const;
    /// @brief One labelled slider row bound to a parameter. @p valueText is drawn at the right end.
    void sliderRow(const char* id, const char* label, Parameter& param, const char* valueText,
                   ImVec2 pos, float width);

    SamplePacks& packs;       ///< Machine/sound catalog the picker lists (not owned).
    /// @brief The groups of the list shown: the machines' categories, or a machine's sound groups.
    const std::vector<std::string>& groupsOf(int index) const;
    mutable std::vector<std::string> groups;   ///< see groupsOf
    mutable int groupsFor = -2;                ///< the machine @ref groups are of (-1: the machines' own)
    mutable std::size_t groupsAt = 0;          ///< how many machines there were then
    std::function<void(int)> audition;         ///< see setAudition
    bool pickerSound = false; ///< Picker is choosing a sound (true) or a machine (false).
};
