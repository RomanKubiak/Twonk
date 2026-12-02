#pragma once

#include "LoopRecorder.hpp"
#include "NetClient.hpp"
#include "Streamer.hpp"

#include "imgui.h"

#include <chrono>
#include <string>

class Engine;
class Prefs;
class Transport;
class VideoCapture;

/// @brief The core out in the world: the loop recorder and the loop server (logins, the shared
///        transport, uploads), and live streaming - with CONFIG > NETWORK, where it is all set.
///
/// The sync: the core that is first on the server leads - its transport's line (tempo, the tick
/// it is at and the moment that tick is heard) goes out on every change and once a second; the
/// others start on it, keep to it (a small difference corrected a quarter at a time) and stop
/// with it, their own PLAY / STOP held to the leader's while they follow.
///
/// Settings in Prefs: net.host, net.port, net.user, net.password, net.on, net.autoupload,
/// loop.record, loop.bars, stream.service, stream.url.N, stream.key.N, stream.video,
/// stream.hw, stream.vkbps, stream.akbps. Everything on the UI thread.
class Network {
public:
    Network(Engine& engine, Prefs& prefs, Transport& transport, VideoCapture& grabber);

    /// @brief The settings as Prefs has them (again, after Prefs is loaded).
    void loadPrefs();
    /// @brief Once a frame: the sync, the automatic uploads.
    void frame();
    /// @brief CONFIG > NETWORK.
    void draw(ImVec2 pos, ImVec2 size);
    /// @brief The last whole loop to the server. @return false: none, or not online.
    bool uploadLast();

    // for the transport bar
    const NetClient& client() const { return net; }
    const Streamer& streamer() const { return stream; }
    const LoopRecorder& recorder() const { return loops; }
    bool following() const;   ///< online, and another core leads

private:
    void connectFromPrefs();
    void startStream();
    void drawServer(ImVec2 pos, float width);
    void drawStream(ImVec2 pos, float width);
    /// @brief A setting shown as a field; tapped, it is typed on the keyboard.
    void field(ImVec2& at, float width, const char* label, const std::string& key, bool secret, const char* hint);
    void drawKeyboard(ImVec2 pos, ImVec2 size);

    Engine& engine;
    Prefs& prefs;
    Transport& transport;
    VideoCapture& grabber;
    LoopRecorder loops;
    NetClient net;
    Streamer stream;

    // the sync
    std::uint64_t lineSerial = 0;
    NetClient::Line lastLine;
    bool haveLine = false;
    bool sentPlaying = false;
    double sentBpm = 0.0, sentTick = -1.0;
    std::int64_t sentFrame = 0;
    std::chrono::steady_clock::time_point sentAt{};
    double syncErrorMs = 0.0;
    int loopsSeen = 0;

    // typing a setting
    std::string editing;       ///< the Prefs key being typed ("" none)
    std::string editText;
    bool editSecret = false;
};
