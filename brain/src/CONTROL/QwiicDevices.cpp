#include "QwiicDevices.hpp"

#include "CONFIG/SystemStats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <unistd.h>

/// @file QwiicDevices.cpp
/// @brief The I2C thread of the thermal camera and the display.

namespace {

constexpr int displayAddress = 0x70;
constexpr int cameraAddresses[] = {0x69, 0x68};   // the Qwiic board's jumper
constexpr auto lookEvery = std::chrono::seconds(2);   // also how long each reading stays on the display

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool transfer(int fd, i2c_msg* msgs, unsigned count)
{
    i2c_rdwr_ioctl_data data{msgs, count};
    for (int tries = 0; tries < 3; ++tries) {   // a transfer is lost now and then: that is not a board unplugged
        if (tries) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (::ioctl(fd, I2C_RDWR, &data) == static_cast<int>(count)) return true;
    }
    return false;
}

bool send(int fd, int address, const std::uint8_t* bytes, std::size_t count)
{
    i2c_msg m{static_cast<__u16>(address), 0, static_cast<__u16>(count), const_cast<std::uint8_t*>(bytes)};
    return transfer(fd, &m, 1);
}

/// Registers in one go with the address they are at, so no other thread's message comes between.
bool readRegisters(int fd, int address, std::uint8_t reg, std::uint8_t* out, std::size_t count)
{
    i2c_msg m[2] = {{static_cast<__u16>(address), 0, 1, &reg},
                    {static_cast<__u16>(address), I2C_M_RD, static_cast<__u16>(count), out}};
    return transfer(fd, m, 2);
}

/// The segments of a character, bit 0 = A: A top, B C the right side, D bottom, E F the left side,
/// G I the middle (left, right), H J K the upper inside (\ | /), L M N the lower inside (/ | \).
unsigned glyph(char c)
{
    constexpr auto on = [](const char* names) {
        unsigned bits = 0;
        for (; *names; ++names) bits |= 1u << (*names - 'A');
        return bits;
    };
    switch (c) {
    case '0': return on("ABCDEF");
    case '1': return on("BCK");
    case '2': return on("ABDEGI");
    case '3': return on("ABCDGI");
    case '4': return on("BCFGI");
    case '5': return on("ACDFGI");
    case '6': return on("ACDEFGI");
    case '7': return on("AKM");
    case '8': return on("ABCDEFGI");
    case '9': return on("ABCFGI");
    case 'C': return on("ADEF");
    case 'M': return on("BCEFHK");
    case '%': return on("CFKL");
    case '*': return on("ABFGI");   // the degree sign
    case '-': return on("GI");
    default: return 0;
    }
}

}  // namespace

std::array<std::uint8_t, 16> QwiicDevices::segments(const std::string& text)
{
    // the board's wiring (SparkFun's): a segment is a common (two bytes of memory each) and, for
    // the digit, a row; A-G on rows 0-3, H-N on rows 4-7, H and I the other way round
    std::array<std::uint8_t, 16> ram{};
    for (std::size_t digit = 0; digit < 4 && digit < text.size(); ++digit) {
        const unsigned bits = glyph(text[digit]);
        for (int s = 0; s < 14; ++s) {
            if (!(bits >> s & 1u)) continue;
            const char name = static_cast<char>('A' + s);
            const int common = name == 'I' ? 0 : name == 'H' ? 1 : s % 7;
            const int row = static_cast<int>(digit) + (s >= 7 ? 4 : 0);
            ram[static_cast<std::size_t>(common * 2)] |= static_cast<std::uint8_t>(1u << row);
        }
    }
    return ram;
}

QwiicDevices::~QwiicDevices() { stop(); }

void QwiicDevices::start()
{
    std::lock_guard<std::mutex> g(lock);
    if (running) return;
    running = true;
    demo = std::getenv("TWONK_THERMAL_DEMO") != nullptr;
    if (demo) cameraThere.store(true);
    thread = std::thread([this] { run(); });
    pthread_setname_np(thread.native_handle(), "i2c-qwiic");
}

void QwiicDevices::stop()
{
    {
        std::lock_guard<std::mutex> g(lock);
        running = false;
    }
    wake.notify_all();
    if (thread.joinable()) thread.join();
}

bool QwiicDevices::picture(Picture& out, std::uint64_t& seen)
{
    wantedAt.store(nowMs(), std::memory_order_relaxed);
    if (!camera()) return false;
    Picture p;
    {
        std::lock_guard<std::mutex> g(pictureLock);
        if (pictures == 0) return false;
        p = last;
        seen = pictures;
    }
    out = ThermalPartials::turned(p, way());
    return true;
}

