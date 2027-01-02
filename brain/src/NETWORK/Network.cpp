#include "Network.hpp"

#include "AUDIO/Engine.hpp"
#include "SESSION/Prefs.hpp"
#include "UI/Theme.hpp"
#include "TRANSPORT/Transport.hpp"
#include "VJ/VideoCapture.hpp"
#include "UI/Widgets.hpp"
#include "json.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>

/// @file Network.cpp
/// @brief The sync, the uploads, and CONFIG > NETWORK drawn.

namespace {
constexpr int barChoices[] = {1, 2, 4, 8, 16};
constexpr int videoRates[] = {1000, 1500, 2500, 4000, 6000};
constexpr int audioRates[] = {96, 128, 160, 192, 256, 320};

std::string kb(std::size_t bytes)
{
    char t[32];
    if (bytes >= (1u << 20)) std::snprintf(t, sizeof t, "%.2f MB", static_cast<double>(bytes) / (1 << 20));
    else std::snprintf(t, sizeof t, "%.0f kB", static_cast<double>(bytes) / 1024.0);
    return t;
}
}  // namespace

Network::Network(Engine& e, Prefs& p, Transport& t, VideoCapture& g)
    : engine(e), prefs(p), transport(t), grabber(g),
      loops([&e](MasterTap* tap) { e.setMasterTap(0, tap); }, e.transportLine()),
      stream([&e](MasterTap* tap) { e.setMasterTap(1, tap); }, g),
      lan([&e](MasterTap* tap) { e.setMasterTap(3, tap); })
{
    loadPrefs();
}

void Network::loadPrefs()
{
    loops.setBars(std::atoi(prefs.get("loop.bars", "4").c_str()));
    loops.setOn(prefs.get("loop.record", "1") == "1");
    if (prefs.get("net.on") == "1") connectFromPrefs();
    else net.disconnect();
    lan.stop();   // frame() starts it again
    lanAgain = {};
}

void Network::connectFromPrefs()
{
    NetClient::Settings s;
    s.host = prefs.get("net.host");
    s.port = std::atoi(prefs.get("net.port", "7700").c_str());
    s.user = prefs.get("net.user");
    s.password = prefs.get("net.password");
    net.connect(s);
}

bool Network::following() const
{
    const NetClient::Status s = net.status();
    return s.state == NetClient::State::online && !s.leader;
}

bool Network::uploadLast()
{
    const std::shared_ptr<const LoopRecorder::Loop> loop = loops.last();
    if (!loop || !net.online()) return false;
    nlohmann::json meta = {{"bpm", std::round(loop->bpm * 100.0) / 100.0}, {"bars", loop->bars}, {"rate", loop->rate},
                           {"frames", loop->frames}, {"seconds", loop->seconds()}, {"loop", loop->index}, {"format", "flac 24-bit stereo"}};
    // the bytes shared with the loop, not copied
    net.upload(std::shared_ptr<const std::vector<std::uint8_t>>(loop, &loop->flac), "", meta.dump());
    return true;
}

