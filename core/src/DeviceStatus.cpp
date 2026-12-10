#include "DeviceStatus.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/// @brief The first /dev/serial/by-id entry whose name has @p part in it, or "".
std::string serialById(const char* part)
{
    std::string found;
    if (DIR* d = opendir("/dev/serial/by-id")) {
        while (dirent* e = readdir(d))
            if (std::strstr(e->d_name, part)) {
                found = std::string("/dev/serial/by-id/") + e->d_name;
                break;
            }
        closedir(d);
    }
    return found;
}
}  // namespace

DeviceStatus::~DeviceStatus()
{
    running.store(false);
    if (thread.joinable()) thread.join();
}

void DeviceStatus::start()
{
    if (running.exchange(true)) return;
    thread = std::thread([this] { run(); });
}

DeviceStatus::Evolver DeviceStatus::evolver() const
{
    Evolver e;
    e.present = nowMs() - lastLineMs.load(std::memory_order_relaxed) < 3500;
    e.cpu = cpu.load(std::memory_order_relaxed);
    e.cpuMax = cpuMax.load(std::memory_order_relaxed);
    e.psramMb = psram.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < 2; ++i) {
        e.voices[i] = voices[i].load(std::memory_order_relaxed);
        e.codec[i] = codec[i].load(std::memory_order_relaxed);
    }
    return e;
}

void DeviceStatus::parse(const char* line)
{
    // "cpu 3.0% max 3.1%  blocks 12/12  psram 16 MB  audio running"
    float c = 0.0f, m = 0.0f;
    int a = 0, b = 0, p = 0;
    if (std::sscanf(line, "cpu %f%% max %f%% blocks %d/%d psram %d", &c, &m, &a, &b, &p) >= 2) {
        cpu.store(c, std::memory_order_relaxed);
        cpuMax.store(m, std::memory_order_relaxed);
        psram.store(p, std::memory_order_relaxed);
        lastLineMs.store(nowMs(), std::memory_order_relaxed);
        return;
    }
    // "  A: ch 1  codec ok  delay psram1 2.00 s  voices 0  in 0.001  out 0.000  seq stop 1"
    const char* s = line;
    while (*s == ' ') ++s;
    if ((s[0] == 'A' || s[0] == 'B') && s[1] == ':') {
        const std::size_t i = s[0] == 'A' ? 0 : 1;
        if (const char* v = std::strstr(s, "voices ")) voices[i].store(std::atoi(v + 7), std::memory_order_relaxed);
        codec[i].store(std::strstr(s, "codec ok") != nullptr, std::memory_order_relaxed);
    }
}

void DeviceStatus::run()
{
    int fd = -1;
    std::string buf;
    long long lastLook = 0;
    while (running.load()) {
        const long long now = nowMs();
        if (now - lastLook > 1500) {   // the XIAO's port, and the Teensy's when it is not open
            lastLook = now;
            xiao.store(!serialById("Espressif").empty(), std::memory_order_relaxed);
            if (fd < 0) {
                const std::string path = serialById("Evolver")   /* not the groovecan mixer, the other Teensy */;
                if (!path.empty()) {
                    fd = ::open(path.c_str(), O_RDONLY | O_NOCTTY | O_NONBLOCK);
                    if (fd >= 0) {
                        termios t{};
                        if (tcgetattr(fd, &t) == 0) {
                            cfmakeraw(&t);
                            cfsetispeed(&t, B115200);   // anything but 134: that reboots it into its loader
                            cfsetospeed(&t, B115200);
                            tcsetattr(fd, TCSANOW, &t);
                        }
                    }
                }
            }
        }
        if (fd < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            continue;
        }
        pollfd pf{fd, POLLIN, 0};
        if (poll(&pf, 1, 300) <= 0) continue;
        char chunk[512];
        const ssize_t n = ::read(fd, chunk, sizeof chunk);
        if (n <= 0) {   // unplugged (or rebooting into its loader)
            ::close(fd);
            fd = -1;
            buf.clear();
            continue;
        }
        buf.append(chunk, static_cast<std::size_t>(n));
        std::size_t nl;
        while ((nl = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, nl);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            parse(line.c_str());
            buf.erase(0, nl + 1);
        }
        if (buf.size() > 4096) buf.clear();
    }
    if (fd >= 0) ::close(fd);
}
