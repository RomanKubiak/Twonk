#pragma once

#include <functional>

#include "Looper.hpp"
#include "CORE/Parameters.hpp"
#include "MIXER/Effects.hpp"
#include "SlicerView.hpp"
#include "UI/View.hpp"

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

class Engine;

/// @file LooperView.hpp
/// @brief The LOOP page: the looper and its editor, with the SLICER on a tab.

/// @brief The LOOP page: the live input, the racks of loops, and the editor.
///
/// Across the top, the last N steps, beats or bars of the chosen input scroll past on the
/// transport's grid; GRAB takes them as a loop ending on the last whole unit and lands it in
/// the selected rack (making one if there is none), straight into the editor. MUTE INPUT
/// keeps the input out of the mix (it is still heard by the looper). The racks sit on the right, each loop
/// with its play / pause key; each rack is a mixer strip of its own. Underneath, the selected
/// loop's editor: drag across it to select a region, then CUT (silence it), SLICE (split the
/// loop there into two), TRIM (keep only the region), GAIN (raise or lower it), or run one of
/// the mixer's insert effects over it; UNDO takes the last edit back.
class LooperView : public View {
public:
    /// @brief Which mixer tracks have a strip now (for the SOURCE list).
    void setStripShown(std::function<bool(int)> f) { stripShown = std::move(f); }
    /// @brief Where WAVs are loaded from and racks saved to (racks/ under it); "" = `<data>/loops`.
    void setLoopsFolder(std::string folder) { loopsDir = std::move(folder); }
    /// @param engine not owned.
    /// @param params not owned either.
    LooperView(Engine& engine, Parameters& params) : engine(engine), params(params), slicerView(engine)
    {
        slicerView.setFolder([this] { return loopsFolder(); });
    }
    /// @brief Which tab shows: 0 the LOOPER, 1 the SLICER.
    void setPage(int p) { page = p; }

    const char* name() const override { return "LOOP"; }
    const char* alias() const override { return "loop"; }
    TabColours tabColours() const override { return {{IM_COL32(64, 170, 150, 255)}, 1}; }
    void draw(ImVec2 pos, ImVec2 size) override;
    LiveTarget liveTarget() const override;   ///< @brief The SLICER while its tab shows; the LOOPER plays no notes.
    /// @brief The LOOPER tab (the page as it was before the SLICER came).
    void drawLooper(ImVec2 pos, ImVec2 size);
    /// @brief A rack with a made-up four-beat loop in it, selected (--loop-demo, for screenshots).
    void demo();

private:
    void drawLive(ImVec2 pos, ImVec2 size);
    void drawRacks(ImVec2 pos, ImVec2 size);
    void drawEditor(ImVec2 pos, ImVec2 size);
    /// @brief A loop's peaks as a waveform in a box, with the beats marked.
    void waveform(const Looper::Loop& loop, ImVec2 p0, ImVec2 p1, ImU32 colour);
    /// @brief The selected loop, or null.
    Looper::LoopPtr selected() const;
    /// @brief Apply an edit to a copy of the selected loop and put it in its place (or after
    ///        it, for a slice's second half), keeping the original for UNDO.
    template <typename Edit>
    void edit(Edit change);
    /// @brief Land the pending loop (a grab, a file) in the selected rack and select it.
    void landPending();
    double unitBeats() const { return unit == 0 ? 0.25 : unit == 1 ? 1.0 : 4.0; }

