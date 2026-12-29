#include "BtHeadphones.hpp"

#include "Asrc.hpp"
#include "CORE/Realtime.hpp"

#include <algorithm>
#include <alsa/asoundlib.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dbus/dbus.h>
#include <memory>
#include <pthread.h>
#include <vector>

/// @file BtHeadphones.cpp
/// @brief BlueALSA's PCM, and the thread that feeds it.

namespace {
using Clock = std::chrono::steady_clock;
constexpr int looksEach = 4;                          // for headphones just chosen, or lost
constexpr auto lookEvery = std::chrono::seconds(20);  // one try holds the radio some 5 s
constexpr unsigned periodUs = 10000, bufferUs = 80000;
constexpr int threadPriority = 40;                    // under the engine, over the screen

/// Whether BlueALSA has a playback PCM for a device. Asked before opening it: a PCM that is not
/// there costs lines in the log each time.
class BlueAlsa {
public:
    ~BlueAlsa() { close(); }
    bool has(const std::string& address)
    {
        if (!bus) {
            bus = dbus_bus_get_private(DBUS_BUS_SYSTEM, nullptr);
            if (!bus) return false;
            dbus_connection_set_exit_on_disconnect(bus, FALSE);
        }
        DBusMessage* m = dbus_message_new_method_call("org.bluealsa", "/org/bluealsa", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
        DBusMessage* r = dbus_connection_send_with_reply_and_block(bus, m, 2000, nullptr);
        dbus_message_unref(m);
        if (!r) {
            if (!dbus_connection_get_is_connected(bus)) close();
            return false;
        }
        std::string device = "dev_" + address;   // /org/bluealsa/hci0/dev_AA_BB_CC_DD_EE_FF/a2dpsrc/sink
        std::replace(device.begin(), device.end(), ':', '_');
        bool found = false;
        DBusMessageIter top, objects;
        if (dbus_message_iter_init(r, &top) && dbus_message_iter_get_arg_type(&top) == DBUS_TYPE_ARRAY)
            for (dbus_message_iter_recurse(&top, &objects); dbus_message_iter_get_arg_type(&objects) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&objects)) {
                DBusMessageIter object;
                const char* path = "";
                dbus_message_iter_recurse(&objects, &object);
                dbus_message_iter_get_basic(&object, &path);
                found = found || (std::strstr(path, device.c_str()) && std::strstr(path, "/a2dpsrc/sink"));
            }
        dbus_message_unref(r);
        return found;
    }

private:
    void close()
    {
        if (!bus) return;
        dbus_connection_close(bus);
        dbus_connection_unref(bus);
        bus = nullptr;
    }
    DBusConnection* bus = nullptr;
};

/// The headphones' PCM, 16 bit stereo at the rate they run at. @return 0 or ALSA's error.
int openPcm(const std::string& name, snd_pcm_t*& pcm, unsigned& rate, snd_pcm_uframes_t& period)
{
    pcm = nullptr;
    int e = snd_pcm_open(&pcm, name.c_str(), SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK);
    if (e < 0) return e;
    snd_pcm_hw_params_t* hw;
    snd_pcm_hw_params_alloca(&hw);
    snd_pcm_sw_params_t* sw;
    snd_pcm_sw_params_alloca(&sw);
    snd_pcm_uframes_t buffer = 0;
    unsigned p = periodUs, b = bufferUs;
    rate = 48000;
    const auto ok = [&](int r) { return (e = std::min(r, 0)) == 0; };
    if (ok(snd_pcm_hw_params_any(pcm, hw)) && ok(snd_pcm_hw_params_set_rate_resample(pcm, hw, 0)) &&   // the resampling is ours
        ok(snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) && ok(snd_pcm_hw_params_set_format(pcm, hw, SND_PCM_FORMAT_S16)) &&
        ok(snd_pcm_hw_params_set_channels(pcm, hw, 2)) && ok(snd_pcm_hw_params_set_rate_near(pcm, hw, &rate, nullptr)) &&
        ok(snd_pcm_hw_params_set_period_time_near(pcm, hw, &p, nullptr)) && ok(snd_pcm_hw_params_set_buffer_time_near(pcm, hw, &b, nullptr)) &&
        ok(snd_pcm_hw_params(pcm, hw)) && ok(snd_pcm_hw_params_get_period_size(hw, &period, nullptr)) && ok(snd_pcm_hw_params_get_buffer_size(hw, &buffer)) &&
        ok(snd_pcm_sw_params_current(pcm, sw)) && ok(snd_pcm_sw_params_set_start_threshold(pcm, sw, buffer > period ? buffer - period : period)) &&
        ok(snd_pcm_sw_params_set_avail_min(pcm, sw, period)) && ok(snd_pcm_sw_params(pcm, sw)))
        return 0;
    snd_pcm_close(pcm);
    pcm = nullptr;
    return e;
}
}  // namespace

