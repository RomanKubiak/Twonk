#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

/// @file GpioMonitor.hpp
/// @brief What every GPIO is doing, read without touching it: the Pi's own 28 (BCM2711 /
///        BCM2837 registers through /dev/gpiomem) and the MCP23017s on I2C bus 1.
///
/// Requesting a line through the GPIO character device would change it (or fail on a pin a
/// driver holds), so the Pi's pins are read straight from the GPIO block, read-only: GPFSELn
/// for what each pin is (input, output, an alternate function) and GPLEV0 for its level. The
/// character device's line info adds who holds a pin ("spi0 CS0", "led0"...). An MCP23017 is
/// read at 0x20..0x27: IODIR (direction) and GPIO (levels) of both ports, each as one I2C
/// transaction, so nothing else on the bus interleaves. Reading GPIO clears a pending
/// interrupt on the chip - harmless unless something waits on its INT line.
class GpioMonitor {
public:
    static constexpr int pinCount = 28;   ///< GPIO0..27 on the 40-pin header

    struct Pin {
        int function = 0;        ///< GPFSEL: 0 input, 1 output, 4..7 / 3 / 2 ALT0..ALT5
        bool level = false;
        bool used = false;       ///< a driver or a program holds it
        std::string consumer;    ///< who, when one says
    };
    struct Expander {
        int address = 0;
        std::uint16_t inputs = 0xFFFF;   ///< IODIR: bit set = input (A0..A7 = bits 0..7, B0..B7 = 8..15)
        std::uint16_t levels = 0;        ///< GPIO
    };
    struct Snapshot {
        bool pinsRead = false;
        std::string pinsError;
        std::array<Pin, pinCount> pins{};
        std::vector<Expander> expanders;
        std::string i2cError;
    };

    GpioMonitor() = default;
    ~GpioMonitor();
    GpioMonitor(const GpioMonitor&) = delete;
    GpioMonitor& operator=(const GpioMonitor&) = delete;

    /// @brief Read everything now (the screen calls it while shown, a few times a second);
    ///        line info and the expander scan only every couple of seconds.
    const Snapshot& poll(double now);
    const Snapshot& snapshot() const { return state; }

    /// @brief "INPUT", "OUTPUT", "ALT0".. for a GPFSEL value.
    static const char* functionName(int function);
    /// @brief What an alternate function is on @p gpio, as the Pi documents it ("SDA1", "MOSI"...), or "".
    static const char* altName(int gpio, int function);

private:
    void readPins();
    void readLineInfo();
    void scanExpanders();
    void readExpanders();
    volatile std::uint32_t* regs = nullptr;
    int memFd = -1;
    bool mapTried = false;
    double lastSlow = -10.0;
    Snapshot state;
};
