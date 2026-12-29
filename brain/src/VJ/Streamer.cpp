#include "Streamer.hpp"

#include "VideoCapture.hpp"
#include "json.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/// @file Streamer.cpp
/// @brief ffmpeg and its pipes, or the relay's connection, and the threads that feed them.

extern char** environ;

namespace {
double steadyNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/// @brief All of @p n bytes to @p fd, or false (the reader went).
bool writeAll(int fd, const void* data, std::size_t n)
{
    const auto* p = static_cast<const std::uint8_t*>(data);
    while (n > 0) {
        const ssize_t w = ::write(fd, p, n);
        if (w < 0) { if (errno == EINTR) continue; return false; }
        p += w;
        n -= static_cast<std::size_t>(w);
    }
    return true;
}

/// @brief "x=12.3" out of ffmpeg's status line.
double field(const std::string& line, const char* name)
{
    const std::size_t at = line.rfind(name);
    if (at == std::string::npos) return -1.0;
    std::size_t i = at + std::strlen(name);
    while (i < line.size() && line[i] == ' ') ++i;
    return std::atof(line.c_str() + i);
}
}  // namespace

const std::vector<Streamer::Service>& Streamer::services()
{
    static const std::vector<Service> list = {
        {"YOUTUBE", "rtmp://a.rtmp.youtube.com/live2", true,
         "YouTube Studio > Go live > Stream: paste the stream key (RTMPS: the lock in Stream URL). Watch on your channel's live page."},
        {"TWITCH", "rtmp://live.twitch.tv/app", true, "Creator Dashboard > Settings > Stream: the primary stream key. Watch at twitch.tv/<you>."},
        {"KICK", "rtmps://HOST/app", true, "Kick Dashboard > Settings > Stream key: paste the Stream URL and the key."},
        {"FACEBOOK", "rtmps://live-api-s.facebook.com:443/rtmp", true, "Live Producer > Streaming software: the stream key."},
        {"MEDIAMTX (OWN, REALTIME)", "rtmp://HOST:1935/twonk", true,
         "Your own MediaMTX: browsers watch in under a second over WebRTC at http://HOST:8889/twonk. No key needed."},
        {"OWNCAST (OWN)", "rtmp://HOST:1935/live", true, "Your own Owncast: the stream key from its admin page. Watch at http://HOST:8080."},
        {"ICECAST (SOUND ONLY)", "icecast://source:PASSWORD@HOST:8000/twonk.ogg", false,
         "Ogg Opus to an Icecast server: listen at http://HOST:8000/twonk.ogg in any player."},
        {"CUSTOM RTMP / SRT", "rtmp://HOST/app", true, "Any RTMP(S) or srt:// ingest URL; the key is appended after a '/'."},
    };
    return list;
}

Streamer::Streamer(std::function<void(MasterTap*)> a, VideoCapture& g) : attach(std::move(a)), grabber(g)
{
    std::signal(SIGPIPE, SIG_IGN);   // ffmpeg gone: a write fails, it does not end the app
    const char* home = std::getenv("HOME");
    const std::string dir = std::string(home ? home : "/tmp") + "/twonk/";
    audioPipe = dir + "stream-audio.fifo";
    videoPipe = dir + "stream-video.fifo";
}

Streamer::~Streamer() { stop(); }

Streamer::Status Streamer::status() const
{
    std::lock_guard<std::mutex> guard(lock);
    Status s = state;
    s.running = live.load();
    if (s.running) s.seconds = steadyNow() - startedAt;
    s.droppedAudio = tap.droppedBlocks();
    return s;
}