BtHeadphones::BtHeadphones(std::function<void(MasterTap*)> a, std::function<void(const std::string&)> c) : attach(std::move(a)), connect(std::move(c)) {}
BtHeadphones::~BtHeadphones() { stop(); }

void BtHeadphones::stop()
{
    {
        std::lock_guard<std::mutex> g(lock);
        stopping.store(true);
    }
    wake.notify_all();
    if (thread.joinable()) thread.join();
}

void BtHeadphones::choose(const std::string& address, const std::string& name, bool look)
{
    std::lock_guard<std::mutex> g(lock);
    if (stopping.load()) return;
    if (address != now.address) {
        now = Status{};
        now.address = address;
        now.phase = address.empty() ? Phase::off : Phase::waiting;
    }
    now.name = name;
    looks = look && !address.empty() ? looksEach : 0;
    if (!thread.joinable() && !address.empty()) {
        thread = std::thread([this] { run(); });
        pthread_setname_np(thread.native_handle(), "headphones");
    }
    wake.notify_all();
}

void BtHeadphones::leave()
{
    std::lock_guard<std::mutex> g(lock);
    looks = -1;   // not even when they are lost, which they are about to be
}

BtHeadphones::Status BtHeadphones::status() const
{
    std::lock_guard<std::mutex> g(lock);
    return now;
}

void BtHeadphones::demo()
{
    std::lock_guard<std::mutex> g(lock);
    now.phase = Phase::playing;
    now.address = "38:18:4C:00:11:22";
    now.name = "Studio headphones";
    now.rate = 48000;
    now.delayMs = 212.0f;
}

bool BtHeadphones::wanted(const std::string& address) const
{
    std::lock_guard<std::mutex> g(lock);
    return !stopping.load() && now.address == address;
}

void BtHeadphones::run()
{
    realtime::promote(threadPriority, "headphones");
    BlueAlsa blue;
    Clock::time_point nextLook{};
    std::string last;
    while (true) {
        std::string address;
        {
            std::unique_lock<std::mutex> g(lock);
            if (now.address.empty()) wake.wait(g, [&] { return stopping.load() || !now.address.empty(); });
            else wake.wait_for(g, std::chrono::seconds(1));
            if (stopping.load()) return;
            address = now.address;
        }
        if (address.empty()) continue;
        if (address != last) nextLook = Clock::time_point{};
        last = address;
        if (!pcmName.empty() || blue.has(address)) {
            if (play(address)) {
                std::lock_guard<std::mutex> g(lock);
                if (now.address == address && looks >= 0) looks = looksEach;   // out of range, perhaps: they may be back
                nextLook = Clock::now() + std::chrono::seconds(5);
            }
            continue;
        }
        bool look = false;
        {
            std::lock_guard<std::mutex> g(lock);
            if (now.address == address) now.error.clear();
            if (looks > 0 && Clock::now() >= nextLook) --looks, look = true;
        }
        if (look) {
            nextLook = Clock::now() + lookEvery;
            if (connect) connect(address);
        }
    }
}

