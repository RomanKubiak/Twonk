#pragma once

#include "CELLS/CellRack.hpp"
#include "NOTES/NoteRoutes.hpp"
#include "UI/View.hpp"

#include <functional>
#include <string>
#include <vector>

class MidiThru;
class Parameter;
class Parameters;
class ExternalInserts;
class NoteSource;
class NoteSources;
class Tascam;

/// @file RoutingView.hpp
/// @brief The ROUTING page: audio and MIDI as a patch bay.

/// @brief The ROUTING page: where audio and MIDI go, as a patch bay - jacks and cables.
///
/// Only what is there is on it: the strips in use, the loaded effects, the synths and sequencers
/// that run, the devices plugged in.
///
/// AUDIO: on the left every strip on the mixer and the send buses, each with its output jack;
/// then the EFFECTS with more than their slot's own signal: a SIDECHAIN jack, fed by a strip, and
/// the EXTERNAL's SEND (to an output) and RETURN (from an input); then the MASTER (all the strips
/// not patched elsewhere), with a MAIN and a PHONES jack, the US-16x08's own hardware mix (L and R)
/// and its master section; on the right the interface's eight outputs in four pairs, each pair a
/// stereo jack and its two mono jacks, each output saying whether it plays the core or the hardware
/// mix. Drag from a jack to a jack to patch; tap one to unpatch it.
///
/// MIDI: on the left the MIDI inputs (patched through as they are, MIDI THRU), each lane of the
/// NOTES sequencers with the voice it plays, the sequencer's tracks, the 303s and the ROLL's
/// voices, each with its channel; then the EFFECTS that take MIDI, each on a line of its own
/// (FxLines.hpp); on the right every other destination - the synths inside, the Evolvers, the MIDI
/// devices.
///
/// Everything it changes is a parameter the rest of the core already has (a strip's ".out",
/// "out.main", "tascam.route.N", a track's ".midi.dest", an effect's ".sc.track"...) or a
/// sequencer's own target, so the session keeps it - but the MIDI THRU patches, which belong to
/// the ports and live in the prefs.
class RoutingView : public View {
public:
    /// @param stripName A strip's name (a linked input pair's is both its channels); empty = the track's own.
    /// @param params The core's parameters it edits (not owned).
    /// @param thru The MIDI THRU patches (not owned).
    /// @param stripShown Whether a mixer strip is in use, so only those are listed.
    RoutingView(Parameters& params, MidiThru& thru, std::function<bool(int)> stripShown,
                std::function<std::string(int)> stripName = {});

    const char* name() const override { return "ROUTING"; }
    const char* alias() const override { return "route"; }
    TabColours tabColours() const override { return {{IM_COL32(120, 170, 200, 255), IM_COL32(200, 160, 110, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief The US-16x08, for its hardware mix and what its outputs play; not owned, null: none.
    void setTascam(const Tascam* t) { tascam = t; }
    void setMixer(class MixerView* m) { mixer = m; }   ///< for the MONITOR MIXER, drawn as its strips
    void setEngine(class Engine* e) { engine = e; }    ///< for the outputs' levels
    /// @brief Where the effects with more than their slot's own signal are listed from; neither is owned.
    void setEffects(const CellRack* cells, const ExternalInserts* outside) { rack = cells, externals = outside; }
    /// @brief The NOTES sequencers, for their lanes; not owned.
    void setNotes(const NoteSources* n) { notes = n; }
    /// @brief Whether a MIDI destination (MidiHub's) is there: a synth switched on, a board plugged in.
    void setDestinationShown(std::function<bool(int)> f) { destinationShown = std::move(f); }

private:
    /// @brief A jack drawn this frame, where a cable can be dropped or start.
    struct Jack {
        ImVec2 at;
        float r;
        int kind;     ///< what it is (see the .cpp)
        int index;    ///< which of them
        std::string name;   ///< a MIDI port's name
    };
    void drawAudio(ImVec2 pos, ImVec2 size);
    void drawMidi(ImVec2 pos, ImVec2 size);
    /// @brief The hardware mix's own mixer: each input's MON LEVEL, PAN and MUTE, with its meter.
    void drawMonitor(ImVec2 pos, ImVec2 size);
    bool monitorOpen = false;
    class MixerView* mixer = nullptr;
    class Engine* engine = nullptr;
    float outShown[8] = {};   ///< each output's level as shown, falling
    /// @brief A jack: drawn, remembered, and a drag started from it if it is a source.
    void jack(ImVec2 at, float r, int kind, int index, bool source, ImU32 ring, const std::string& name = std::string());
    void cable(ImVec2 a, ImVec2 b, ImU32 colour, bool thin = false);
    const Jack* jackAt(ImVec2 p, bool sourceWanted) const;
    void drop(const Jack& from, const Jack& to);
    void tap(const Jack& j);
    bool accepts(const Jack& from, const Jack& to) const;   ///< @brief Whether a cable goes from one to the other.
    void patch(const Jack& from, const Jack& to);
    void drawAudioEffects(ImVec2 pos, ImVec2 size);
    void drawMidiEffects(ImVec2 pos, ImVec2 size, std::vector<ImVec2>& destAt);
    /// @brief A column's list scrolled by dragging it (@p grab wide) or the wheel; its place at the left edge.
    void scrolled(const char* id, int which, ImVec2 pos, float grab, float height, float content, float row);
    std::string slotName(const std::string& prefix) const;   ///< @brief "track.2.fx1": "TRK 3  -  INSERT 1".
    int trackOf(const std::string& prefix) const;            ///< @brief The mixer track it is on, -1 a bus, the MASTER or the input.
    /// @brief The effect's own switch for what is patched ("sidechain", "midi"), so that it is heard at once.
    void tell(const std::string& prefix, const std::string& key, bool side, bool on);
    NoteSource* lane(const Jack& j, int& lane) const;        ///< @brief The sequencer behind a kLane jack, and which lane.
    Parameter* p(const std::string& id) const;

    Parameters& params;
    MidiThru& thru;
    std::function<bool(int)> stripShown;
    std::function<std::string(int)> stripName;   ///< See the constructor.
    const Tascam* tascam = nullptr;
    int page = 0;                       ///< 0 AUDIO, 1 MIDI
    std::vector<Jack> jacks;            ///< this frame's
    bool dragging = false;
    Jack dragFrom{};
    ImVec2 pressAt{};
    enum List { strips, midiSources, audioEffects, midiEffects, destinations, listCount };
    float scroll[listCount] = {};       ///< each list, scrolled
    const CellRack* rack = nullptr;
    const ExternalInserts* externals = nullptr;
    const NoteSources* notes = nullptr;
    std::function<bool(int)> destinationShown;
    struct Cable { ImVec2 a, b; ImU32 c; bool thin; };
    std::vector<Cable> cables;          ///< this frame's, drawn over everything
    std::vector<ImVec2> stripAt;        ///< where each strip's jack is this frame ({0, 0}: scrolled away)
    std::vector<std::string> midiPorts;
    int portsAge = 1000;                ///< frames since the port list was read
};