bool Streamer::start(const Settings& s)
{
    stop();
    settings = s;
    if (!s.relay.empty() && !s.token.empty()) return startRelay(std::string(), s.video);   // a session feed
    const Service& svc = services()[static_cast<std::size_t>(std::clamp(s.service, 0, static_cast<int>(services().size()) - 1))];
    const bool video = svc.video && s.video;
    std::string url = s.url.empty() ? svc.url : s.url;
    if (url.find("HOST") != std::string::npos) {
        std::lock_guard<std::mutex> guard(lock);
        state = Status{};
        state.message = "set the server in the URL (HOST)";
        return false;
    }
    std::string target = url;
    if (!s.key.empty()) target += (target.back() == '/' ? "" : "/") + s.key;
    if (!s.relay.empty()) return startRelay(target, video);
    ::unlink(audioPipe.c_str());
    ::unlink(videoPipe.c_str());
    if (::mkfifo(audioPipe.c_str(), 0600) != 0 || (video && ::mkfifo(videoPipe.c_str(), 0600) != 0)) {
        std::lock_guard<std::mutex> guard(lock);
        state = Status{};
        state.message = std::string("cannot make the pipes: ") + std::strerror(errno);
        return false;
    }
    // ffmpeg's arguments
    const std::string size = std::to_string(s.width) + "x" + std::to_string(s.height);
    std::vector<std::string> args = {"ffmpeg", "-hide_banner", "-loglevel", "warning", "-stats", "-nostdin"};
    if (video)
        for (const char* a : {"-thread_queue_size", "512", "-f", "rawvideo", "-pix_fmt", "rgba", "-s"}) args.push_back(a);
    if (video) { args.push_back(size); for (const char* a : {"-framerate", "25", "-i"}) args.push_back(a); args.push_back(videoPipe); }
    for (const char* a : {"-thread_queue_size", "1024", "-f", "s16le", "-ar"}) args.push_back(a);
    args.push_back(std::to_string(s.rate > 0 ? s.rate : 48000));   // the engine's rate; ffmpeg makes 48 kHz of it
    for (const char* a : {"-ac", "2", "-i"}) args.push_back(a);
    args.push_back(audioPipe);
    const std::string vk = std::to_string(s.videoKbps) + "k", ak = std::to_string(s.audioKbps) + "k";
    if (video) {
        for (const char* a : {"-map", "0:v", "-map", "1:a", "-vf", "format=yuv420p"}) args.push_back(a);
        if (s.hardware) for (const char* a : {"-c:v", "h264_v4l2m2m"}) args.push_back(a);
        else for (const char* a : {"-c:v", "libx264", "-preset", "veryfast", "-tune", "zerolatency"}) args.push_back(a);
        for (const std::string& a : {std::string("-b:v"), vk, std::string("-maxrate"), vk, std::string("-bufsize"), std::to_string(s.videoKbps * 2) + "k",
                                     std::string("-g"), std::string("50")})   // a keyframe every 2 s, as the services ask
            args.push_back(a);
        for (const std::string& a : {std::string("-c:a"), std::string("aac"), std::string("-b:a"), ak, std::string("-ar"), std::string("48000"),
                                     std::string("-f"), std::string(url.rfind("srt://", 0) == 0 ? "mpegts" : "flv")})
            args.push_back(a);
    } else {
        for (const std::string& a : {std::string("-c:a"), std::string("libopus"), std::string("-b:a"), ak, std::string("-ar"), std::string("48000"), std::string("-f"), std::string("ogg"),
                                     std::string("-content_type"), std::string("audio/ogg")})
            args.push_back(a);
    }
    args.push_back(target);
    {   // what ran, for the screen - without the key
        std::string shown;
        for (const std::string& a : args) shown += (shown.empty() ? "" : " ") + (a == target && !s.key.empty() ? url + "/<KEY>" : a);
        std::lock_guard<std::mutex> guard(lock);
        state = Status{};
        state.command = shown;
        state.message = "starting";
    }
    // run it, its stderr into a pipe
    int logPipe[2];
    if (::pipe(logPipe) != 0) return false;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, logPipe[1], 2);
    posix_spawn_file_actions_addclose(&actions, logPipe[0]);
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t child = -1;
    const int e = posix_spawnp(&child, "ffmpeg", &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(logPipe[1]);
    if (e != 0) {
        ::close(logPipe[0]);
        std::lock_guard<std::mutex> guard(lock);
        state.message = std::string("cannot run ffmpeg: ") + std::strerror(e);
        return false;
    }
    pid = child;
    quit = false;
    live = true;
    startedAt = steadyNow();
    tap.clear();
    if (attach) attach(&tap);
    if (video && !grabber.running()) grabber.start();
    threads.emplace_back([this, fd = logPipe[0]] { readLog(fd); });
    threads.emplace_back([this] {
        const int fd = ::open(audioPipe.c_str(), O_WRONLY);   // waits for ffmpeg to open its end
        if (fd >= 0) { writeAudio(fd); ::close(fd); }
    });
    if (video)
        threads.emplace_back([this] {
            const int fd = ::open(videoPipe.c_str(), O_WRONLY);
            if (fd >= 0) { writeVideo(fd); ::close(fd); }
        });
    threads.emplace_back([this] { watch(); });
    return true;
}