bool BtHeadphones::play(const std::string& address)
{
    snd_pcm_t* pcm = nullptr;
    unsigned rate = 0;
    snd_pcm_uframes_t period = 0;
    if (const int e = openPcm(!pcmName.empty() ? pcmName : "bluealsa:DEV=" + address + ",PROFILE=a2dp", pcm, rate, period); e < 0) {
        std::lock_guard<std::mutex> g(lock);
        if (now.address == address) now.error = snd_strerror(e);
        return false;
    }
    std::string name;
    {
        std::lock_guard<std::mutex> g(lock);
        name = now.name;
        now.error.clear();
        now.gaps = 0;
        now.rate = rate;
        now.delayMs = 0.0f;
        if (now.address == address) now.phase = Phase::playing;
        looks = std::max(looks, 0);   // connected again: a DISCONNECT before is over
    }
    std::printf("headphones: playing to %s at %u Hz\n", name.empty() ? address.c_str() : name.c_str(), rate);

    std::unique_ptr<AsrcStream<2>> stream;
    unsigned engineRate = 0, gaps = 0;
    MasterTap::Block block;
    std::vector<float> in, out(static_cast<std::size_t>(period) * 2);
    std::vector<std::int16_t> samples(out.size());
    float gain = 0.0f, delay = 0.0f;   // comes in from silence
    Clock::time_point progress = Clock::now(), said{};
    int error = 0;
    tap.clear();
    attach(&tap);
    while (wanted(address)) {
        while (tap.pop(block, in)) {
            if (!stream || engineRate != block.rate) {
                engineRate = block.rate;
                stream = std::make_unique<AsrcStream<2>>(rate < engineRate ? 0.5 * rate / engineRate : 0.48);
            }
            stream->push(in.data(), block.frames);
        }
        snd_pcm_sframes_t room = snd_pcm_avail_update(pcm);
        if (room == -EPIPE || room == -ESTRPIPE) {   // it ran out: start again
            ++gaps;
            error = snd_pcm_recover(pcm, static_cast<int>(room), 1);
            if (error < 0) break;
            continue;
        }
        if (room < 0) {
            error = static_cast<int>(room);
            break;
        }
        if (Clock::now() - progress > std::chrono::seconds(3)) {   // connected, but nothing taken
            error = -ETIMEDOUT;
            break;
        }
        if (static_cast<snd_pcm_uframes_t>(room) < period) {
            error = snd_pcm_wait(pcm, 100);
            if (error < 0 && error != -EPIPE && error != -ESTRPIPE) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));   // never a spin at this priority, whatever the driver says
            continue;
        }
        if (stream) stream->pull(out.data(), static_cast<unsigned>(period), static_cast<double>(engineRate) / rate, static_cast<double>(period) / rate);
        else std::fill(out.begin(), out.end(), 0.0f);
        const float l = level.load(std::memory_order_relaxed), step = (l * l - gain) / static_cast<float>(period);
        for (std::size_t i = 0; i < period; ++i) {
            gain += step;
            for (std::size_t c = 0; c < 2; ++c)
                samples[i * 2 + c] = static_cast<std::int16_t>(std::lrint(std::clamp(out[i * 2 + c] * gain, -1.0f, 1.0f) * 32767.0f));
        }
        const snd_pcm_sframes_t wrote = snd_pcm_writei(pcm, samples.data(), period);
        if (wrote < 0 && wrote != -EPIPE && wrote != -ESTRPIPE && wrote != -EAGAIN) {
            error = static_cast<int>(wrote);
            break;
        }
        if (wrote > 0) progress = Clock::now();
        else std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (Clock::now() - said > std::chrono::milliseconds(250)) {
            said = Clock::now();
            snd_pcm_sframes_t behind = 0;
            if (snd_pcm_delay(pcm, &behind) == 0 && behind > 0) {
                const float ms = 1000.0f * (static_cast<float>(behind) / static_cast<float>(rate) +
                                            (stream ? stream->level.load(std::memory_order_relaxed) / static_cast<float>(engineRate) : 0.0f));
                delay = delay == 0.0f ? ms : delay + 0.2f * (ms - delay);
            }
            std::lock_guard<std::mutex> g(lock);
            if (now.address == address) {
                now.delayMs = delay;
                now.gaps = gaps + (stream ? stream->dry.load(std::memory_order_relaxed) + stream->over.load(std::memory_order_relaxed) : 0);
            }
        }
    }
    attach(nullptr);
    snd_pcm_drop(pcm);
    snd_pcm_close(pcm);
    std::printf("headphones: stopped (%s), %u gaps\n", error < 0 ? snd_strerror(error) : "let go", status().gaps);
    std::lock_guard<std::mutex> g(lock);
    if (now.address == address) now.phase = Phase::waiting;
    return true;
}
