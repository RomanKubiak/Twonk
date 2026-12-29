#include "ControlProbe.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <linux/gpio.h>
#include <linux/i2c-dev.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>

/// @file ControlProbe.cpp
/// @brief The probe of the hardware controls (ControlProbe.hpp).

namespace fs = std::filesystem;

namespace {

constexpr const char* i2cBus = "/dev/i2c-1";

/// How long readings carry on after the screen showing them was last drawn.
constexpr auto keepReading = std::chrono::milliseconds(500);
constexpr auto passEvery = std::chrono::milliseconds(100);

/// A whole file, trimmed of the newline sysfs ends values with; "" if it cannot be read.
std::string readText(const fs::path& path)
{
    std::ifstream in(path);
    std::string text;
    std::getline(in, text);
    return text;
}

/// Whether the hex bitmap in a "B: ABS=..." line has bit @p bit set.
bool absBit(const std::string& bitmap, int bit)
{
    // the kernel prints the words most significant first, separated by spaces
    std::vector<unsigned long long> words;
    std::istringstream in(bitmap);
    std::string word;
    while (in >> word) words.push_back(std::strtoull(word.c_str(), nullptr, 16));
    const int bitsPerWord = static_cast<int>(sizeof(long) * 8);
    const int index = static_cast<int>(words.size()) - 1 - bit / bitsPerWord;
    return index >= 0 && ((words[static_cast<std::size_t>(index)] >> (bit % bitsPerWord)) & 1ull);
}

/// Input devices reporting an absolute X and Y - a touch panel, as the kernel sees one.
std::vector<ControlProbe::TouchDevice> touchDevices()
{
    std::vector<ControlProbe::TouchDevice> found;
    std::ifstream in("/proc/bus/input/devices");
    std::string line, name, handlers;
    bool absolute = false;
    const auto finish = [&] {
        if (absolute && !name.empty()) {
            std::string node;
            std::istringstream words(handlers);
            for (std::string w; words >> w;)
                if (w.rfind("event", 0) == 0) node = w;
            found.push_back({name, node});
        }
        name.clear();
        handlers.clear();
        absolute = false;
    };
    while (std::getline(in, line)) {
        if (line.empty()) { finish(); continue; }
        if (line.rfind("N: Name=", 0) == 0) {
            name = line.substr(8);
            name.erase(std::remove(name.begin(), name.end(), '"'), name.end());
            while (!name.empty() && name.back() == ' ') name.pop_back();
        } else if (line.rfind("H: Handlers=", 0) == 0) {
            handlers = line.substr(12);
        } else if (line.rfind("B: ABS=", 0) == 0) {
            absolute = absBit(line.substr(7), 0) && absBit(line.substr(7), 1);   // ABS_X and ABS_Y
        }
    }
    finish();
    return found;
}

/// Seesaw register read: write the module and function, wait, read the answer.
bool seesawRead(int fd, unsigned char module, unsigned char function, unsigned char* out, std::size_t n,
                int waitMicros)
{
    const unsigned char request[2] = {module, function};
    if (::write(fd, request, 2) != 2) return false;
    ::usleep(static_cast<useconds_t>(waitMicros));
    return ::read(fd, out, n) == static_cast<ssize_t>(n);
}

void readNeoSlider(int fd, ControlProbe::Snapshot& out)
{
    if (::ioctl(fd, I2C_SLAVE, ControlProbe::neoSliderAddress) < 0) return;
    unsigned char id = 0;
    // seesaw STATUS (0x00) HW_ID (0x01); 0x84..0x88 are the ATtiny8x7/16x7 family
    if (!seesawRead(fd, 0x00, 0x01, &id, 1, 1000) || id < 0x84 || id > 0x88) return;
    out.neoPresent = true;
    unsigned char version[4] = {};
    if (seesawRead(fd, 0x00, 0x02, version, 4, 1000))
        out.neoProduct = (version[0] << 8) | version[1];
    // ADC module (0x09), channel offset 0x07 plus the pin: the slider's wiper is on pin 18
    unsigned char adc[2] = {};
    if (seesawRead(fd, 0x09, 0x07 + 18, adc, 2, 1000))
        out.neoValue = (adc[0] << 8) | adc[1];
}

/// Light the NeoSlider's pixels: seesaw's NEOPIXEL module (0x0E) on pin 14, four GRB
/// pixels. The pin, speed and length are set once; then the buffer and SHOW per change.
bool writeNeoPixels(int fd, const std::array<unsigned char, 3>& rgb, bool& ready)
{
    if (::ioctl(fd, I2C_SLAVE, ControlProbe::neoSliderAddress) < 0) return false;
    const auto send = [fd](std::initializer_list<unsigned char> bytes) {
        const std::vector<unsigned char> buffer(bytes);
        const bool ok = ::write(fd, buffer.data(), buffer.size()) == static_cast<ssize_t>(buffer.size());
        ::usleep(300);   // the ATtiny wants a moment between commands
        return ok;
    };
    constexpr unsigned char module = 0x0E, pixels = 4;
    if (!ready) {
        ready = send({module, 0x01, 14})                     // PIN
             && send({module, 0x02, 0x01})                   // SPEED: 800 kHz
             && send({module, 0x03, 0x00, pixels * 3});      // BUF_LENGTH
        if (!ready) return false;
    }
    std::vector<unsigned char> buffer{module, 0x04, 0x00, 0x00};   // BUF from offset 0
    for (int i = 0; i < pixels; ++i) {
        buffer.push_back(rgb[1]);   // WS2812 order: green, red, blue
        buffer.push_back(rgb[0]);
        buffer.push_back(rgb[2]);
    }
    const bool wrote = ::write(fd, buffer.data(), buffer.size()) == static_cast<ssize_t>(buffer.size());
    ::usleep(300);
    return wrote && send({module, 0x05});                    // SHOW
}

/// Everything answering on the bus. A one-byte read at each address, which every device
/// here tolerates; the address range skips the reserved ones at either end.
std::vector<int> scanBus(int fd)
{
    std::vector<int> found;
    for (int address = 0x08; address < 0x78; ++address) {
        if (::ioctl(fd, I2C_SLAVE_FORCE, address) < 0) continue;
        unsigned char byte = 0;
        if (::read(fd, &byte, 1) == 1) found.push_back(address);
    }
    return found;
}

// --- the Waveshare High-Precision AD/DA board ------------------------------------------
//
// The ADS1256 is on SPI0 but its chip select is GPIO22, not a CE pin, so the select is
// driven here by hand and spidev is told to leave its own alone. DRDY is GPIO17 and goes
// low when a conversion is ready. The DAC8532 on the same bus is selected by GPIO23.

constexpr const char* gpioChip = "/dev/gpiochip0";
constexpr const char* hatSpi = "/dev/spidev0.0";
constexpr unsigned pinDrdy = 17;
constexpr unsigned pinAdcSelect = 22;
constexpr unsigned pinDacSelect = 23;

/// The two lines the ADC needs, held for one pass.
class HatLines {
public:
    HatLines()
    {
        const int chip = ::open(gpioChip, O_RDWR | O_CLOEXEC);
        if (chip < 0) { error = std::string(gpioChip) + ": " + std::strerror(errno); return; }
        gpio_v2_line_request request{};
        request.offsets[0] = pinAdcSelect;   // index 0: output, idle high
        request.offsets[1] = pinDrdy;        // index 1: input
        request.num_lines = 2;
        std::strncpy(request.consumer, "twonk probe", sizeof request.consumer - 1);
        request.config.flags = GPIO_V2_LINE_FLAG_INPUT;
        request.config.num_attrs = 2;
        request.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_FLAGS;
        request.config.attrs[0].attr.flags = GPIO_V2_LINE_FLAG_OUTPUT;
        request.config.attrs[0].mask = 1;
        request.config.attrs[1].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
        request.config.attrs[1].attr.values = 1;
        request.config.attrs[1].mask = 1;
        if (::ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &request) < 0)
            error = std::string("GPIO17/22: ") + std::strerror(errno);
        else
            fd = request.fd;
        ::close(chip);
    }
    ~HatLines() { if (fd >= 0) ::close(fd); }
    HatLines(const HatLines&) = delete;
    HatLines& operator=(const HatLines&) = delete;

