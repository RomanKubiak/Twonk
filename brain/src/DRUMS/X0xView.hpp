#pragma once

#include "DrumSynthView.hpp"
#include "DrumTabs.hpp"
#include "MachineTrackView.hpp"
#include "MidiTrackView.hpp"
#include "SAMPLER/SamplerView.hpp"
#include "SequencerView.hpp"

#include <functional>
#include <string>
#include <vector>

/// @file X0xView.hpp
/// @brief The DRUMS screen: every kind of track on one grid, with the kits and machines on tabs.

/// @brief The x0x screen: every step-sequenced track on one grid - sampler, drum synth and MIDI.
///
/// The grid, gestures and step menu are the common ones; what a track is called, its colours,
/// its properties and its picker come from the screen of its kind, which this one keeps but no
/// longer shows on its own. ADD TRACK asks which kind the new track is.
///
/// Above the grid, tabs:
/// - **MAIN**: the tracks no kit tab holds, added and removed freely.
/// - **Kit tabs**: + TAB makes one from any pack, and lays out each of its sounds on a sampler
///   track of its own, so kits play side by side (an acoustic kit and a TR-909, say). An EMPTY
///   tab starts with no tracks, for a custom set: ADD TRACK adds a sampler track there, and its
///   picker chooses any sound of any pack.
/// - A **drum machine** (DrumMachines.hpp) is a tab too, there once: a track for each of its sounds,
///   its own panel over them, its outputs' strips in a mixer group.
/// - **SAVE AS PACK** stores a tab's sounds as a new pack of the user's, listed with the others
///   from then on. **REMOVE TAB** removes a tab with its tracks.
class X0xView : public SequencerView {
public:
    /// @brief What saves a tab's sounds as a pack: its title and sounds; returns "" when saved,
    ///        else why not.
    using SavePack = std::function<std::string(const std::string& title, const std::vector<SoundPick>& picks)>;

    /// @brief Construct over the sequencer, parameters, sample packs and kit tabs (none owned).
    X0xView(Sequencer& sequencer, Parameters& params, SamplePacks& packs, DrumTabs& tabs);

    const char* name() const override { return "DRUMS"; }
    const char* alias() const override { return "sampler"; }   ///< what --view and the scripts call it
    /// @brief The TR-808's step buttons in their four groups: red, orange, yellow, cream.
    TabColours tabColours() const override { return sampler.tabColours(); }

    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief A controller's notes play the current tab's tracks (see App::liveDrums).
    LiveTarget liveTarget() const override
    {
        LiveTarget t;
        t.kind = LiveTarget::drums;
        return t;
    }
    /// @brief The tracks the current tab shows, in order: what a controller's notes play.
    std::vector<int> liveTracks() const { return listedTracks(); }

    /// @brief Show a page of the drum synth tracks' properties (0-based, clamped).
    void setDrumPage(int page) { drums.setPage(page); }
    /// @brief What plays a drum synth track once, for its preset picker (DrumSynthView::setAudition).
    void setAudition(std::function<void(int track)> play) { drums.setAudition(std::move(play)); }
    /// @brief The same for a sampler track and its sound picker (SamplerView::setAudition).
    void setSampleAudition(std::function<void(int track)> play) { sampler.setAudition(std::move(play)); }
    /// @brief The same for a drum machine's track.
    void setMachineAudition(std::function<void(int track)> play) { machine.setAudition(std::move(play)); }
    /// @brief What draws the panel of the cell with prefix @p prefix ("tr707") in a rectangle.
    void setMachinePanel(std::function<void(const std::string& prefix, ImVec2 pos, ImVec2 size)> draw) { machinePanel = std::move(draw); }
    /// @brief A track's level, for the drum panels' meters (DrumSynthView::setLevels).
    void setLevels(DrumSynthView::Levels read) { drums.setLevels(std::move(read)); }
    /// @brief Set what SAVE AS PACK calls (the App: it knows where the user's packs go).
    void setSavePack(SavePack save) { savePack = std::move(save); }
    /// @brief The mixer groups' names (the App's, in the session): a kit's group is named after it.
    void setGroupNames(std::string* names) { groupNames = names; }
    TrackNames trackNames(int index) const override { return kindView(index).trackNames(index); }

