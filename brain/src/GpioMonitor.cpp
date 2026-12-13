#include "GpioMonitor.hpp"

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <linux/gpio.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

/// @file GpioMonitor.cpp
/// @brief The GPIO monitor (see GpioMonitor.hpp).

namespace {

constexpr const char* gpioMem = "/dev/gpiomem";
constexpr const char* gpioChip = "/dev/gpiochip0";
constexpr const char* i2cBus = "/dev/i2c-1";
constexpr int levOffset = 0x34 / 4;   ///< GPLEV0, in words

/// @brief Read @p count bytes from register @p reg of the chip at @p address, in one transaction.
bool readRegisters(int fd, int address, std::uint8_t reg, std::uint8_t* out, int count)
{
    i2c_msg msgs[2] = {{static_cast<__u16>(address), 0, 1, &reg},
                       {static_cast<__u16>(address), I2C_M_RD, static_cast<__u16>(count), out}};
    i2c_rdwr_ioctl_data data{msgs, 2};
    return ::ioctl(fd, I2C_RDWR, &data) == 2;
}

}  // namespace

GpioMonitor::~GpioMonitor()
{
    if (regs) ::munmap(const_cast<std::uint32_t*>(regs), 4096);
    if (memFd >= 0) ::close(memFd);
}

const char* GpioMonitor::functionName(int f)
{
    switch (f) {
    case 0: return "IN";
    case 1: return "OUT";
    case 4: return "ALT0";
    case 5: return "ALT1";
    case 6: return "ALT2";
    case 7: return "ALT3";
    case 3: return "ALT4";
    case 2: return "ALT5";
    default: return "?";
    }
}

const char* GpioMonitor::altName(int gpio, int f)
{
    const bool alt0 = f == 4, alt4 = f == 3, alt5 = f == 2;
    switch (gpio) {
    case 0: return alt0 ? "SDA0" : "";
    case 1: return alt0 ? "SCL0" : "";
    case 2: return alt0 ? "SDA1" : "";
    case 3: return alt0 ? "SCL1" : "";
    case 4: return alt0 ? "GPCLK0" : "";
    case 5: return alt0 ? "GPCLK1" : "";
    case 6: return alt0 ? "GPCLK2" : "";
    case 7: return alt0 ? "CE1" : "";
    case 8: return alt0 ? "CE0" : "";
    case 9: return alt0 ? "MISO" : "";
    case 10: return alt0 ? "MOSI" : "";
    case 11: return alt0 ? "SCLK" : "";
    case 12: return alt0 ? "PWM0" : "";
    case 13: return alt0 ? "PWM1" : "";
    case 14: return alt0 ? "TXD0" : alt5 ? "TXD1" : "";
    case 15: return alt0 ? "RXD0" : alt5 ? "RXD1" : "";
    case 16: return alt4 ? "SPI1 CE2" : "";
    case 17: return alt4 ? "SPI1 CE1" : "";
    case 18: return alt0 ? "PCM CLK" : alt4 ? "SPI1 CE0" : alt5 ? "PWM0" : "";
    case 19: return alt0 ? "PCM FS" : alt4 ? "SPI1 MISO" : alt5 ? "PWM1" : "";
    case 20: return alt0 ? "PCM DIN" : alt4 ? "SPI1 MOSI" : "";
    case 21: return alt0 ? "PCM DOUT" : alt4 ? "SPI1 SCLK" : "";
    default: return "";
    }
}

const GpioMonitor::Snapshot& GpioMonitor::poll(double now)
{
    if (now - lastSlow >= 2.0) {
        lastSlow = now;
        readLineInfo();
        scanExpanders();
    }
    readPins();
    readExpanders();
    return state;
}

void GpioMonitor::readPins()
{
    if (!regs && !mapTried) {
        mapTried = true;
        memFd = ::open(gpioMem, O_RDONLY | O_SYNC | O_CLOEXEC);
        if (memFd < 0) {
            state.pinsError = std::string(gpioMem) + ": " + std::strerror(errno);
            return;
        }
        void* map = ::mmap(nullptr, 4096, PROT_READ, MAP_SHARED, memFd, 0);
        if (map == MAP_FAILED) {
            state.pinsError = std::string("mmap ") + gpioMem + ": " + std::strerror(errno);
            return;
        }
        regs = static_cast<volatile std::uint32_t*>(map);
    }
    if (!regs) return;
    const std::uint32_t level = regs[levOffset];
    for (int g = 0; g < pinCount; ++g) {
        Pin& p = state.pins[static_cast<std::size_t>(g)];
        p.function = static_cast<int>((regs[g / 10] >> ((g % 10) * 3)) & 7u);
        p.level = (level >> g) & 1u;
    }
    state.pinsRead = true;
}

void GpioMonitor::readLineInfo()
{
    const int chip = ::open(gpioChip, O_RDONLY | O_CLOEXEC);
    if (chip < 0) return;
    for (int g = 0; g < pinCount; ++g) {
        gpio_v2_line_info info{};
        info.offset = static_cast<__u32>(g);
        Pin& p = state.pins[static_cast<std::size_t>(g)];
        if (::ioctl(chip, GPIO_V2_GET_LINEINFO_IOCTL, &info) < 0) continue;
        p.used = (info.flags & GPIO_V2_LINE_FLAG_USED) != 0;
        p.consumer.assign(info.consumer, strnlen(info.consumer, sizeof info.consumer));
    }
    ::close(chip);
}

void GpioMonitor::scanExpanders()
{
    const int fd = ::open(i2cBus, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        state.i2cError = std::string(i2cBus) + ": " + std::strerror(errno);
        state.expanders.clear();
        return;
    }
    state.i2cError.clear();
    std::vector<Expander> found;
    for (int address = 0x20; address <= 0x27; ++address) {
        std::uint8_t b[2];
        if (!readRegisters(fd, address, 0x00, b, 2)) continue;   // IODIRA, IODIRB (IOCON.BANK = 0)
        Expander e;
        e.address = address;
        e.inputs = static_cast<std::uint16_t>(b[0] | (b[1] << 8));
        for (const Expander& old : state.expanders)
            if (old.address == address) e.levels = old.levels;
        found.push_back(e);
    }
    ::close(fd);
    state.expanders = found;
}

void GpioMonitor::readExpanders()
{
    if (state.expanders.empty()) return;
    const int fd = ::open(i2cBus, O_RDWR | O_CLOEXEC);
    if (fd < 0) return;
    for (Expander& e : state.expanders) {
        std::uint8_t b[2];
        if (readRegisters(fd, e.address, 0x00, b, 2)) e.inputs = static_cast<std::uint16_t>(b[0] | (b[1] << 8));
        if (readRegisters(fd, e.address, 0x12, b, 2)) e.levels = static_cast<std::uint16_t>(b[0] | (b[1] << 8));   // GPIOA, GPIOB
    }
    ::close(fd);
}