    bool ok() const { return fd >= 0; }
    void select(bool on) const
    {
        gpio_v2_line_values values{};
        values.mask = 1;
        values.bits = on ? 0 : 1;            // active low
        ::ioctl(fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &values);
    }
    bool ready() const
    {
        gpio_v2_line_values values{};
        values.mask = 2;
        if (::ioctl(fd, GPIO_V2_LINE_GET_VALUES_IOCTL, &values) < 0) return false;
        return (values.bits & 2) == 0;       // DRDY is active low
    }
    /// Wait for a conversion that started after now. DRDY stays low after a SYNC until
    /// the restarted conversion clears it, so waiting only for low returns at once and
    /// reads the old result - every input then came back with the same value.
    bool waitFresh(int ms) const
    {
        for (int i = 0; i < 40 && ready(); ++i) ::usleep(50);   // until it goes high, up to 2 ms
        return waitReady(ms);
    }
    /// Wait for a conversion; false after @p ms without one.
    bool waitReady(int ms) const
    {
        for (int i = 0; i < ms * 20; ++i) {
            if (ready()) return true;
            ::usleep(50);
        }
        return false;
    }

    std::string error;
    int fd = -1;
};

/// Whether GPIO23 is held by something else - the heartbeat LED overlay, here.
bool dacSelectTaken()
{
    const int chip = ::open(gpioChip, O_RDWR | O_CLOEXEC);
    if (chip < 0) return false;
    gpio_v2_line_request request{};
    request.offsets[0] = pinDacSelect;
    request.num_lines = 1;
    std::strncpy(request.consumer, "twonk probe", sizeof request.consumer - 1);
    request.config.flags = GPIO_V2_LINE_FLAG_INPUT;
    const bool taken = ::ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &request) < 0 && errno == EBUSY;
    if (request.fd > 0) ::close(request.fd);
    ::close(chip);
    return taken;
}