void Network::frame()
{
    if (prefs.get("lan.on") == "1" && !lan.running() && !prefs.get("lan.to").empty() && std::chrono::steady_clock::now() >= lanAgain) {
        lan.start(prefs.get("lan.to"));
        lanAgain = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    }
    handleMessages();
    if (!net.online()) broadcast = Broadcast{};   // the server's word on it is gone with the server
    if (feeding && (!stream.running() || !net.online())) {   // the feed ended, or the server went
        if (stream.running()) stream.stop();
        feeding = false;
    }
    // TWONK_STREAM_AUTOSTART=1: live with the saved settings as soon as the engine runs (testing without the screen)
    static bool autostarted = false;
    if (!autostarted && engine.isRunning() && std::getenv("TWONK_STREAM_AUTOSTART")) {
        autostarted = true;
        startStream();
    }
    const NetClient::Status st = net.status();
    const auto now = std::chrono::steady_clock::now();
    if (st.state != NetClient::State::online || !engine.isRunning()) {
        haveLine = false;
        sentTick = -1.0;
        return;
    }
    if (st.leader) {   // our line out: on any change, and once a second
        const TransportLine::Snapshot s = transport.snapshot();
        const bool playing = transport.isPlaying();
        if (playing != sentPlaying || s.bpm != sentBpm || s.anchorTick != sentTick || s.anchorFrame != sentFrame ||
            now - sentAt > std::chrono::seconds(1)) {
            net.sendLine(playing, s.bpm, s.anchorTick, engine.heardAt(static_cast<double>(s.anchorFrame)));
            sentPlaying = playing;
            sentBpm = s.bpm;
            sentTick = s.anchorTick;
            sentFrame = s.anchorFrame;
            sentAt = now;
        }
        haveLine = false;
    } else {   // the leader's line in
        NetClient::Line l;
        if (net.newLine(l, lineSerial)) {
            lineSerial = l.serial;
            lastLine = l;
            haveLine = true;
            if (!l.playing) {
                if (transport.state() != Transport::State::stopped) transport.stop();
            } else {
                const auto frameOf = static_cast<std::int64_t>(std::llround(engine.frameHeardAt(l.at)));
                if (!transport.isPlaying()) transport.playAt(frameOf, l.tick, l.bpm);
                else syncErrorMs = transport.align(frameOf, l.tick, l.bpm) * 1000.0;
            }
        } else if (haveLine && transport.isPlaying() != lastLine.playing) {   // pressed here: the leader's way again
            if (!lastLine.playing) transport.stop();
            else transport.playAt(static_cast<std::int64_t>(std::llround(engine.frameHeardAt(lastLine.at))), lastLine.tick, lastLine.bpm);
        }
    }
    // every loop up as it is finished, when asked
    const LoopRecorder::Status ls = loops.status();
    if (ls.loopsDone != loopsSeen) {
        loopsSeen = ls.loopsDone;
        if (prefs.get("net.autoupload") == "1") uploadLast();
    }
}

void Network::field(ImVec2& at, float width, const char* label, const std::string& key, bool secret, const char* hint)
{
    const float rowH = Theme::px(40.0f), labelW = Theme::px(150.0f);
    widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), label, Theme::px(14.0f), Theme::ink(Theme::labelAlpha));
    std::string v = prefs.get(key);
    std::string shown = v.empty() ? hint : secret ? std::string(std::min<std::size_t>(v.size(), 12), '*') : v;
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    ImGui::PushID(key.c_str());
    if (widgets::button("field", shown.c_str(), ImVec2(width - labelW, rowH), editing == key)) {
        editing = key;
        editText = secret ? "" : v;
        editSecret = secret;
    }
    ImGui::PopID();
    at.y += rowH + Theme::px(6.0f);
}

void Network::drawKeyboard(ImVec2 pos, ImVec2 size)
{
    // the setting being typed: the keyboard, SAVE / CANCEL beside it
    const float kw = std::min(size.x - Theme::px(180.0f), Theme::px(620.0f)), kh = std::min(size.y, Theme::px(330.0f));
    std::string title = "TYPE  " + editing;
    if (editSecret) title += "   (" + std::to_string(editText.size()) + " characters)";
    widgets::textLeft(pos, ImVec2(pos.x + size.x, pos.y + Theme::px(24.0f)), title.c_str(), Theme::px(14.0f), Theme::ink(Theme::textAlpha));
    const ImVec2 kp(pos.x, pos.y + Theme::px(30.0f));
    int done = 0;   // ENTER, ESC
    if (editSecret) {   // what is typed is not shown: the keyboard types into a copy
        std::string shadow(editText.size(), '*');
        const std::string before = shadow;
        done = widgets::textKeyboard(kp, ImVec2(kw, kh), shadow);
        if (shadow.size() < before.size()) editText.resize(shadow.size());
        else if (shadow.size() > before.size()) editText += shadow.substr(before.size());
    } else {
        done = widgets::textKeyboard(kp, ImVec2(kw, kh), editText);
    }
    const float bx = kp.x + kw + Theme::px(16.0f), bw = Theme::px(150.0f), bh = Theme::px(44.0f);
    ImGui::SetCursorScreenPos(ImVec2(bx, kp.y));
    if (widgets::button("ksave", "SAVE", ImVec2(bw, bh), true) || done > 0) {
        prefs.set(editing, editText);
        if (editing.rfind("net.", 0) == 0 && prefs.get("net.on") == "1") connectFromPrefs();   // a changed login: again
        if (editing == "lan.to") lan.stop(), lanAgain = {};
        editing.clear();
    }
    ImGui::SetCursorScreenPos(ImVec2(bx, kp.y + bh + Theme::px(8.0f)));
    if (widgets::button("kcancel", "CANCEL", ImVec2(bw, bh)) || done < 0) editing.clear();
}