void Streamer::stop()
{
    if (attach) attach(nullptr);
    quit = true;
    if (sock >= 0) ::shutdown(sock, SHUT_RDWR);   // the relay's threads: out of their reads and writes
    if (pid > 0) {
        ::kill(pid, SIGINT);   // ffmpeg ends the stream cleanly on an interrupt
        // a writer blocked opening a pipe ffmpeg never opened: open the other end to free it
        for (const std::string& p : {audioPipe, videoPipe}) {
            const int fd = ::open(p.c_str(), O_RDONLY | O_NONBLOCK);
            if (fd >= 0) ::close(fd);
        }
    }
    for (std::thread& t : threads)
        if (t.joinable()) t.join();
    threads.clear();
    if (sock >= 0) ::close(sock);
    sock = -1;
    encoder.close();
    grabber.keepYuyv(false);
    pid = -1;
    live = false;
    ::unlink(audioPipe.c_str());
    ::unlink(videoPipe.c_str());
}

void Streamer::watch()
{
    // ffmpeg's end: reaped here; an interrupt that does not end it in 3 s is a kill
    double asked = -1.0;
    while (true) {
        int st = 0;
        const pid_t r = ::waitpid(pid, &st, WNOHANG);
        if (r == pid) {
            live = false;
            std::lock_guard<std::mutex> guard(lock);
            if (!quit) state.message = "ffmpeg stopped (" + (WIFEXITED(st) ? "exit " + std::to_string(WEXITSTATUS(st)) : std::string("signal")) + "): " + state.message;
            else state.message = "stopped";
            quit = true;
            return;
        }
        if (quit) {
            if (asked < 0) asked = steadyNow();
            else if (steadyNow() - asked > 3.0) ::kill(pid, SIGKILL);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

void Streamer::readLog(int fd)
{
    std::string line;
    char buf[1024];
    while (true) {
        const ssize_t r = ::read(fd, buf, sizeof buf);
        if (r <= 0) break;
        for (ssize_t i = 0; i < r; ++i) {
            const char ch = buf[i];
            if (ch != '\r' && ch != '\n') { line += ch; continue; }
            if (line.empty()) continue;
            std::lock_guard<std::mutex> guard(lock);
            if (line.rfind("frame=", 0) == 0 || line.rfind("size=", 0) == 0) {   // the status line
                const double fps = field(line, "fps="), kbps = field(line, "bitrate="), speed = field(line, "speed=");
                if (fps >= 0) state.fps = fps;
                if (kbps >= 0) state.kbps = kbps;
                if (speed >= 0) state.speed = speed;
                state.message = "live";
            } else {
                state.message = line;   // a warning or an error
            }
            line.clear();
        }
    }
    ::close(fd);
}

void Streamer::writeAudio(int fd)
{
    MasterTap::Block b;
    std::vector<float> samples;
    std::vector<std::int16_t> pcm;
    while (!quit) {
        if (!tap.pop(b, samples)) { std::this_thread::sleep_for(std::chrono::milliseconds(3)); continue; }
        pcm.resize(samples.size());
        for (std::size_t i = 0; i < samples.size(); ++i)
            pcm[i] = static_cast<std::int16_t>(std::lround(std::clamp(samples[i], -1.0f, 1.0f) * 32767.0f));
        if (!writeAll(fd, pcm.data(), pcm.size() * sizeof(std::int16_t))) break;
    }
}

void Streamer::writeVideo(int fd)
{
    // 25 frames a second on the clock, whatever the grabber does: its newest, fitted into the
    // stream's size with its shape kept (black bars), or black
    const int w = settings.width, h = settings.height;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h * 4, 0), rgba;
    for (std::size_t i = 3; i < out.size(); i += 4) out[i] = 255;
    std::uint64_t seen = 0;
    int gw = 0, gh = 0;
    double next = steadyNow();
    while (!quit) {
        if (grabber.latest(rgba, gw, gh, seen) && gw > 0 && gh > 0) {
            const double scale = std::min(static_cast<double>(w) / gw, static_cast<double>(h) / gh);
            const int ow = static_cast<int>(gw * scale), oh = static_cast<int>(gh * scale);
            const int x0 = (w - ow) / 2, y0 = (h - oh) / 2;
            for (int y = 0; y < oh; ++y) {
                const int sy = std::min(gh - 1, static_cast<int>(y / scale));
                const std::uint8_t* src = rgba.data() + static_cast<std::size_t>(sy) * gw * 4;
                std::uint8_t* dst = out.data() + (static_cast<std::size_t>(y0 + y) * w + x0) * 4;
                for (int x = 0; x < ow; ++x) {
                    const int sx = std::min(gw - 1, static_cast<int>(x / scale));
                    std::memcpy(dst + x * 4, src + sx * 4, 4);
                }
            }
        }
        if (!writeAll(fd, out.data(), out.size())) break;
        next += 1.0 / 25.0;
        const double wait = next - steadyNow();
        if (wait > 0) std::this_thread::sleep_for(std::chrono::duration<double>(wait));
        else if (wait < -1.0) next = steadyNow();   // far behind (a stall): from now
    }
}

// --- encoded on the build host ---------------------------------------------------------------

void Streamer::fail(const std::string& why)
{
    std::lock_guard<std::mutex> guard(lock);
    state = Status{};
    state.message = why;
}

bool Streamer::startRelay(const std::string& target, bool video)
{
    std::string host = settings.relay, port = "7710";
    if (const std::size_t colon = host.rfind(':'); colon != std::string::npos) {
        port = host.substr(colon + 1);
        host = host.substr(0, colon);
    }
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (::getaddrinfo(host.c_str(), port.c_str(), &hints, &found) != 0 || !found) {
        fail("relay: cannot find " + host);
        return false;
    }
    // connect, two seconds at most (this is the screen's thread)
    int fd = -1;
    std::string why = "relay: nothing at " + host + ":" + port;
    for (addrinfo* a = found; a && fd < 0; a = a->ai_next) {
        fd = ::socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC | SOCK_NONBLOCK, a->ai_protocol);
        if (fd < 0) continue;
        int r = ::connect(fd, a->ai_addr, a->ai_addrlen);
        if (r != 0 && errno == EINPROGRESS) {
            pollfd p{fd, POLLOUT, 0};
            int err = 0;
            socklen_t len = sizeof err;
            r = ::poll(&p, 1, 2000) == 1 && ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0 ? 0 : -1;
            if (r != 0 && err != 0) why = "relay: " + host + ":" + port + ": " + std::strerror(err);
        }
        if (r != 0) { ::close(fd); fd = -1; }
    }
    ::freeaddrinfo(found);
    if (fd < 0) {
        fail(why + " (is server/twonk_relay.py running there?)");
        return false;
    }
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) & ~O_NONBLOCK);
    const int buffer = 4 << 20;   // a few frames in flight
    ::setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &buffer, sizeof buffer);

    // the picture's size: the grabber's (fixed for the stream), PAL until it has one
    const VideoCapture::Status g = grabber.status();
    relayWidth = g.open && g.width > 0 ? g.width : 720;
    relayHeight = g.open && g.height > 0 ? g.height : 576;
    nlohmann::json head = {{"version", 1}, {"audio", {{"rate", 48000}, {"channels", 2}, {"format", "s16le"}}}};
    if (!settings.token.empty()) head["token"] = settings.token;
    else head.update({{"url", target}, {"vkbps", settings.videoKbps}, {"akbps", settings.audioKbps}, {"encoder", settings.hardware ? "gpu" : "cpu"}});
    bool hardware = false;
    if (video) {   // the Pi's encoder, if it opens; else the frames go as they are
        std::string why;
        hardware = encoder.open(relayWidth, relayHeight, 25, relayKbps, why);
        std::printf("stream: %s\n", hardware ? "the picture through the hardware H.264 encoder" : ("no hardware encoder, the picture raw: " + why).c_str());
    }
    head["video"] = video ? nlohmann::json{{"width", relayWidth}, {"height", relayHeight}, {"fps", 25}, {"format", hardware ? "h264" : "yuyv422"}} : nlohmann::json();
    const std::string line = head.dump() + "\n";
    if (!writeAll(fd, line.data(), line.size())) {
        ::close(fd);
        encoder.close();
        fail("relay: " + std::string(std::strerror(errno)));
        return false;
    }
    {
        const std::string shown = !settings.token.empty() ? std::string("the session broadcast")
                                  : settings.key.empty() ? target : target.substr(0, target.size() - settings.key.size()) + "<KEY>";
        std::lock_guard<std::mutex> guard(lock);
        state = Status{};
        state.command = "relay " + host + ":" + port + " -> " + shown;
        state.message = "starting on the build host";
    }
    sock = fd;
    quit = false;
    live = true;
    startedAt = steadyNow();
    tap.clear();
    if (attach) attach(&tap);
    if (video) {
        grabber.keepYuyv(true);
        if (!grabber.running()) grabber.start();
    }
    threads.emplace_back([this] { relayRead(); });
    threads.emplace_back([this] { relayAudio(); });
    if (video) threads.emplace_back([this] { relayVideo(); });
    return true;
}

