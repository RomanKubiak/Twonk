#pragma once

#include "Engine.hpp"
#include "View.hpp"

#include <string>
#include <vector>

/// @brief Settings screen: pick the audio output device and the MIDI output port.
///
/// Lists the devices the @ref Engine reports and re-queries them on demand, so a USB card that
/// appears or disappears can be reselected without restarting the app.
class SettingsView : public View {
public:
    /// @brief Construct bound to the engine it configures (not owned; must outlive the view).
    explicit SettingsView(Engine& engine);

    const char* name() const override { return "SETTINGS"; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    /// @brief Re-query the engine's device and port lists into the caches.
    void refresh();

    Engine& engine;                             ///< Configured engine (not owned).
    std::vector<Engine::AudioDevice> audioList; ///< Cached audio output devices.
    std::vector<std::string> midiList;          ///< Cached MIDI output ports.
    bool loaded = false;                        ///< Whether the lists have been queried yet.
};