    Engine& engine;
    Parameters& params;   ///< input.mute and the racks' loop.N.mute
    int length = 4;            ///< how many units the live view shows and GRAB takes
    int unit = 2;              ///< 0 steps, 1 beats, 2 bars
    int rack = -1, loop = -1;  ///< the selection
    std::size_t selA = 0, selB = 0;   ///< the editor's region, in frames (selA == selB: none)
    bool dragging = false;
    std::size_t anchor = 0;           ///< where the drag began
    // the last edit, for UNDO
    Looper::LoopPtr undoLoop;
    int undoRack = -1, undoIndex = -1;
    int undoRemoves = 0;            ///< the edit was a slice: undoing takes the slices after it away too
    // the editor's effect and gain
    int fxType = 0;                   ///< the editor's effect: heard live on the loop until applied (0: none)
    std::shared_ptr<LoopInsert> preview;   ///< it, as the loop plays through it
    int previewType = -1;
    Looper::LoopPtr previewLoop;      ///< the loop it is on
    std::string fxMessage;            ///< why the last APPLY FX of a cell did not happen
    /// @brief The editor's effect on @p cur (null: on nothing), made again when either changes.
    void updatePreview(const Looper::LoopPtr& cur);
    // in time with the transport
    int syncChoice = 2;               ///< PLAY waits for: 0 nothing, 1 a beat, 2 a bar, 3 two bars, 4 four bars
    double syncBeats() const { static const double q[] = {0.0, 1.0, 4.0, 8.0, 16.0}; return q[syncChoice]; }
    int grabArmed = 0;                ///< 1 GRAB, 2 GRAB OUT, 3 GRAB DRY: waiting for the next unit's start
    int sendDrone = 0;                ///< the drone SEND gives the edited loop to (Engine::droneCount: the SLICER)
    /// @brief The edited loop (its region, when one is selected) to the SLICER, as it is or as its
    ///        tape plays it, and the SLICER's tab shown.
    void sendToSlicer(const Looper::LoopPtr& cur);
    SlicerView slicerView;            ///< the SLICER's tab
    int page = 0;                     ///< 0 the LOOPER, 1 the SLICER
    bool sendTape = false;            ///< SEND it as its cassette plays it (rendered into a new loop)
    std::string sendMessage;          ///< what the last SEND did
    /// @brief The edited loop to drone @p drone: as it is, or rendered through its tape into a new
    ///        loop beside it in the rack. The drone is pointed at it and switched on.
    void sendToDrone(const Looper::LoopPtr& cur);
    double grabAt = 0.0;              ///< the transport beat it fires on
    float gainDb = 0.0f;
    std::vector<float> trace;
    // the tape
    bool landCassette = false;        ///< how a grabbed loop lands: DIGITAL or CASSETTE
    int tapePresetShown = 1;          ///< the preset the editor's picker shows
    /// @brief Each cassette's reel angles, by its settings (shared by a loop's edited copies).
    std::unordered_map<const Looper::TapeSettings*, std::array<float, 2>> reels;
    /// @brief A cassette's picture for loop @p l at @p p0 .. @p p1: its reels turning at the
    ///        tape's speed, its tape packs trading places through the loop.
    void cassette(const Looper::Loop& l, ImVec2 p0, ImVec2 p1);
    /// @brief The editor's PLAYBACK row: DIGITAL / CASSETTE, PITCH, and a cassette's tape.
    void drawPlayback(const Looper::LoopPtr& cur, ImVec2 pos, float width, float height);
    // markers: the hits found in the selected loop, or the transport's grid over it
    int snapMode = 1;                 ///< 0 off, 1 the hits, 2 beats, 3 sixteenths
    float detectSensitivity = 0.5f;
    const Looper::Loop* hitsFor = nullptr;   ///< the loop (and the settings) the hits were found for
    std::size_t hitsFrames = 0;
    float hitsSensitivity = -1.0f;
    std::vector<std::size_t> hits;
    /// @brief The markers the editor snaps to and slices at, for @p loop.
    std::vector<std::size_t> markers(const Looper::Loop& loop);
    /// @brief The editor's MARKERS row: SNAP, DETECT, SLICE AT MARKERS.
    void drawMarkers(const Looper::LoopPtr& cur, ImVec2 pos, float width);
    // files: loops read from WAVs, racks saved and loaded
    std::string loopsFolder() const;  ///< @ref setLoopsFolder, or `<data>/loops`: WAV files to load; racks/ under it
    std::string loopsDir;             ///< See @ref setLoopsFolder.
    int filePick = 0, rackPick = 0;
    std::vector<std::string> files, savedRacks;
    double filesListedAt = -10.0;     ///< when the folders were last looked at
    std::string fileMessage;          ///< what the last load or save did
    std::function<bool(int)> stripShown;
};