bool Streamer::sendPacket(char kind, double stamp, const void* data, std::size_t bytes)
{
    const std::size_t total = bytes + sizeof stamp;
    std::uint8_t head[5 + sizeof stamp] = {static_cast<std::uint8_t>(kind), static_cast<std::uint8_t>(total), static_cast<std::uint8_t>(total >> 8),
                                           static_cast<std::uint8_t>(total >> 16), static_cast<std::uint8_t>(total >> 24)};
    std::memcpy(head + 5, &stamp, sizeof stamp);   // little-endian, as the Pi and the host are
    std::lock_guard<std::mutex> guard(sendLock);
    return writeAll(sock, head, sizeof head) && writeAll(sock, data, bytes);
}

void Streamer::relayAudio()
{
    // 48 kHz whatever the engine runs at (linear, between the last frame and this block's), each
    // packet stamped with the server time of its first frame: counted on from an anchor, which is
    // set again when the count and the clock part by more than 30 ms (a drop, the clocks' drift)
    MasterTap::Block b;
    std::vector<float> samples;
    std::vector<std::int16_t> pcm;
    float lastL = 0.0f, lastR = 0.0f;
    double phase = 0.0;   // where the next output frame falls, in input frames after the last one
    double anchor = -1.0;
    std::int64_t counted = 0;
    const auto to16 = [](float v) { return static_cast<std::int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f)); };
    while (!quit) {
        if (!tap.pop(b, samples)) { std::this_thread::sleep_for(std::chrono::milliseconds(3)); continue; }
        const double rate = b.rate > 0 ? b.rate : 48000.0;
        pcm.clear();
        if (b.rate == 48000) {
            pcm.resize(samples.size());
            for (std::size_t i = 0; i < samples.size(); ++i) pcm[i] = to16(samples[i]);
        } else {
            const double step = rate / 48000.0;
            const double n = b.frames;
            while (phase <= n) {   // between input frame floor(phase)-1 and floor(phase); -1 is the last block's
                const double at = phase - 1.0;
                const int i0 = static_cast<int>(std::floor(at));
                const float f = static_cast<float>(at - i0);
                const float l0 = i0 < 0 ? lastL : samples[static_cast<std::size_t>(i0) * 2], r0 = i0 < 0 ? lastR : samples[static_cast<std::size_t>(i0) * 2 + 1];
                const int i1 = std::min(i0 + 1, static_cast<int>(n) - 1);
                const float l1 = samples[static_cast<std::size_t>(i1) * 2], r1 = samples[static_cast<std::size_t>(i1) * 2 + 1];
                pcm.push_back(to16(l0 + (l1 - l0) * f));
                pcm.push_back(to16(r0 + (r1 - r0) * f));
                phase += step;
            }
            phase -= n;
            if (b.frames > 0) lastL = samples[samples.size() - 2], lastR = samples[samples.size() - 1];
        }
        double stamp = -1.0;
        if (settings.clock) {
            const double now = settings.clock();
            stamp = anchor + static_cast<double>(counted) / 48000.0;
            if (anchor < 0.0 || std::fabs(stamp - now) > 0.03) { anchor = now; counted = 0; stamp = now; }
            counted += static_cast<std::int64_t>(pcm.size() / 2);
        }
        if (!pcm.empty() && !sendPacket('A', stamp, pcm.data(), pcm.size() * sizeof(std::int16_t))) break;
    }
}