void spiWrite(int spi, std::initializer_list<unsigned char> bytes)
{
    const std::vector<unsigned char> buffer(bytes);
    if (::write(spi, buffer.data(), buffer.size()) < 0) {}
}

/// Configure the ADS1256 for scanning: buffer off, auto-calibration on, gain 1, 1000
/// samples/s - slow enough that each input has settled when it is read after the switch.
bool configureHat(int spi, const HatLines& lines)
{
    if (!lines.waitReady(100)) return false;
    lines.select(true);
    spiWrite(spi, {0x50, 0x03, 0x04, 0x08, 0x00, 0xA1});   // WREG STATUS..DRATE
    lines.select(false);
    lines.select(true);
    spiWrite(spi, {0xF0});                                  // SELFCAL
    lines.select(false);
    return lines.waitReady(500);
}

void readHat(ControlProbe::Snapshot& out, bool& configured, std::mutex& bus)
{
    std::lock_guard<std::mutex> busGuard(bus);   // the whole scan: about 10 ms at 1000 SPS
    const HatLines lines;
    if (!lines.ok()) { out.hatError = lines.error; return; }
    const int spi = ::open(hatSpi, O_RDWR | O_CLOEXEC);
    if (spi < 0) { out.hatError = std::string(hatSpi) + ": " + std::strerror(errno); return; }
    unsigned char mode = SPI_MODE_1 | SPI_NO_CS;
    unsigned int speed = 1000000;            // under CLKIN / 4 = 1.92 MHz
    ::ioctl(spi, SPI_IOC_WR_MODE, &mode);
    ::ioctl(spi, SPI_IOC_WR_MAX_SPEED_HZ, &speed);

    // who is there: RREG STATUS, whose top nibble is the chip id
    lines.select(true);
    spiWrite(spi, {0x10, 0x00});
    ::usleep(10);
    unsigned char status = 0;
    if (::read(spi, &status, 1) != 1) {}
    lines.select(false);
    out.hatId = status >> 4;
    if (out.hatId != 3) {
        out.hatError = "no ADS1256 answering on SPI0 with chip select GPIO22";
        configured = false;
        ::close(spi);
        return;
    }
    out.hatPresent = true;
    if (!configured) configured = configureHat(spi, lines);

    for (int c = 0; c < ControlProbe::hatChannels; ++c) {
        if (!lines.waitReady(20)) break;
        lines.select(true);
        spiWrite(spi, {0x51, 0x00, static_cast<unsigned char>((c << 4) | 0x08)});   // MUX = ADc vs AINCOM
        spiWrite(spi, {0xFC});                                                     // SYNC
        ::usleep(5);
        spiWrite(spi, {0x00});                                                     // WAKEUP
        lines.select(false);
        if (!lines.waitFresh(20)) break;     // the first conversion on the new input
        lines.select(true);
        spiWrite(spi, {0x01});                                                     // RDATA
        ::usleep(10);
        unsigned char data[3] = {};
        if (::read(spi, data, 3) != 3) {}
        lines.select(false);
        std::int32_t raw = (data[0] << 16) | (data[1] << 8) | data[2];
        if (raw & 0x800000) raw -= 0x1000000;
        // +-2 VREF / gain = +-5 V across the full 24-bit range
        out.hatVolts[static_cast<std::size_t>(c)] = raw * 5.0 / 8388607.0;
        out.hatClipped[static_cast<std::size_t>(c)] = raw >= 0x7FFFFF;
    }
    ::close(spi);
}