    /// @brief Make a kit tab from machine @p machine: each of its sounds on a free sampler track,
    ///        as many as there are free, and those tracks in a mixer group of their own (the
    ///        first free one, named after the kit), folded behind its strip. @return the number
    ///        of sounds laid out.
    int addKitTab(int machine);
    /// @brief Make the tab of drum machine @p which (drm::Id), or show it when it is there.
    void addMachineTab(int which);
    /// @brief Make an empty (custom) tab and show it.
    void addEmptyTab();
    /// @brief Remove tab @p tab and its tracks.
    void removeTab(int tab);
    /// @brief For screenshots: comma-separated steps - a pack's id makes its kit tab, "empty" an
    ///        empty one, a number shows that tab (0 MAIN), "+", "save" and "remove" open those asks;
    ///        "lock" the first track's list of parameters to lock, "lock3" a lane of its third.
    void script(const std::string& steps);

protected:
    const TrackPalette& trackPalette(int index) const override { return kindView(index).trackPalette(index); }
    void drawProperties(int index, ImVec2 pos, ImVec2 size) override;
    const char* pickerTitle() const override { return pickerHost ? pickerHost->pickerTitle() : ""; }
    std::string pickerListKey(int index) const override { return pickerHost ? pickerHost->pickerListKey(index) : ""; }
    int pickerCount(int index) const override { return pickerHost ? pickerHost->pickerCount(index) : 0; }
    int pickerCurrent(int index) const override { return pickerHost ? pickerHost->pickerCurrent(index) : -1; }
    std::string pickerName(int index, int item) const override { return pickerHost ? pickerHost->pickerName(index, item) : ""; }
    int pickerGroupCount(int index) const override { return pickerHost ? pickerHost->pickerGroupCount(index) : 0; }
    std::string pickerGroupName(int index, int group) const override { return pickerHost ? pickerHost->pickerGroupName(index, group) : ""; }
    int pickerGroupOf(int index, int item) const override { return pickerHost ? pickerHost->pickerGroupOf(index, item) : 0; }
    /// The kind's say: a drum synth's presets stay open, each heard as it is tapped.
    bool pickerStaysOpen(int index) const override { return pickerHost && pickerHost->pickerStaysOpen(index); }
    std::string pickerBackName(int index) const override { return pickerHost ? pickerHost->pickerBackName(index) : ""; }
    void pickerBack(int index) override { if (pickerHost) pickerHost->pickerBack(index); }
    void pickerChoose(int index, int item) override
    {
        if (pickerHost)
            pickerHost->pickerChoose(index, item);
    }
    std::vector<int> listedTracks() const override;
    bool roomToAdd() const override;
    void addTrackTapped() override;

private:
    /// @brief The screen of track @p index's kind.
    SequencerView& kindView(int index) const;
    /// @brief Point sampler track @p track at sound @p sound of machine @p machine (its MIDI
    ///        note too, so its MIDI OUT plays the kit's own notes).
    void setTrackSound(int track, int machine, int sound);
    /// @brief Sampler tracks not in use.
    int freeSamplers() const;
    /// @brief The drum machine the current tab is, -1: none.
    int currentMachine() const;
    void drawTabBar(ImVec2 pos, ImVec2 size);   ///< @brief MAIN, the tabs, + TAB and the tab's actions.
    void drawAddTab(ImVec2 pos, ImVec2 size);   ///< @brief The "which pack?" chooser over the view.
    void drawRemoveTab(ImVec2 pos, ImVec2 size);   ///< @brief The "remove this tab?" question.
    void drawSave(ImVec2 pos, ImVec2 size);     ///< @brief Naming the pack, with the keyboard.
    void drawNotice(ImVec2 pos, ImVec2 size);   ///< @brief The last result, for a few seconds.
    void notify(const std::string& text);       ///< @brief Show @p text as the notice.

    mutable SamplerView sampler;
    mutable DrumSynthView drums;
    mutable MidiTrackView midi;
    mutable MachineTrackView machine;
    std::function<void(const std::string&, ImVec2, ImVec2)> machinePanel;   ///< See @ref setMachinePanel.
    std::vector<int> waitingLocks;         ///< The script's "lock" (-1: the list) and "lock3" (that choice, on some steps).
    bool panelShown = false;               ///< On a small screen, the machine's panel in place of its tracks.
    SequencerView* pickerHost = nullptr;   ///< The kind whose panel opened the picker.
    SamplePacks& packs;                    ///< The packs a tab is made from (not owned).
    DrumTabs& tabs;                        ///< The tabs (not owned; kept in the session).
    SavePack savePack;                     ///< See @ref setSavePack.
    std::string* groupNames = nullptr;     ///< See @ref setGroupNames.
    /// @brief Put the mixer's @p tracks in the first mixer group no track is in, named @p name and folded;
    ///        left as they are when all the groups are taken.
    void groupKit(const std::vector<int>& tracks, const std::string& name);
    bool addTabAsk = false;                ///< The pack of a new tab is being asked for.
    std::string addTabCategory;            ///< Whose packs it shows.
    bool addTabToTop = false;              ///< Another was chosen: its list from the top.
    int removeTabAsk = -1;                 ///< Tab whose removal is being asked about, or -1.
    bool saveAsk = false;                  ///< The current tab's pack is being named.
    std::string saveName;                  ///< The name typed for it.
    std::string saveError;                 ///< Why the last save failed.
    std::string notice;                    ///< See @ref notify.
    double noticeUntil = 0.0;              ///< ImGui time the notice goes at.
    int stripShows = -2;                   ///< The tab the strip was last scrolled to show.
};