bool QwiicDevices::findCamera(int fd)
{
    for (const int address : cameraAddresses) {
        // its thermistor first: the real-time clocks that also live at 0x68 have no such reading
        std::uint8_t t[2];
        if (!readRegisters(fd, address, 0x0E, t, 2) || (t[1] & 0xF0) != 0) continue;
        const std::uint8_t normal[] = {0x00, 0x00}, reset[] = {0x01, 0x3F}, tenFps[] = {0x02, 0x00};
        if (!send(fd, address, normal, 2)) continue;
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        if (!send(fd, address, reset, 2) || !send(fd, address, tenFps, 2)) continue;
        std::this_thread::sleep_for(std::chrono::milliseconds(120));   // its first picture
        cameraAt = address;
        std::printf("qwiic: thermal camera (AMG8833) at 0x%02x, itself at %.1f C\n", static_cast<unsigned>(address),
                    static_cast<double>(static_cast<float>((t[1] & 0x07) << 8 | t[0]) * 0.0625f));
        return true;
    }
    return false;
}

bool QwiicDevices::readCamera(int fd)
{
    std::uint8_t raw[128];
    for (std::size_t at = 0; at < sizeof raw; at += 32)
        if (!readRegisters(fd, cameraAt, static_cast<std::uint8_t>(0x80 + at), raw + at, 32)) return false;
    Picture p;
    for (std::size_t i = 0; i < p.size(); ++i) {
        int v = (raw[2 * i + 1] << 8 | raw[2 * i]) & 0x0FFF;   // twelve bits, a quarter of a degree each
        if (v & 0x800) v -= 0x1000;
        p[i] = static_cast<float>(v) * 0.25f;
    }
    std::lock_guard<std::mutex> g(pictureLock);
    last = p;
    ++pictures;
    return true;
}

void QwiicDevices::run()
{
    int fd = demo ? -1 : ::open("/dev/i2c-1", O_RDWR | O_CLOEXEC);
    SystemStats stats;
    auto nextLook = std::chrono::steady_clock::now();
    int page = 0, cameraMissed = 0, displayMissed = 0;   // in a row: a second and more of it and the board has gone
    const auto show = [&](const std::string& text) {
        // set up each time: a display plugged back in starts dark
        const std::uint8_t setup[] = {0x21, 0x81, 0xE0 | 5};   // oscillator on, shown steadily, a third of full brightness
        std::array<std::uint8_t, 17> bytes{};   // from address 0
        const auto ram = segments(text);
        std::copy(ram.begin(), ram.end(), bytes.begin() + 1);
        if (!send(fd, displayAddress, bytes.data(), bytes.size())) return false;
        for (const std::uint8_t& s : setup)
            if (!send(fd, displayAddress, &s, 1)) return false;
        return true;
    };
    std::unique_lock<std::mutex> g(lock);
    while (running) {
        g.unlock();
        const auto now = std::chrono::steady_clock::now();
        if (demo) {   // a hand low on the left and a cooler one high on the right, slowly moving
            const float t = static_cast<float>(nowMs() % 100000) * 0.001f;
            Picture p;
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) {
                    const auto blob = [&](float cx, float cy, float w) {
                        const float dx = static_cast<float>(x) - cx, dy = static_cast<float>(y) - cy;
                        return std::exp(-(dx * dx + dy * dy) / w);
                    };
                    p[static_cast<std::size_t>(y * 8 + x)] = 23.0f + 8.5f * blob(2.0f + std::sin(t), 5.5f, 3.5f) + 5.0f * blob(5.8f, 1.5f + std::cos(t), 2.0f);
                }
            std::lock_guard<std::mutex> pl(pictureLock);
            last = p;
            ++pictures;
        } else if (fd >= 0) {
            if (now >= nextLook) {
                nextLook = now + lookEvery;
                stats.update();
                char text[16];
                if (page == 0) std::snprintf(text, sizeof text, stats.cpuPercent() > 99.4f ? "C100" : "C%2.0f%%", static_cast<double>(stats.cpuPercent()));
                else if (page == 1) std::snprintf(text, sizeof text, "%2.0f*C", static_cast<double>(stats.cpuTempC()));
                else std::snprintf(text, sizeof text, stats.memPercent() > 99.4f ? "M100" : "M%2.0f%%", static_cast<double>(stats.memPercent()));
                page = (page + 1) % 3;
                const bool shown = show(text);
                displayMissed = shown ? 0 : displayMissed + 1;
                const bool there = shown || (display() && displayMissed < 2);
                if (there != displayThere.exchange(there)) std::printf("qwiic: display %s\n", there ? "at 0x70" : "gone");
                if (!camera() && findCamera(fd)) cameraThere.store(true);
            }
            // (once in a while even with nobody looking, to notice it was unplugged)
            const bool wanted = nowMs() - wantedAt.load(std::memory_order_relaxed) < 1500;
            if (camera() && (wanted || now + std::chrono::milliseconds(150) > nextLook)) {
                cameraMissed = readCamera(fd) ? 0 : cameraMissed + 1;
                if (cameraMissed >= (wanted ? 10 : 2)) {
                    cameraMissed = 0;
                    cameraThere.store(false);
                    std::printf("qwiic: thermal camera gone\n");
                }
            }
        }
        g.lock();
        wake.wait_for(g, std::chrono::milliseconds(100), [this] { return !running; });
    }
    g.unlock();
    if (fd >= 0) {
        if (display()) {
            show("");
            const std::uint8_t off = 0x80;
            send(fd, displayAddress, &off, 1);
        }
        ::close(fd);
    }
}
