#include "DeviceStatus.hpp"

#include "RtMidi.h"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

/// @file DeviceStatus.cpp
/// @brief The thread reading the boards' status.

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

DeviceStatus::Prophet DeviceStatus::prophet() const
{
    Prophet p;
    p.present = prophetThere.load(std::memory_order_relaxed);
    p.status = p.present && nowMs() - prophetMs.load(std::memory_order_relaxed) < 4000;
    p.load = prophetLoad.load(std::memory_order_relaxed);
    p.peak = prophetPeak.load(std::memory_order_relaxed);
    p.voices = prophetVoices.load(std::memory_order_relaxed);
    return p;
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
    // the boards that are MIDI only: whether their ports are there, and what the Prophet says
    std::unique_ptr<RtMidiIn> midi;
    std::string prophetPort;    // the one open, "" none
    const auto lookMidi = [&](long long now) {
        try {
            if (!midi) midi = std::make_unique<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk status");
            std::string found;
            unsigned at = 0;
            bool x = false;
            for (unsigned i = 0; i < midi->getPortCount(); ++i) {
                const std::string name = midi->getPortName(i);
                if (name.rfind("prophet VS:", 0) == 0) found = name, at = i;
                if (name.rfind("XIAO Synth:", 0) == 0) x = true;
            }
            xiao.store(x || !serialById("Espressif").empty(), std::memory_order_relaxed);   // (or its bridge, before it had USB MIDI)
            prophetThere.store(!found.empty(), std::memory_order_relaxed);
            // gone, back under another number, or fallen silent (unplugged and back between two looks)
            const long long heard = prophetMs.load(std::memory_order_relaxed);
            const bool stale = !prophetPort.empty() && heard > 0 && now - heard > 4000;
            if (found != prophetPort || stale) {
                midi->closePort();
                prophetPort.clear();
                prophetMs.store(-1000000, std::memory_order_relaxed);
                if (!found.empty()) {
                    midi->openPort(at, "twonk status in");
                    midi->ignoreTypes(false, true, true);   // its status is a SysEx
                    prophetPort = found;
                }
            }
        } catch (const RtMidiError&) {
            midi.reset();
            prophetPort.clear();
        }
    };
    const auto readMidi = [&] {
        if (!midi || prophetPort.empty()) return;
        try {
            std::vector<unsigned char> m;
            Prophet p;
            for (midi->getMessage(&m); !m.empty(); midi->getMessage(&m))
                if (parseProphet(m.data(), m.size(), p)) {
                    prophetLoad.store(p.load, std::memory_order_relaxed);
                    prophetPeak.store(p.peak, std::memory_order_relaxed);
                    prophetVoices.store(p.voices, std::memory_order_relaxed);
                    prophetMs.store(nowMs(), std::memory_order_relaxed);
                }
        } catch (const RtMidiError&) {
        }
    };
    while (running.load()) {
        readMidi();
        const long long now = nowMs();
        if (now - lastLook > 1500) {   // the XIAO's port, and the Teensy's when it is not open
            lastLook = now;
            lookMidi(now);
            if (fd < 0) {
                const std::string path = serialById("Evolver")   /* not the twonk mixer, the other Teensy */;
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