void readAdc(ControlProbe::Snapshot& out)
{
    std::error_code ec;
    for (fs::directory_iterator it("/sys/bus/iio/devices", ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path dir = it->path();
        const std::string name = readText(dir / "name");
        if (name != "ads1015" && name != "ads1115") continue;   // the ti-ads1015 driver serves both
        out.adcPresent = true;
        out.adcNode = dir.filename().string();
        // the IIO device lives inside its I2C device, which is named for the bus and the
        // address: /sys/devices/.../i2c-1/1-0048/iio:device0
        const std::string bound = fs::canonical(dir, ec).parent_path().filename().string();
        const std::size_t dash = bound.find('-');
        if (dash != std::string::npos) out.adcAddress = std::strtol(bound.c_str() + dash + 1, nullptr, 16);
        for (int c = 0; c < ControlProbe::adcChannels; ++c) {
            const std::string base = "in_voltage" + std::to_string(c);
            const std::string raw = readText(dir / (base + "_raw"));
            const double scale = std::atof(readText(dir / (base + "_scale")).c_str());   // mV per step
            ControlProbe::AdcChannel& channel = out.adc[static_cast<std::size_t>(c)];
            channel.raw = std::atoi(raw.c_str());
            channel.millivolts = channel.raw * scale;
            channel.clipped = channel.raw >= 32767 || channel.raw <= -32768;
            out.adcFullScale = 32767.0 * scale / 1000.0;
        }
        return;
    }
}

/// Write one DAC8532 channel. The select line is taken for the write only, so nothing
/// else is shut out of it between writes.
std::string writeDac(int channel, double volts, std::mutex& bus)
{
    const int chip = ::open(gpioChip, O_RDWR | O_CLOEXEC);
    if (chip < 0) return std::string(gpioChip) + ": " + std::strerror(errno);
    gpio_v2_line_request request{};
    request.offsets[0] = pinDacSelect;
    request.num_lines = 1;
    std::strncpy(request.consumer, "twonk dac", sizeof request.consumer - 1);
    request.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;
    request.config.num_attrs = 1;
    request.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
    request.config.attrs[0].attr.values = 1;   // idle high: not selected
    request.config.attrs[0].mask = 1;
    const bool got = ::ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &request) == 0;
    ::close(chip);
    if (!got) return std::string("GPIO23: ") + std::strerror(errno);

    std::string error;
    {
        std::lock_guard<std::mutex> busGuard(bus);
        const int spi = ::open(hatSpi, O_RDWR | O_CLOEXEC);
        if (spi < 0) {
            error = std::string(hatSpi) + ": " + std::strerror(errno);
        } else {
            unsigned char mode = SPI_MODE_1 | SPI_NO_CS;
            unsigned int speed = 1000000;
            ::ioctl(spi, SPI_IOC_WR_MODE, &mode);
            ::ioctl(spi, SPI_IOC_WR_MAX_SPEED_HZ, &speed);
            const auto code = static_cast<unsigned>(std::lround(std::clamp(volts / ControlProbe::dacFullScale, 0.0, 1.0) * 65535.0));
            // control byte: load DAC A (0x30) or B (0x34) and update its output at once
            const unsigned char frame[3] = {static_cast<unsigned char>(channel == 0 ? 0x30 : 0x34),
                                            static_cast<unsigned char>(code >> 8), static_cast<unsigned char>(code & 0xFF)};
            gpio_v2_line_values low{};
            low.mask = 1;
            low.bits = 0;
            gpio_v2_line_values high{};
            high.mask = 1;
            high.bits = 1;
            ::ioctl(request.fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &low);
            if (::write(spi, frame, 3) != 3) error = std::string("DAC write: ") + std::strerror(errno);
            ::ioctl(request.fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &high);
            ::close(spi);
        }
    }
    ::close(request.fd);
    return error;
}