float Network::drawServer(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    const float rowH = Theme::px(40.0f), gap = Theme::px(6.0f), labelW = Theme::px(150.0f);
    const ImU32 label = Theme::ink(Theme::labelAlpha), ink = Theme::ink(Theme::textAlpha);
    widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(24.0f)), "LOOP SERVER", Theme::px(16.0f), ink);
    at.y += Theme::px(30.0f);
    field(at, width, "ADDRESS", "net.host", false, "(tap to set: name or IP)");
    field(at, width, "PORT", "net.port", false, "7700");
    field(at, width, "USER", "net.user", false, "(tap to set)");
    field(at, width, "PASSWORD", "net.password", true, "(tap to set)");
    const NetClient::Status st = net.status();
    const bool on = prefs.get("net.on") == "1";
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (widgets::button("connect", on ? "DISCONNECT" : "CONNECT", ImVec2(Theme::px(200.0f), rowH), on)) {
        prefs.set("net.on", on ? "0" : "1");
        if (on) net.disconnect(); else connectFromPrefs();
    }
    at.y += rowH + gap;
    static const char* states[] = {"OFF", "CONNECTING", "LOGGING IN", "ONLINE", "NOT CONNECTED"};
    char line[160];
    std::snprintf(line, sizeof line, "%s%s", states[static_cast<int>(st.state)],
                  st.state == NetClient::State::online ? (st.leader ? "  -  LEADING THE SYNC" : ("  -  FOLLOWING " + st.leaderName).c_str()) : "");
    widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(22.0f)), line, Theme::px(14.0f), ink);
    at.y += Theme::px(24.0f);
    if (st.state == NetClient::State::online) {
        std::string users;
        for (const std::string& u : st.users) users += (users.empty() ? "" : ", ") + u;
        std::snprintf(line, sizeof line, "ROUND TRIP %.1f ms%s   ON: %s", st.rttMs,
                      st.leader ? "" : ("   SYNC " + std::to_string(static_cast<int>(std::lround(syncErrorMs))) + " ms").c_str(), users.c_str());
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(12.0f), label);
        at.y += Theme::px(22.0f);
    }
    if (!st.message.empty() && st.state != NetClient::State::online) {
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), st.message.c_str(), Theme::px(12.0f), label);
        at.y += Theme::px(22.0f);
    }
    at.y += Theme::px(14.0f);

    // the loop: recorded, its length, uploaded
    widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(24.0f)), "LOOP", Theme::px(16.0f), ink);
    at.y += Theme::px(30.0f);
    const bool rec = loops.isOn();
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (widgets::button("record", rec ? "RECORDING LOOPS" : "RECORD LOOPS", ImVec2(Theme::px(200.0f), rowH), rec)) {
        loops.setOn(!rec);
        prefs.set("loop.record", rec ? "0" : "1");
    }
    int bi = 2;
    for (int i = 0; i < 5; ++i) if (barChoices[i] == loops.bars()) bi = i;
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW + Theme::px(208.0f), at.y));
    if (widgets::choice("bars", "LOOP  ->  LENGTH", bi, 5, [](int i) { return std::to_string(barChoices[i]) + (barChoices[i] == 1 ? " BAR" : " BARS"); },
                        ImVec2(Theme::px(160.0f), rowH))) {
        loops.setBars(barChoices[bi]);
        prefs.set("loop.bars", std::to_string(barChoices[bi]));
    }
    at.y += rowH + gap;
    const LoopRecorder::Status ls = loops.status();
    {   // where the loop being recorded has got to
        const ImVec2 b0(at.x + labelW, at.y), b1(at.x + width, at.y + Theme::px(14.0f));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(b0, b1, Theme::ink(0.08f), Theme::px(4.0f));
        if (ls.recording) dl->AddRectFilled(b0, ImVec2(b0.x + (b1.x - b0.x) * static_cast<float>(ls.progress), b1.y), Theme::accent(1.0f), Theme::px(4.0f));
        at.y += Theme::px(20.0f);
        std::snprintf(line, sizeof line, "%s", !rec ? "NOT RECORDING" : ls.recording ? ("RECORDING   " + kb(ls.bytesSoFar) + " SO FAR").c_str() : "WAITING FOR THE TRANSPORT");
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(12.0f), label);
        at.y += Theme::px(22.0f);
    }
    const auto last = loops.last();
    if (last) {
        std::snprintf(line, sizeof line, "LAST WHOLE LOOP: %d BARS AT %.1f BPM, %.2f s, %s FLAC (%.1f : 1)", last->bars, last->bpm, last->seconds(),
                      kb(last->flac.size()).c_str(), last->ratio());
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(12.0f), ink);
        at.y += Theme::px(24.0f);
    }
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (widgets::button("upload", "UPLOAD LAST LOOP", ImVec2(Theme::px(200.0f), rowH), false, !last || st.state != NetClient::State::online)) uploadLast();
    const bool autoUp = prefs.get("net.autoupload") == "1";
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW + Theme::px(208.0f), at.y));
    if (widgets::button("auto", "UPLOAD EVERY LOOP", ImVec2(Theme::px(200.0f), rowH), autoUp)) prefs.set("net.autoupload", autoUp ? "0" : "1");
    at.y += rowH + gap;
    if (st.uploadTotal > 0 && st.uploadSent < st.uploadTotal) {
        std::snprintf(line, sizeof line, "UPLOADING  %s / %s", kb(st.uploadSent).c_str(), kb(st.uploadTotal).c_str());
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(12.0f), label);
        at.y += Theme::px(22.0f);
    }
    return at.y;
}

