#include "Tascam.hpp"

#include <alsa/asoundlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
struct FieldInfo { const char* name; Tascam::Range range; };
// the driver's controls (sound/usb/mixer_us16x08.c) and their ranges and defaults
constexpr FieldInfo fields[Tascam::fieldCount] = {
    {"Line Volume", {0, 133, 127}},            {"Pan Left-Right Volume", {0, 255, 127}},
    {"Mute Switch", {0, 1, 0}},                {"Phase Switch", {0, 1, 0}},
    {"EQ Switch", {0, 1, 0}},
    {"EQ Low Volume", {0, 24, 12}},            {"EQ Low Frequency", {0, 31, 5}},
    {"EQ MidLow Volume", {0, 24, 12}},         {"EQ MidLow Frequency", {0, 63, 14}},     {"EQ MidLow Q", {0, 6, 2}},
    {"EQ MidHigh Volume", {0, 24, 12}},        {"EQ MidHigh Frequency", {0, 63, 27}},    {"EQ MidHigh Q", {0, 6, 2}},
    {"EQ High Volume", {0, 24, 12}},           {"EQ High Frequency", {0, 31, 15}},
    {"Compressor Switch", {0, 1, 0}},
    {"Compressor Threshold Volume", {0, 32, 32}}, {"Compressor Ratio", {0, 14, 0}},
    {"Compressor Attack", {0, 198, 0}},        {"Compressor Release", {0, 99, 0}},
    {"Compressor Volume", {0, 20, 0}},
};
constexpr FieldInfo masters[Tascam::masterCount] = {
    {"Master Volume", {0, 133, 127}}, {"Master Mute Switch", {0, 1, 0}},
    {"DSP Bypass Switch", {0, 1, 0}}, {"Buss Out Switch", {0, 1, 0}},
};
// the ratio table's bytes as the driver sends them, tenths (255: limiting)
constexpr int ratios[15] = {10, 11, 13, 15, 17, 20, 25, 30, 35, 40, 50, 60, 80, 160, 255};
}  // namespace

Tascam::Range Tascam::range(Field f) { return fields[std::clamp(static_cast<int>(f), 0, fieldCount - 1)].range; }
Tascam::Range Tascam::masterRange(Master m) { return masters[std::clamp(static_cast<int>(m), 0, masterCount - 1)].range; }
const char* Tascam::fieldName(Field f) { return fields[std::clamp(static_cast<int>(f), 0, fieldCount - 1)].name; }
const char* Tascam::fieldKey(Field f)
{
    static const char* keys[fieldCount] = {"fader", "pan", "mute", "phase", "eq", "eqlg", "eqlf", "eqmlg", "eqmlf", "eqmlq",
                                           "eqmhg", "eqmhf", "eqmhq", "eqhg", "eqhf", "comp", "thr", "ratio", "att", "rel", "gain"};
    return keys[std::clamp(static_cast<int>(f), 0, fieldCount - 1)];
}

const char* Tascam::masterName(Master m) { return masters[std::clamp(static_cast<int>(m), 0, masterCount - 1)].name; }

const char* Tascam::routeName(int r)
{
    static const char* names[routeCount] = {"MIX L", "MIX R", "PC 1", "PC 2", "PC 3", "PC 4", "PC 5", "PC 6", "PC 7", "PC 8"};
    return names[std::clamp(r, 0, routeCount - 1)];
}

float Tascam::faderDb(int v) { return static_cast<float>(v - 127); }
float Tascam::eqGainDb(int v) { return static_cast<float>(v - 12); }
float Tascam::eqFreqHz(Field band, int v)
{
    // the panel's ranges, stepped evenly in octaves: LOW 32 Hz - 1.6 kHz, the mids 32 Hz - 18 kHz,
    // HIGH 1.7 - 18 kHz
    switch (band) {
    case eqLowFreq: return 32.0f * std::pow(1600.0f / 32.0f, static_cast<float>(v) / 31.0f);
    case eqHighFreq: return 1700.0f * std::pow(18000.0f / 1700.0f, static_cast<float>(v) / 31.0f);
    default: return 32.0f * std::pow(18000.0f / 32.0f, static_cast<float>(v) / 63.0f);
    }
}
float Tascam::eqQ(int v) { return 16.0f / std::pow(2.0f, static_cast<float>(v)); }   // 0: Q 16 (narrow) .. 6: Q 0.25
float Tascam::thresholdDb(int v) { return static_cast<float>(v - 32); }
float Tascam::ratio(int v) { return static_cast<float>(ratios[std::clamp(v, 0, 14)]) / 10.0f; }
float Tascam::attackMs(int v) { return static_cast<float>(v + 2); }
float Tascam::releaseMs(int v) { return static_cast<float>(v + 1) * 10.0f; }

