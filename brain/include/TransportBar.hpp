#pragma once

#include "Sequencer.hpp"
#include "SystemStats.hpp"
#include "Transport.hpp"

#include "imgui.h"

class DeviceStatus;
class Network;
class OdysseyLink;
class Parameters;
class SessionDialog;
class SessionStore;

/// @brief Top bar: play/pause, stop, open/save, tempo, sync source and the bar.beat.step readout.
class TransportBar {
public:
    /// @brief Construct bound to the transport it controls, the sequencer it reads, the parameters
    ///        the tempo is edited through and the session dialog and store (none owned).
    /// @param link The synth board, whose load is shown beside this machine's (not owned).
    /// @param transport The transport it starts, stops and shows.
    /// @param sequencer The sequencer whose position it shows.
    /// @param params The parameters the tempo is edited through.
    /// @param dialog The session load/save dialog its buttons open.
    /// @param store The session store, for the current session's name.
    TransportBar(Transport& transport, Sequencer& sequencer, Parameters& params, SessionDialog& dialog,
                 const SessionStore& store, const OdysseyLink& link);

    /// @brief Bar height in pixels.
    static float height();

    /// @brief Draw the bar and handle the transport controls.
    /// @param pos   Top-left corner in pixels.
    /// @param width Bar width in pixels.
    void draw(ImVec2 pos, float width);
    /// @brief The Evolver engine and the XIAO synth, shown while they are connected (not owned).
    void setDevices(const DeviceStatus* d) { devices = d; }
    /// @brief The loop server and the stream, shown while in use; NET tapped uploads the last loop.
    void setNetwork(Network* n) { network = n; }

private:
    Transport& transport;  ///< Controlled transport (not owned).
    Sequencer& sequencer;  ///< Sequencer read for the position readout (not owned).
    Parameters& params;    ///< Parameters the tempo is edited through (not owned).
    SessionDialog& dialog; ///< Opened by the open/save hexagons (not owned).
    const SessionStore& store;  ///< Shows when a write is pending (not owned).
    const OdysseyLink& link;    ///< Synth board, for its load readout (not owned).
    SystemStats stats;     ///< CPU/memory/temperature meter shown in the bar.
    const DeviceStatus* devices = nullptr;
    Network* network = nullptr;
    float tempoDrag = 0.0f;   ///< the tempo slider's drag, between whole BPM
};