void Network::drawLan(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    const float rowH = Theme::px(40.0f), gap = Theme::px(6.0f), labelW = Theme::px(150.0f);
    const ImU32 label = Theme::ink(Theme::labelAlpha), ink = Theme::ink(Theme::textAlpha);
    widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(24.0f)), "LAN AUDIO", Theme::px(16.0f), ink);
    at.y += Theme::px(30.0f);
    field(at, width, "TO COMPUTER", "lan.to", false, "(tap to set: its address, as 192.168.1.5)");
    const bool on = prefs.get("lan.on") == "1";
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (widgets::button("lansend", on ? "STOP SENDING" : "SEND THE MASTER", ImVec2(Theme::px(200.0f), rowH), on, !on && prefs.get("lan.to").empty())) {
        prefs.set("lan.on", on ? "0" : "1");
        lan.stop();
        lanAgain = {};
    }
    at.y += rowH + gap;
    const LanAudio::Status s = lan.status();
    char line[200];
    if (!on) std::snprintf(line, sizeof line, "OFF   -   24 BITS, UNCOMPRESSED, FOR A COMPUTER ON THIS NETWORK");
    else if (!s.running) std::snprintf(line, sizeof line, "NOT SENDING: %s", s.error.c_str());
    else if (s.rate == 0) std::snprintf(line, sizeof line, "WAITING FOR THE SOUND");
    else std::snprintf(line, sizeof line, "SENDING TO %s   %.1f KHZ   %.1f MBIT/S%s", s.to.c_str(), s.rate / 1000.0, s.kbps / 1000.0, s.lost ? ("   " + std::to_string(s.lost) + " LOST").c_str() : "");
    widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(13.0f), on ? ink : label);
    at.y += Theme::px(22.0f);
    if (on && s.running && !s.heard)
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), "NOTHING LISTENS THERE YET: START listen.sh ON THAT COMPUTER", Theme::px(12.0f), label);
}

namespace {
const char* const defaultRelay = "192.168.41.1:7710";   ///< the build host, on the core's own link
}