Tascam::Tascam()
{
    for (int c = 0; c < channels; ++c)
        for (int f = 0; f < fieldCount; ++f) {
            strip[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].store(fields[f].range.def);
            dirty[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].store(false);
        }
    for (int m = 0; m < masterCount; ++m) {
        master[static_cast<std::size_t>(m)].store(masters[m].range.def);
        masterDirty[static_cast<std::size_t>(m)].store(false);
    }
    // every line out the core's channel of the same number (the core places MAIN and the rest)
    for (int o = 0; o < outputs; ++o) {
        routes[static_cast<std::size_t>(o)].store(o + 2);
        routeDirty[static_cast<std::size_t>(o)].store(false);
    }
    for (std::atomic<float>& m : meters) m.store(0.0f);
}

Tascam::~Tascam() { stop(); }

int Tascam::findCard()
{
    int c = -1;
    while (snd_card_next(&c) == 0 && c >= 0) {
        char* id = nullptr;
        char* name = nullptr;
        bool match = false;
        if (snd_card_get_name(c, &name) == 0 && name) {
            match = std::strstr(name, "US-16x08") != nullptr || std::strstr(name, "US16x08") != nullptr;
            std::free(name);
        }
        if (!match) {
            snd_ctl_t* h = nullptr;
            char dev[16];
            std::snprintf(dev, sizeof dev, "hw:%d", c);
            if (snd_ctl_open(&h, dev, SND_CTL_NONBLOCK) == 0) {
                snd_ctl_card_info_t* info;
                snd_ctl_card_info_alloca(&info);
                if (snd_ctl_card_info(h, info) == 0) match = std::strcmp(snd_ctl_card_info_get_id(info), "US16x08") == 0;
                snd_ctl_close(h);
            }
        }
        (void)id;
        if (match) return c;
    }
    return -1;
}

void Tascam::start()
{
    if (running.exchange(true)) return;
    thread = std::thread([this] { run(); });
}

void Tascam::stop()
{
    if (!running.exchange(false)) return;
    if (thread.joinable()) thread.join();
    close();
}

void Tascam::set(int c, Field f, int value)
{
    if (c < 0 || c >= channels || f < 0 || f >= fieldCount) return;
    const Range r = range(f);
    value = std::clamp(value, r.min, r.max);
    if (strip[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].exchange(value) == value) return;
    dirty[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].store(true, std::memory_order_release);
    anyDirty.store(true, std::memory_order_release);
}

int Tascam::get(int c, Field f) const
{
    if (c < 0 || c >= channels || f < 0 || f >= fieldCount) return 0;
    return strip[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].load(std::memory_order_relaxed);
}

void Tascam::setMaster(Master m, int value)
{
    if (m < 0 || m >= masterCount) return;
    const Range r = masterRange(m);
    value = std::clamp(value, r.min, r.max);
    if (master[static_cast<std::size_t>(m)].exchange(value) == value) return;
    masterDirty[static_cast<std::size_t>(m)].store(true, std::memory_order_release);
    anyDirty.store(true, std::memory_order_release);
}

int Tascam::getMaster(Master m) const { return m >= 0 && m < masterCount ? master[static_cast<std::size_t>(m)].load() : 0; }

void Tascam::setRoute(int o, int r)
{
    if (o < 0 || o >= outputs) return;
    r = std::clamp(r, 0, routeCount - 1);
    if (routes[static_cast<std::size_t>(o)].exchange(r) == r) return;
    routeDirty[static_cast<std::size_t>(o)].store(true, std::memory_order_release);
    anyDirty.store(true, std::memory_order_release);
}

int Tascam::route(int o) const { return o >= 0 && o < outputs ? routes[static_cast<std::size_t>(o)].load() : 0; }

float Tascam::meter(int i) const { return i >= 0 && i < 18 ? meters[static_cast<std::size_t>(i)].load(std::memory_order_relaxed) : 0.0f; }
float Tascam::reduction(int c) const
{
    return c >= 0 && c < channels ? meters[static_cast<std::size_t>(18 + c)].load(std::memory_order_relaxed) : 0.0f;
}