/// Give a thread a name, so top and ps show which bus is busy.
void nameThread(std::thread& thread, const char* name)
{
    pthread_setname_np(thread.native_handle(), name);
}

}  // namespace

ControlProbe::~ControlProbe()
{
    {
        std::lock_guard<std::mutex> guard(lock);
        stopping = true;
    }
    wake.notify_all();
    for (std::thread* worker : {&i2cWorker, &spiInWorker, &dacWorker})
        if (worker->joinable()) worker->join();
}

void ControlProbe::start()
{
    // called with the lock held
    if (i2cWorker.joinable()) return;
    i2cWorker = std::thread(&ControlProbe::runI2c, this);
    spiInWorker = std::thread(&ControlProbe::runSpiIn, this);
    dacWorker = std::thread(&ControlProbe::runDacOut, this);
    nameThread(i2cWorker, "hui-i2c");
    nameThread(spiInWorker, "hui-spi-in");
    nameThread(dacWorker, "hui-dac-out");
}

void ControlProbe::want(bool hat)
{
    {
        std::lock_guard<std::mutex> guard(lock);
        const auto until = std::chrono::steady_clock::now() + keepReading;
        wantedUntil = until;
        if (hat) hatWantedUntil = until;
        start();
    }
    wake.notify_all();
}

ControlProbe::Snapshot ControlProbe::snapshot() const
{
    std::lock_guard<std::mutex> guard(lock);
    return latest;
}

void ControlProbe::setDac(int channel, double volts)
{
    if (channel < 0 || channel > 1) return;
    {
        std::lock_guard<std::mutex> guard(lock);
        dacPending[static_cast<std::size_t>(channel)] = volts;
        dacDirty[static_cast<std::size_t>(channel)] = true;
        start();
    }
    wake.notify_all();
}