void Network::drawStream(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    const float rowH = Theme::px(40.0f), gap = Theme::px(6.0f), labelW = Theme::px(150.0f);
    const ImU32 label = Theme::ink(Theme::labelAlpha), ink = Theme::ink(Theme::textAlpha);
    widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(24.0f)), "LIVE STREAM", Theme::px(16.0f), ink);
    at.y += Theme::px(30.0f);
    const auto& list = Streamer::services();
    int svc = std::clamp(std::atoi(prefs.get("stream.service", "0").c_str()), 0, static_cast<int>(list.size()) - 1);
    widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), "SERVICE", Theme::px(14.0f), label);
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (widgets::choice("service", "STREAM  ->  SERVICE", svc, static_cast<int>(list.size()), [&list](int i) { return std::string(list[static_cast<std::size_t>(i)].name); },
                        ImVec2(width - labelW, rowH)))
        prefs.set("stream.service", std::to_string(svc));
    at.y += rowH + gap;
    const Streamer::Service& s = list[static_cast<std::size_t>(svc)];
    const std::string n = std::to_string(svc);
    if (prefs.get("stream.url." + n).empty()) prefs.set("stream.url." + n, s.url);
    field(at, width, "URL", "stream.url." + n, false, s.url);
    if (s.video) field(at, width, "STREAM KEY", "stream.key." + n, true, "(tap to paste or type)");
    widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(34.0f)), s.note, Theme::px(11.0f), label);
    at.y += Theme::px(38.0f);
    // where the encoding is done: here, or the build host (the core sends it the picture and sound as they are)
    const bool viaHost = prefs.get("stream.relay.on") == "1";
    widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), "ENCODE ON", Theme::px(14.0f), label);
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (widgets::button("encodehere", "THE CORE", ImVec2(Theme::px(200.0f), rowH), !viaHost)) prefs.set("stream.relay.on", "");
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW + Theme::px(208.0f), at.y));
    if (widgets::button("encodehost", "THE BUILD HOST", ImVec2(Theme::px(180.0f), rowH), viaHost)) prefs.set("stream.relay.on", "1");
    at.y += rowH + gap;
    if (viaHost) {
        const bool session = sessionMode();
        widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), "STREAM", Theme::px(14.0f), label);
        ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
        if (widgets::button("whatcore", "THIS CORE", ImVec2(Theme::px(200.0f), rowH), !session)) prefs.set("stream.what", "");
        ImGui::SetCursorScreenPos(ImVec2(at.x + labelW + Theme::px(208.0f), at.y));
        if (widgets::button("whatsession", "THE SESSION", ImVec2(Theme::px(180.0f), rowH), session)) prefs.set("stream.what", "session");
        at.y += rowH + gap;
        if (!session) field(at, width, "BUILD HOST", "stream.relay", false, defaultRelay);
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(34.0f)),
                          session ? "The server (on the left) mixes the sound of every core online, lined up in time, with this core's picture"
                                  : "The server there encodes; the core sends the grabber's frames and the sound unencoded (~170 Mbit/s)",
                          Theme::px(11.0f), label);
        at.y += Theme::px(38.0f);
    }
    if (s.video) {
        const bool video = prefs.get("stream.video", "1") == "1", hw = prefs.get("stream.hw", "1") == "1";
        ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
        if (widgets::button("video", video ? "VJ PICTURE + SOUND" : "SOUND ONLY", ImVec2(Theme::px(200.0f), rowH), video)) prefs.set("stream.video", video ? "0" : "1");
        ImGui::SetCursorScreenPos(ImVec2(at.x + labelW + Theme::px(208.0f), at.y));
        if (widgets::button("hw", hw ? (viaHost ? "HOST GPU (NVENC)" : "PI H.264 ENCODER") : (viaHost ? "HOST X264" : "X264 (CPU)"), ImVec2(Theme::px(180.0f), rowH), hw)) prefs.set("stream.hw", hw ? "0" : "1");
        at.y += rowH + gap;
        int vi = 2;
        for (int i = 0; i < 5; ++i) if (std::to_string(videoRates[i]) == prefs.get("stream.vkbps", "2500")) vi = i;
        ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
        if (widgets::choice("vkbps", "VIDEO  ->  BITRATE", vi, 5, [](int i) { return std::to_string(videoRates[i]) + " kbit/s"; }, ImVec2(Theme::px(200.0f), rowH)))
            prefs.set("stream.vkbps", std::to_string(videoRates[vi]));
    }
    int ai = 2;
    for (int i = 0; i < 6; ++i) if (std::to_string(audioRates[i]) == prefs.get("stream.akbps", "160")) ai = i;
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW + (s.video ? Theme::px(208.0f) : 0.0f), at.y));
    if (widgets::choice("akbps", "AUDIO  ->  BITRATE", ai, 6, [](int i) { return std::to_string(audioRates[i]) + " kbit/s"; }, ImVec2(Theme::px(180.0f), rowH)))
        prefs.set("stream.akbps", std::to_string(audioRates[ai]));
    at.y += rowH + gap;
    // the picture it would send
    if (s.video) {
        const VideoCapture::Status g = grabber.status();
        std::string gs = g.open ? "VJ PICTURE: " + g.card + "  " + g.format : "VJ PICTURE: no grabber - black frames (" + (g.error.empty() ? std::string("not started") : g.error) + ")";
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), gs.c_str(), Theme::px(12.0f), label);
        at.y += Theme::px(24.0f);
    }
    const Streamer::Status ss = stream.status();
    char line[200];
    if (sessionMode()) {
        const bool online = net.online();
        ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
        if (widgets::button("golive", broadcast.live ? "STOP SESSION STREAM" : "GO LIVE: SESSION", ImVec2(Theme::px(240.0f), rowH), broadcast.live, !online && !broadcast.live)) {
            if (broadcast.live) stopStream(); else startStream();
        }
        at.y += rowH + gap;
        if (!online) std::snprintf(line, sizeof line, "CONNECT TO THE SERVER (LEFT) TO STREAM THE SESSION");
        else if (broadcast.live) {
            const int sec = static_cast<int>(broadcast.seconds);
            std::snprintf(line, sizeof line, "SESSION LIVE (%s) %d:%02d:%02d   %d CORE%s   %.0f fps   %.0f kbit/s   speed %.2fx", broadcast.by.c_str(), sec / 3600, sec / 60 % 60,
                          sec % 60, broadcast.feeds, broadcast.feeds == 1 ? "" : "S", broadcast.fps, broadcast.kbps, broadcast.speed);
        } else std::snprintf(line, sizeof line, "SESSION NOT LIVE");
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(13.0f), ink);
        at.y += Theme::px(22.0f);
        const std::string& said = !sessionMessage.empty() && !broadcast.live ? sessionMessage : broadcast.message;
        if (!said.empty()) {
            widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), said.c_str(), Theme::px(12.0f), label);
            at.y += Theme::px(22.0f);
        }
        std::snprintf(line, sizeof line, "THIS CORE: %s", feeding && ss.running ? "SENDING TO THE BUILD HOST" : ("NOT SENDING" + (ss.message.empty() ? std::string() : "  (" + ss.message + ")")).c_str());
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(12.0f), label);
        at.y += Theme::px(22.0f);
        return;
    }
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (widgets::button("golive", ss.running ? "STOP STREAM" : "GO LIVE", ImVec2(Theme::px(200.0f), rowH), ss.running)) {
        if (ss.running) stopStream(); else startStream();
    }
    at.y += rowH + gap;
    if (ss.running) {
        const int sec = static_cast<int>(ss.seconds);
        std::snprintf(line, sizeof line, "LIVE %d:%02d:%02d   %.0f fps   %.0f kbit/s   speed %.2fx%s", sec / 3600, sec / 60 % 60, sec % 60, ss.fps, ss.kbps, ss.speed,
                      ss.droppedAudio ? ("   " + std::to_string(ss.droppedAudio) + " audio blocks dropped").c_str() : "");
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), line, Theme::px(13.0f), ink);
        at.y += Theme::px(22.0f);
    }
    if (!ss.message.empty()) {
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(20.0f)), ss.message.c_str(), Theme::px(12.0f), label);
        at.y += Theme::px(22.0f);
    }
}