bool Tascam::open()
{
    const int c = findCard();
    if (c < 0) return false;
    char dev[16];
    std::snprintf(dev, sizeof dev, "hw:%d", c);
    snd_ctl_t* h = nullptr;
    if (snd_ctl_open(&h, dev, 0) != 0) return false;
    ctl = h;
    card.store(c, std::memory_order_relaxed);
    connected.store(true, std::memory_order_relaxed);
    std::printf("tascam: US-16x08 on card %d\n", c);
    return true;
}

void Tascam::close()
{
    if (ctl) snd_ctl_close(static_cast<snd_ctl_t*>(ctl));
    ctl = nullptr;
    connected.store(false, std::memory_order_relaxed);
    card.store(-1, std::memory_order_relaxed);
}

bool Tascam::write(const char* name, int index, int value)
{
    if (!ctl) return false;
    snd_ctl_elem_value_t* v;
    snd_ctl_elem_value_alloca(&v);
    snd_ctl_elem_value_set_interface(v, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_value_set_name(v, name);
    snd_ctl_elem_value_set_index(v, static_cast<unsigned>(index));
    if (std::strcmp(name, "Line Out Route") == 0) snd_ctl_elem_value_set_enumerated(v, 0, static_cast<unsigned>(value));
    else if (std::strstr(name, "Switch")) snd_ctl_elem_value_set_boolean(v, 0, value != 0);
    else snd_ctl_elem_value_set_integer(v, 0, value);
    const int err = snd_ctl_elem_write(static_cast<snd_ctl_t*>(ctl), v);
    return err >= 0;
}

void Tascam::sendAll()
{
    // the device keeps nothing: everything, as it is here
    for (int m = 0; m < masterCount; ++m) write(masters[m].name, 0, master[static_cast<std::size_t>(m)].load());
    for (int o = 0; o < outputs; ++o) write("Line Out Route", o, routes[static_cast<std::size_t>(o)].load());
    for (int c = 0; c < channels; ++c)
        for (int f = 0; f < fieldCount; ++f) write(fields[f].name, c, strip[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].load());
    for (auto& row : dirty) for (std::atomic<bool>& d : row) d.store(false);
    for (std::atomic<bool>& d : masterDirty) d.store(false);
    for (std::atomic<bool>& d : routeDirty) d.store(false);
}

void Tascam::readMeters()
{
    snd_ctl_elem_value_t* v;
    snd_ctl_elem_value_alloca(&v);
    snd_ctl_elem_value_set_interface(v, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_value_set_name(v, "Level Meter");
    if (snd_ctl_elem_read(static_cast<snd_ctl_t*>(ctl), v) < 0) {
        close();   // gone (unplugged): look for it again
        return;
    }
    for (int i = 0; i < 34; ++i)
        meters[static_cast<std::size_t>(i)].store(static_cast<float>(snd_ctl_elem_value_get_integer(v, static_cast<unsigned>(i))) / 32767.0f,
                                                  std::memory_order_relaxed);
}

void Tascam::run()
{
    using namespace std::chrono_literals;
    int sinceLook = 1000;
    while (running.load()) {
        if (!ctl) {
            // look for it every two seconds; found, it gets the whole state
            if (sinceLook++ >= 66) {
                sinceLook = 0;
                if (open()) sendAll();
            }
            std::this_thread::sleep_for(30ms);
            continue;
        }
        if (anyDirty.exchange(false, std::memory_order_acq_rel)) {
            for (int m = 0; m < masterCount; ++m)
                if (masterDirty[static_cast<std::size_t>(m)].exchange(false)) write(masters[m].name, 0, master[static_cast<std::size_t>(m)].load());
            for (int o = 0; o < outputs; ++o)
                if (routeDirty[static_cast<std::size_t>(o)].exchange(false)) write("Line Out Route", o, routes[static_cast<std::size_t>(o)].load());
            for (int c = 0; c < channels; ++c)
                for (int f = 0; f < fieldCount; ++f)
                    if (dirty[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].exchange(false))
                        write(fields[f].name, c, strip[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)].load());
        }
        // the meters: the driver reads them from the device in turns, a call a turn
        readMeters();
        std::this_thread::sleep_for(8ms);
    }
}
