#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file ControlProbe.hpp
/// @brief Finds the hardware controls on the Pi and reads them, for the settings screen.

/// @brief Looks for the touch panel, the NeoSlider, the ADS1115 and the precision AD/DA
/// hat, and reads them.
///
/// The reads are slow next to a frame - the ADS1115 driver starts a fresh conversion for
/// every value, about 8 ms each at its default rate, and the NeoSlider wants a pause
/// between asking and reading - so they run off the UI thread, one thread per bus, so
/// each can be given its own priority (@ref setPriority):
///  - **I2C**: the NeoSlider and the ADS1115, and the touch panel lookup;
///  - **SPI in**: the precision hat's ADS1256;
///  - **SPI DAC out**: the hat's DAC8532, woken only when @ref setDac asks for a voltage.
/// The two SPI threads share SPI0 and take turns on it. The reading threads run only while
/// someone is looking: @ref want keeps them going, and they stop when that stops coming.
class ControlProbe {
public:
    /// @brief The three threads, one per bus.
    enum class Bus { i2c, spiIn, dacOut };

    /// @brief The NeoSlider's I2C address on bus 1 (Adafruit seesaw, ATtiny817).
    static constexpr int neoSliderAddress = 0x30;
    /// @brief ADS1115 inputs shown: all four, A0..A3.
    static constexpr int adcChannels = 4;
    /// @brief The first ADS1115 input the joystick is on; its three axes are A1..A3.
    static constexpr int joystickFirst = 1;
    /// @brief The precision hat's ADS1256 inputs, AD0..AD7, each read against AINCOM.
    static constexpr int hatChannels = 8;

    /// @brief An input device the kernel lists that reports absolute positions.
    struct TouchDevice {
        std::string name;     ///< as the kernel names it
        std::string handler;  ///< its event node, e.g. "event0"
    };

    /// @brief One ADS1115 input.
    struct AdcChannel {
        int raw = 0;          ///< the driver's reading
        double millivolts = 0.0;   ///< the reading times the driver's scale
        bool clipped = false; ///< at the top of the range: the voltage is above what the gain can read
    };

    /// @brief Everything found, as of the last pass.
    struct Snapshot {
        bool scanned = false;                 ///< whether a pass has finished yet

        std::vector<TouchDevice> touch;       ///< absolute-position input devices

        bool i2cOpen = false;                 ///< whether /dev/i2c-1 could be opened
        std::string i2cError;                 ///< why not
        std::vector<int> i2cAddresses;        ///< everything answering on bus 1

        bool neoPresent = false;              ///< answered with the seesaw ATtiny8x7 id
        int neoProduct = 0;                   ///< seesaw product number (5295 = NeoSlider)
        int neoValue = 0;                     ///< slider, 0..1023

        bool adcPresent = false;              ///< the ADS1015/1115 IIO driver is bound
        std::string adcNode;                  ///< its sysfs node, e.g. iio:device0
        int adcAddress = 0;                   ///< I2C address the driver is bound at
        double adcFullScale = 0.0;            ///< volts at the top of the range, from the gain
        std::array<AdcChannel, adcChannels> adc{};   ///< by input, A0 first

        // Waveshare High-Precision AD/DA board: ADS1256 24-bit ADC and DAC8532 DAC on SPI0
        bool hatPresent = false;              ///< the ADS1256 answered with its id
        std::string hatError;                 ///< why it could not be reached
        int hatId = 0;                        ///< STATUS id nibble; 3 is the ADS1256
        std::array<double, hatChannels> hatVolts{};  ///< 0..5 V
        std::array<bool, hatChannels> hatClipped{};  ///< at the top of the range
        bool dacSelectTaken = false;          ///< GPIO23, the DAC's chip select, is held by something else
        std::array<double, 2> dacVolts{};     ///< what was last written to DAC A and B
        std::array<bool, 2> dacWritten{};     ///< whether anything has been written to each yet
        std::string dacError;                 ///< why the last write failed
    };

    /// @brief Volts at the top of the DAC8532's range: its reference on this board is 5 V.
    static constexpr double dacFullScale = 5.0;

    ControlProbe() = default;
    ~ControlProbe();
    ControlProbe(const ControlProbe&) = delete;
    ControlProbe& operator=(const ControlProbe&) = delete;

    /// @brief Ask for fresh readings; call every frame they are needed.
    /// @param hat whether the AD/DA hat is wanted too: the I2C side alone costs much less, and
    ///            a route on the joystick should not keep the hat's SPI polling running.
    void want(bool hat = true);

    /// @brief The latest readings from all three threads.
    Snapshot snapshot() const;

    /// @brief Set DAC output @p channel (0 = A, 1 = B) to @p volts, on the DAC thread.
    ///
    /// Nothing is written to the DAC until this is called, so its outputs are left alone
    /// by just looking at the screen.
    void setDac(int channel, double volts);

    /// @brief The ADS1115 ranges its driver offers, in volts at the top: 6.144 .. 0.256.
    static constexpr double adcRanges[] = {6.144, 4.096, 2.048, 1.024, 0.512, 0.256};
    /// @brief Set every ADS1115 input to the range topping out at @p fullScale volts.
    /// @return "" when done, or why not (the driver's files are root's unless a udev rule
    ///         lets the i2c group write them).
    static std::string setAdcRange(double fullScale);

    /// @brief Light the NeoSlider's four LEDs in one colour, on the I2C thread.
    /// @note Written while the I2C thread runs, i.e. while @ref want is being called.
    void setNeoColour(unsigned char red, unsigned char green, unsigned char blue);

    /// @brief Run @p bus's thread at real-time priority @p priority (1..99), or back to
    /// normal scheduling with 0.
    /// @return whether the system allowed it (it needs CAP_SYS_NICE or an rtprio limit).
    bool setPriority(Bus bus, int priority);

private:
    void runI2c();                    ///< I2C thread: a pass every 100 ms while wanted
    void runSpiIn();                  ///< SPI-in thread: the ADS1256's eight inputs while wanted
    void runDacOut();                 ///< DAC thread: writes what @ref setDac queued
    void start();                     ///< start the three threads, once
    /// Sleep until wanted or stopping, then until @p every has passed; false when stopping.
    bool waitTurn(std::chrono::milliseconds every, bool hat);

    mutable std::mutex lock;          ///< guards @ref latest, the DAC queue and the thread state
    std::condition_variable wake;     ///< wakes the threads: someone looked, a DAC write, or stop
    std::mutex spiBus;                ///< SPI0 is shared by the ADC and the DAC: one at a time
    Snapshot latest;                  ///< every thread writes its own part
    std::thread i2cWorker, spiInWorker, dacWorker;  ///< started on the first @ref want or @ref setDac
    std::chrono::steady_clock::time_point wantedUntil{};     ///< keep reading I2C until then
    std::chrono::steady_clock::time_point hatWantedUntil{};  ///< keep reading the hat until then
    bool stopping = false;            ///< the destructor wants the threads back
    std::array<double, 2> dacPending{};   ///< volts waiting to be written
    std::array<bool, 2> dacDirty{};       ///< which of them are waiting
    std::array<unsigned char, 3> neoColour{};  ///< LED colour waiting to be written, RGB
    bool neoDirty = false;                     ///< a colour is waiting

    // each touched by its own thread only
    std::vector<int> lastScan;        ///< I2C: addresses that answered at the last sweep
    unsigned passCount = 0;           ///< I2C: passes since start, to pace the sweep
    bool neoReady = false;            ///< I2C: the NeoSlider's pixel driver has been set up
    bool hatConfigured = false;       ///< SPI in: the ADS1256 has been set up for this run
};