void Streamer::relayVideo()
{
    // 25 frames a second on the clock: the grabber's newest as it came, the last one again when
    // none is new, black (Y 16, U V 128) while there is none of the stream's size
    const std::size_t bytes = static_cast<std::size_t>(relayWidth) * relayHeight * 2;
    std::vector<std::uint8_t> frame(bytes), got;
    for (std::size_t i = 0; i < bytes; i += 2) frame[i] = 16, frame[i + 1] = 128;
    std::uint64_t seen = 0;
    int gw = 0, gh = 0;
    double next = steadyNow();
    std::vector<std::pair<double, std::vector<std::uint8_t>>> encoded;
    while (!quit) {
        if (grabber.latestYuyv(got, gw, gh, seen) && gw == relayWidth && gh == relayHeight && got.size() == bytes) frame.swap(got);
        const double stamp = settings.clock ? settings.clock() : -1.0;
        if (encoder.isOpen()) {   // into the encoder; out what it has made (the frame just in, mostly)
            encoded.clear();
            if (!encoder.encode(frame.data(), stamp, encoded)) {
                std::lock_guard<std::mutex> guard(lock);
                state.message = "the hardware encoder failed";
                break;
            }
            bool sent = true;
            for (const auto& e : encoded) sent = sent && sendPacket('V', e.first, e.second.data(), e.second.size());
            if (!sent) break;
        } else if (!sendPacket('V', stamp, frame.data(), frame.size())) break;
        next += 1.0 / 25.0;
        const double wait = next - steadyNow();
        if (wait > 0) std::this_thread::sleep_for(std::chrono::duration<double>(wait));
        else if (wait < -1.0) next = steadyNow();   // far behind (a stall): from now
    }
}

void Streamer::relayRead()
{
    // the relay's JSON lines: its ffmpeg's status, and its end
    std::string line;
    char buf[1024];
    while (true) {
        const ssize_t r = ::recv(sock, buf, sizeof buf, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        for (ssize_t i = 0; i < r; ++i) {
            if (buf[i] != '\n') { line += buf[i]; continue; }
            const nlohmann::json msg = nlohmann::json::parse(line, nullptr, false);
            line.clear();
            if (!msg.is_object()) continue;
            std::lock_guard<std::mutex> guard(lock);
            if (msg.value("type", "") == "status") {
                state.fps = msg.value("fps", state.fps);
                state.kbps = msg.value("kbps", state.kbps);
                state.speed = msg.value("speed", state.speed);
            }
            if (msg.contains("message") && msg["message"].is_string()) state.message = "build host: " + msg["message"].get<std::string>();
        }
    }
    std::lock_guard<std::mutex> guard(lock);
    state.message = quit ? std::string("stopped") : "relay closed: " + state.message;
    quit = true;
    live = false;
}
