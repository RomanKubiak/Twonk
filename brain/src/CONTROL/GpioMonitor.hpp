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

/// @brief Reads the Pi's header pins and the MCP23017s on /dev/i2c-1 without changing any. UI thread.
class GpioMonitor {
public:
    static constexpr int pinCount = 28;   ///< GPIO0..27 on the 40-pin header

    /// @brief One pin of the header.
    struct Pin {
        int function = 0;        ///< GPFSEL: 0 input, 1 output, 4..7 / 3 / 2 ALT0..ALT5
        bool level = false;   ///< high
        bool used = false;       ///< a driver or a program holds it
        std::string consumer;    ///< who, when one says
    };
    /// @brief An MCP23017 that answered.
    struct Expander {
        int address = 0;   ///< on the I2C bus, 0x20..0x27
        std::uint16_t inputs = 0xFFFF;   ///< IODIR: bit set = input (A0..A7 = bits 0..7, B0..B7 = 8..15)
        std::uint16_t levels = 0;        ///< GPIO
    };
    /// @brief All of it as last read.
    struct Snapshot {
        bool pinsRead = false;   ///< @ref pins hold levels: the GPIO block could be mapped
        std::string pinsError;   ///< why it could not, "" otherwise
        std::array<Pin, pinCount> pins{};   ///< by GPIO number (BCM), not by the header's pin number
        std::vector<Expander> expanders;   ///< by address, lowest first
        std::string i2cError;   ///< why the bus could not be opened, "" otherwise
    };

    GpioMonitor() = default;
    ~GpioMonitor();
    GpioMonitor(const GpioMonitor&) = delete;
    GpioMonitor& operator=(const GpioMonitor&) = delete;

    /// @brief Read everything now (the screen calls it while shown, a few times a second);
    ///        line info and the expander scan only every couple of seconds.
    const Snapshot& poll(double now);
    const Snapshot& snapshot() const { return state; }   ///< what the last @ref poll read; valid while this lives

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