bool Network::sessionMode() const { return prefs.get("stream.relay.on") == "1" && prefs.get("stream.what") == "session"; }

std::string Network::streamTarget(std::string& why) const
{
    const auto& list = Streamer::services();
    const int svc = std::clamp(std::atoi(prefs.get("stream.service", "0").c_str()), 0, static_cast<int>(list.size()) - 1);
    const std::string n = std::to_string(svc);
    std::string url = prefs.get("stream.url." + n);
    if (url.empty()) url = list[static_cast<std::size_t>(svc)].url;
    if (url.find("HOST") != std::string::npos) { why = "set the server in the URL (HOST)"; return {}; }
    const std::string key = prefs.get("stream.key." + n);
    if (!key.empty()) url += (url.back() == '/' ? "" : "/") + key;
    return url;
}

void Network::handleMessages()
{
    std::string text;
    while (net.nextMessage(text)) {
        const nlohmann::json m = nlohmann::json::parse(text, nullptr, false);
        if (!m.is_object()) continue;
        const std::string type = m.value("type", "");
        if (type == "feed") {   // send our sound (and picture, if asked) to the session broadcast
            Streamer::Settings s;
            s.relay = prefs.get("net.host") + ":" + std::to_string(m.value("port", 7710));
            s.token = m.value("token", "");
            s.video = m.value("video", false);
            s.rate = static_cast<int>(engine.sampleRate());
            s.clock = [this] { return net.serverNow(); };
            feeding = stream.start(s);
        } else if (type == "feed-stop") {
            if (feeding) stream.stop();
            feeding = false;
        } else if (type == "broadcast") {
            broadcast.live = m.value("live", false);
            broadcast.by = m.value("by", "");
            broadcast.message = m.value("message", "");
            broadcast.fps = m.value("fps", 0.0);
            broadcast.kbps = m.value("kbps", 0.0);
            broadcast.speed = m.value("speed", 0.0);
            broadcast.seconds = m.value("seconds", 0.0);
            broadcast.feeds = m.value("feeds", 0);
            if (broadcast.live) sessionMessage.clear();
        }
    }
}

