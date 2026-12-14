#pragma once

#include "View.hpp"

#include <functional>
#include <string>
#include <vector>

class MidiThru;
class Parameter;
class Parameters;
class Tascam;

/// @brief The ROUTING page: where audio and MIDI go, as a patch bay - jacks and cables.
///
/// AUDIO: on the left every strip on the mixer and the send buses, each with its output jack;
/// in the middle the MASTER (all the strips not patched elsewhere), with a MAIN and a PHONES
/// jack, the US-16x08's own hardware mix (L and R) and its master section; on the right the
/// interface's eight outputs in four pairs, each pair a stereo jack and its two mono jacks, each
/// output saying whether it plays the core or the hardware mix. Drag from a jack to a jack to
/// patch; tap a strip's jack to send it back to the MASTER, tap an output playing the hardware
/// mix to give it back to the core.
///
/// MIDI: on the left the MIDI inputs (patched through as they are, MIDI THRU), the sequencer's
/// tracks, the 303s and the ROLL's voices, each with its channel; on the right every MIDI
/// destination - the synths inside, the Evolvers, the MIDI devices. Drag to patch, tap to
/// unpatch.
///
/// Everything it changes is a parameter the rest of the core already has (a strip's ".out",
/// "out.main", "tascam.route.N", a track's ".midi.dest"...), so the session keeps it - but the
/// MIDI THRU patches, which belong to the ports and live in the prefs.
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
    void setTascam(const Tascam* t) { tascam = t; }
    void setMixer(class MixerView* m) { mixer = m; }   ///< for the MONITOR MIXER, drawn as its strips
    void setEngine(class Engine* e) { engine = e; }    ///< for the outputs' levels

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
    float scroll[2] = {0.0f, 0.0f};     ///< each page's source list, scrolled
    std::vector<std::string> midiPorts;
    int portsAge = 1000;                ///< frames since the port list was read
};
