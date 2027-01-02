#pragma once

#include "LOOP/LoopRecorder.hpp"
#include "LanAudio.hpp"
#include "NetClient.hpp"
#include "VJ/Streamer.hpp"

#include "imgui.h"

#include <chrono>
#include <string>

/// @file Network.hpp
/// @brief The loop server, the shared transport, live streaming and the sound to a computer on the local network, with their settings page.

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
/// lan.on, lan.to (address or address:port), loop.record, loop.bars, stream.service, stream.url.N, stream.key.N, stream.video,
/// stream.hw, stream.vkbps, stream.akbps, stream.relay.on, stream.relay (host:port),
/// stream.what ("session": the build host streams the network session, every core's sound). Everything on the UI thread.
class Network {
public:
    /// @brief Over the app's engine, prefs, transport and camera capture (none owned). Reads its settings,
    ///        and connects to the server when they say so.
    Network(Engine& engine, Prefs& prefs, Transport& transport, VideoCapture& grabber);

    /// @brief The settings as Prefs has them (again, after Prefs is loaded).
    void loadPrefs();
    /// @brief Once a frame: the sync, the automatic uploads.
    void frame();
    /// @brief CONFIG > NETWORK.
    void draw(ImVec2 pos, ImVec2 size);
    /// @brief The login-failed alert, over every view, when a login has just failed in a new way:
    ///        the client's report word for word, with OK and RETRY. Draw it last.
    void drawAlert(ImVec2 pos, ImVec2 size);
    /// @brief The last whole loop to the server. @return false: none, or not online.
    bool uploadLast();

    // for the transport bar
    const NetClient& client() const { return net; }   ///< to read its status
    const Streamer& streamer() const { return stream; }   ///< to read its status
    const LoopRecorder& recorder() const { return loops; }   ///< to read its status
    bool following() const;   ///< online, and another core leads

private:
    void connectFromPrefs();
    void startStream();
    void stopStream();
    /// @brief The session broadcast's messages from the server: feed it, stop, how it goes.
    void handleMessages();
    /// @brief The chosen service's ingest URL with the key on it; "" and @p why if it cannot be.
    std::string streamTarget(std::string& why) const;
    bool sessionMode() const;   ///< the build host streams the network session (all the cores)
    float drawServer(ImVec2 pos, float width);   ///< @return where it ends
    void drawStream(ImVec2 pos, float width);
    void drawLan(ImVec2 pos, float width);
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
    LanAudio lan;
    std::chrono::steady_clock::time_point lanAgain{};   ///< when to try once more: the network may not be up yet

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

    // the login-failed alert
    std::uint64_t alertSeen = 0;   ///< the client's alert count when it last opened
    bool alertOpen = false;
    std::string alertText;

    // the session broadcast (on the build host, every core's sound mixed)
    bool feeding = false;      ///< our stream is a feed of it
    struct Broadcast {
        bool live = false;
        std::string by, message;
        double fps = 0.0, kbps = 0.0, speed = 0.0, seconds = 0.0;
        int feeds = 0;
    } broadcast;
    std::string sessionMessage;   ///< why GO LIVE did nothing

    // typing a setting
    std::string editing;       ///< the Prefs key being typed ("" none)
    std::string editText;
    bool editSecret = false;
};