void Network::stopStream()
{
    if (sessionMode() && broadcast.live) {
        net.send(nlohmann::json{{"type", "broadcast-stop"}}.dump());
        return;
    }
    stream.stop();
    feeding = false;
}

void Network::startStream()
{
    if (sessionMode()) {   // the server streams the session: it asks every core for its sound
        std::string why;
        const std::string target = streamTarget(why);
        if (target.empty()) { sessionMessage = why; return; }
        if (!net.online()) { sessionMessage = "not connected to the server"; return; }
        const auto& list = Streamer::services();
        const int svc = std::clamp(std::atoi(prefs.get("stream.service", "0").c_str()), 0, static_cast<int>(list.size()) - 1);
        const bool video = list[static_cast<std::size_t>(svc)].video && prefs.get("stream.video", "1") == "1";
        net.send(nlohmann::json{{"type", "broadcast"}, {"url", target}, {"video", video},
                                {"vkbps", std::atoi(prefs.get("stream.vkbps", "2500").c_str())}, {"akbps", std::atoi(prefs.get("stream.akbps", "160").c_str())},
                                {"encoder", prefs.get("stream.hw", "1") == "1" ? "gpu" : "cpu"}}.dump());
        sessionMessage = "asked the server";
        return;
    }
    if (feeding) { stream.stop(); feeding = false; }
    Streamer::Settings s;
    s.service = std::atoi(prefs.get("stream.service", "0").c_str());
    const std::string n = std::to_string(s.service);
    s.url = prefs.get("stream.url." + n);
    s.key = prefs.get("stream.key." + n);
    s.video = prefs.get("stream.video", "1") == "1";
    s.hardware = prefs.get("stream.hw", "1") == "1";
    s.videoKbps = std::atoi(prefs.get("stream.vkbps", "2500").c_str());
    s.audioKbps = std::atoi(prefs.get("stream.akbps", "160").c_str());
    s.rate = static_cast<int>(engine.sampleRate());
    if (prefs.get("stream.relay.on") == "1") {
        s.relay = prefs.get("stream.relay");
        if (s.relay.empty()) s.relay = defaultRelay;
    }
    stream.start(s);
}