std::string ControlProbe::setAdcRange(double fullScale)
{
    std::error_code ec;
    for (fs::directory_iterator it("/sys/bus/iio/devices", ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path dir = it->path();
        const std::string name = readText(dir / "name");
        if (name != "ads1015" && name != "ads1115") continue;
        // the driver takes the size of a step, in mV: full scale over 2^15
        char scale[32];
        std::snprintf(scale, sizeof scale, "%.7f", fullScale * 1000.0 / 32768.0);
        for (int c = 0; c < 4; ++c) {
            const fs::path file = dir / ("in_voltage" + std::to_string(c) + "_scale");
            std::FILE* out = std::fopen(file.c_str(), "w");
            if (!out) return file.filename().string() + ": " + std::strerror(errno);
            const bool ok = std::fputs(scale, out) >= 0;
            if (std::fclose(out) != 0 || !ok) return file.filename().string() + ": " + std::strerror(errno);
        }
        return {};
    }
    return "no ADS1115 driver";
}

void ControlProbe::setNeoColour(unsigned char red, unsigned char green, unsigned char blue)
{
    std::lock_guard<std::mutex> guard(lock);
    const std::array<unsigned char, 3> colour{red, green, blue};
    if (colour == neoColour && !neoDirty) return;
    neoColour = colour;
    neoDirty = true;
}

bool ControlProbe::setPriority(Bus bus, int priority)
{
    std::lock_guard<std::mutex> guard(lock);
    std::thread& worker = bus == Bus::i2c ? i2cWorker : (bus == Bus::spiIn ? spiInWorker : dacWorker);
    if (!worker.joinable()) return false;
    sched_param param{};
    param.sched_priority = std::clamp(priority, 0, 99);
    return pthread_setschedparam(worker.native_handle(), priority > 0 ? SCHED_FIFO : SCHED_OTHER, &param) == 0;
}

bool ControlProbe::waitTurn(std::chrono::milliseconds every, bool hat)
{
    std::unique_lock<std::mutex> guard(lock);
    wake.wait_for(guard, every, [this] { return stopping; });
    // nobody needing this bus: sleep until someone does
    wake.wait(guard, [this, hat] {
        return stopping || std::chrono::steady_clock::now() <= (hat ? hatWantedUntil : wantedUntil);
    });
    return !stopping;
}

void ControlProbe::runI2c()
{
    while (waitTurn(passEvery, false)) {
        Snapshot part;
        part.touch = touchDevices();
        const int fd = ::open(i2cBus, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            part.i2cError = std::string(i2cBus) + ": " + std::strerror(errno);
        } else {
            part.i2cOpen = true;
            // the bus is swept once a second, not every pass: what is wired to it does not
            // change while it is being looked at, and the readings want the bus more
            if (passCount++ % 10 == 0)
                lastScan = scanBus(fd);
            part.i2cAddresses = lastScan;
            const bool slider = std::find(lastScan.begin(), lastScan.end(), neoSliderAddress) != lastScan.end();
            if (slider) {
                readNeoSlider(fd, part);
                std::array<unsigned char, 3> colour{};
                bool write = false;
                {
                    std::lock_guard<std::mutex> guard(lock);
                    write = neoDirty;
                    colour = neoColour;
                    neoDirty = false;
                }
                if (write && !writeNeoPixels(fd, colour, neoReady)) {
                    neoReady = false;   // set it up again next time
                    std::lock_guard<std::mutex> guard(lock);
                    neoDirty = true;
                }
            } else {
                neoReady = false;       // unplugged: its driver forgets the setup
            }
            ::close(fd);
        }
        readAdc(part);

        std::lock_guard<std::mutex> guard(lock);
        latest.touch = std::move(part.touch);
        latest.i2cOpen = part.i2cOpen;
        latest.i2cError = std::move(part.i2cError);
        latest.i2cAddresses = std::move(part.i2cAddresses);
        latest.neoPresent = part.neoPresent;
        latest.neoProduct = part.neoProduct;
        latest.neoValue = part.neoValue;
        latest.adcPresent = part.adcPresent;
        latest.adcNode = std::move(part.adcNode);
        latest.adcAddress = part.adcAddress;
        latest.adcFullScale = part.adcFullScale;
        latest.adc = part.adc;
        latest.scanned = true;
    }
}

void ControlProbe::runSpiIn()
{
    while (waitTurn(passEvery, true)) {
        Snapshot part;
        readHat(part, hatConfigured, spiBus);
        const bool taken = dacSelectTaken();

        std::lock_guard<std::mutex> guard(lock);
        latest.hatPresent = part.hatPresent;
        latest.hatError = std::move(part.hatError);
        latest.hatId = part.hatId;
        latest.hatVolts = part.hatVolts;
        latest.hatClipped = part.hatClipped;
        latest.dacSelectTaken = taken;
    }
}

void ControlProbe::runDacOut()
{
    std::unique_lock<std::mutex> guard(lock);
    while (!stopping) {
        wake.wait(guard, [this] { return stopping || dacDirty[0] || dacDirty[1]; });
        for (int c = 0; c < 2 && !stopping; ++c) {
            if (!dacDirty[static_cast<std::size_t>(c)]) continue;
            const double volts = dacPending[static_cast<std::size_t>(c)];
            dacDirty[static_cast<std::size_t>(c)] = false;
            guard.unlock();
            const std::string error = writeDac(c, volts, spiBus);
            guard.lock();
            latest.dacError = error;
            if (error.empty()) {
                latest.dacVolts[static_cast<std::size_t>(c)] = volts;
                latest.dacWritten[static_cast<std::size_t>(c)] = true;
            }
        }
    }
}