void Network::drawAlert(ImVec2 pos, ImVec2 size)
{
    const NetClient::Status st = net.status();
    if (st.alerts != alertSeen && !st.report.empty()) {
        alertSeen = st.alerts;
        alertText = st.report;
        alertOpen = true;
    }
    if (!alertOpen) return;

    // its own child window, submitted last, so it sits over every view and takes the presses
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("netalert", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 190));

    ImFont* font = ImGui::GetFont();
    const float textSize = Theme::px(17.0f), pad = Theme::px(24.0f), lineGap = Theme::px(6.0f);
    const float boxW = std::min(size.x - Theme::px(80.0f), Theme::px(1100.0f));
    const float keyW = Theme::px(190.0f), valueW = boxW - 2.0f * pad - keyW;
    // the report's lines: "WHAT: detail", the detail wrapped beside its name
    struct Row { std::string key, value; float high; };
    std::vector<Row> rows;
    float bodyH = 0.0f;
    std::size_t start = 0;
    while (start <= alertText.size()) {
        std::size_t end = alertText.find('\n', start);
        if (end == std::string::npos) end = alertText.size();
        const std::string lineText = alertText.substr(start, end - start);
        start = end + 1;
        if (lineText.empty()) continue;
        const std::size_t colon = lineText.find(": ");
        Row r;
        if (colon != std::string::npos) { r.key = lineText.substr(0, colon); r.value = lineText.substr(colon + 2); }
        else r.value = lineText;
        r.high = font->CalcTextSizeA(textSize, FLT_MAX, valueW, r.value.c_str()).y;
        bodyH += r.high + lineGap;
        rows.push_back(std::move(r));
    }
    const float titleH = Theme::px(44.0f), buttonH = Theme::px(56.0f);
    const float boxH = std::min(size.y - Theme::px(40.0f), titleH + bodyH + buttonH + 3.0f * pad);
    const ImVec2 b0(pos.x + (size.x - boxW) * 0.5f, pos.y + (size.y - boxH) * 0.5f), b1(b0.x + boxW, b0.y + boxH);
    dl->AddRectFilled(b0, b1, Theme::background(), Theme::px(8.0f));
    dl->AddRect(b0, b1, IM_COL32(255, 80, 80, 255), Theme::px(8.0f), Theme::px(2.0f));

    float y = b0.y + pad;
    widgets::textLeft(ImVec2(b0.x + pad, y), ImVec2(b1.x - pad, y + titleH), "LOGIN FAILED", Theme::px(26.0f), IM_COL32(255, 90, 90, 255));
    y += titleH + Theme::px(8.0f);
    dl->PushClipRect(ImVec2(b0.x, y), ImVec2(b1.x, b1.y - buttonH - pad), true);
    for (const Row& r : rows) {
        if (!r.key.empty())
            dl->AddText(font, textSize, ImVec2(b0.x + pad, y), Theme::accent(1.0f), r.key.c_str());
        dl->AddText(font, textSize, ImVec2(b0.x + pad + keyW, y), Theme::ink(Theme::textAlpha), r.value.c_str(), nullptr, valueW);
        y += r.high + lineGap;
    }
    dl->PopClipRect();

    const float buttonW = Theme::px(180.0f);
    ImGui::SetCursorScreenPos(ImVec2(b1.x - pad - buttonW, b1.y - pad - buttonH));
    if (widgets::button("alertok", "OK", ImVec2(buttonW, buttonH), true)) alertOpen = false;
    ImGui::SetCursorScreenPos(ImVec2(b1.x - pad - 2.0f * buttonW - Theme::px(10.0f), b1.y - pad - buttonH));
    if (widgets::button("alertretry", "RETRY", ImVec2(buttonW, buttonH))) {
        alertOpen = false;
        prefs.set("net.on", "1");
        connectFromPrefs();
    }
    ImGui::EndChild();
}

void Network::draw(ImVec2 pos, ImVec2 size)
{
    if (!editing.empty()) {   // typing a setting takes the page
        drawKeyboard(pos, size);
        return;
    }
    const float gap = Theme::px(30.0f);
    const float colW = std::min(Theme::px(760.0f), (size.x - gap) * 0.5f);
    drawLan(ImVec2(pos.x, drawServer(pos, colW) + Theme::px(14.0f)), colW);
    drawStream(ImVec2(pos.x + colW + gap, pos.y), colW);
}
