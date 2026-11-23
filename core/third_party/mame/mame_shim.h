// groovecan: just enough of MAME's device framework for its sound chip devices to build as
// they are, without the rest of MAME. A device runs on its own: the owner (src/ChipSpeech.cpp)
// moves its clock on, fires its timers and asks it for samples through a sound_stream of its
// own. Nothing here is from MAME; the devices built with it are (BSD-3-Clause).
#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;
using s64 = std::int64_t;
using offs_t = u32;

#define ATTR_COLD
#define NAME(x) x
#define STRUCT_MEMBER(s, m) s
#define FUNC(f) &f, #f
#define DEVICE_SELF ""
#define DECLARE_DEVICE_TYPE(Type, Class) constexpr int Type = 0;
#define DEFINE_DEVICE_TYPE(Type, Class, Short, Full)
#define TIMER_CALLBACK_MEMBER(name) void name(s32 param)
#define ALLOW_SAVE_TYPE(x)
// ROM definitions belong to the MAME build; here the owner hands the device its ROM
struct tiny_rom_entry { int unused; };
#define ROM_START(name) [[maybe_unused]] static const tiny_rom_entry rom_##name[] = {
#define ROM_END {0} };
#define ROM_NAME(name) rom_##name
#define ROM_REGION(...) {0},
#define ROM_REGION64_LE(...) {0},
#define ROM_LOAD(...) {0},
#define CRC(x)
#define SHA1(x)
#define ASSERT_LINE 1
#define CLEAR_LINE 0

template <typename T> constexpr T BIT(T x, int n) { return (x >> n) & T(1); }
template <typename T> constexpr T BIT(T x, int n, int w) { return (x >> n) & ((T(1) << w) - 1); }
template <typename T, typename... U> constexpr T bitswap(T val, U... b)
{
    T r = 0;
    for (int bit : {int(b)...}) r = (r << 1) | BIT(val, bit);
    return r;
}
template <int N, typename T, typename... U> constexpr T bitswap(T val, U... b) { return bitswap(val, b...); }
namespace util {
template <typename T> constexpr std::make_signed_t<T> sext(T v, unsigned bits) { return std::make_signed_t<T>(v << (sizeof(T) * 8 - bits)) >> (sizeof(T) * 8 - bits); }
}

/// @brief Time, in seconds (as a double: plenty for a sound chip's timers).
struct attotime {
    double s = 0.0;
    static attotime from_ticks(u64 t, u32 clk) { return {clk ? double(t) / clk : 0.0}; }
    static attotime from_hz(double hz) { return {hz > 0 ? 1.0 / hz : 0.0}; }
    static attotime from_usec(u64 us) { return {us * 1e-6}; }
    static attotime from_double(double d) { return {d}; }
    static const attotime never, zero;
    bool is_never() const { return std::isinf(s); }
    u64 as_ticks(u32 clk) const { return is_never() ? ~u64(0) : u64(s * clk + 0.5); }
    double as_double() const { return s; }
    std::string to_string() const { return std::to_string(s); }
    attotime operator+(const attotime& o) const { return {s + o.s}; }
    attotime operator-(const attotime& o) const { return {s - o.s}; }
    bool operator>(const attotime& o) const { return s > o.s; }
    bool operator<(const attotime& o) const { return s < o.s; }
    bool operator>=(const attotime& o) const { return s >= o.s; }
    bool operator<=(const attotime& o) const { return s <= o.s; }
    bool operator==(const attotime& o) const { return s == o.s; }
    bool operator!=(const attotime& o) const { return s != o.s; }
};
inline const attotime attotime::never{std::numeric_limits<double>::infinity()};
inline const attotime attotime::zero{0.0};

struct running_machine {
    double now = 0.0;
    u32 seed = 0x12345678;
    attotime time() const { return {now}; }
    bool side_effects_disabled() const { return false; }
    u32 rand() { return seed = seed * 1103515245u + 12345u, (seed >> 8) & 0xffffff; }
    std::string describe_context() const { return {}; }
    std::string basename() const { return {}; }
};

class emu_timer {
public:
    std::function<void(s32)> callback;
    running_machine* machine = nullptr;
    double at = std::numeric_limits<double>::infinity(), period = std::numeric_limits<double>::infinity();
    s32 prm = 0;
    bool enabled = true;
    void adjust(attotime start, s32 param = 0, attotime per = attotime::never)
    {
        at = machine->now + start.s;
        prm = param;
        period = per.s;
        enabled = true;
    }
    void enable(bool on = true) { enabled = on; }
    attotime expire() const { return enabled ? attotime{at} : attotime::never; }
    attotime remaining() const { return enabled ? attotime{std::max(0.0, at - machine->now)} : attotime::never; }
    s32 param() const { return prm; }
};

/// @brief One stream's worth of samples, for a device's sound_stream_update.
class sound_stream {
public:
    using sample_t = float;
    float* out = nullptr;
    int count = 0;
    u32 rate = 0;
    int samples() const { return count; }
    void put(int, int i, float v) { out[i] = v; }
    void put_clamp(int, int i, float v, float range = 1.0f) { out[i] = std::clamp(v, -range, range) / range; }
    void put_int(int, int i, s32 v, s32 range) { out[i] = float(v) / float(range); }
    void put_int_clamp(int, int i, s32 v, s32 range) { out[i] = float(std::clamp(v, -range, range - 1)) / float(range); }
    void add_int(int, int i, s32 v, s32 range) { out[i] += float(v) / float(range); }
    float get(int, int) const { return 0.0f; }
    void update() {}
    void set_sample_rate(u32 r) { rate = r; }
    u32 sample_rate() const { return rate; }
};

[[noreturn]] inline void fatalerror(const char* why, ...) { throw std::runtime_error(why); }
struct machine_config {};
using device_type = int;

/// @brief A callback the owner may bind (a function of the line state); unbound, it does nothing.
template <typename... A>
struct devcb_base {
    std::function<void(A...)> fn;
    template <typename T> explicit devcb_base(T&) {}
    template <typename T, typename D> devcb_base(T&, D) {}
    bool isunset() const { return !fn; }
    std::function<void(A...)>& bind() { return fn; }
    void operator()(A... a) { if (fn) fn(a...); }
};
using devcb_write_line = devcb_base<int>;
struct devcb_write8 {
    std::function<void(u8)> fn;
    template <typename T> explicit devcb_write8(T&) {}
    template <typename T, typename D> devcb_write8(T&, D) {}
    bool isunset() const { return !fn; }
    std::function<void(u8)>& bind() { return fn; }
    void operator()(u8 d) { if (fn) fn(d); }
    void operator()(offs_t, u8 d) { if (fn) fn(d); }
};
struct devcb_read_line {
    std::function<int()> fn;
    template <typename T> explicit devcb_read_line(T&) {}
    template <typename T, typename D> devcb_read_line(T&, D) {}
    bool isunset() const { return !fn; }
    std::function<int()>& bind() { return fn; }
    int operator()() { return fn ? fn() : 0; }
};
struct devcb_read8 {
    std::function<u8()> fn;
    template <typename T> explicit devcb_read8(T&) {}
    template <typename T, typename D> devcb_read8(T&, D) {}
    bool isunset() const { return !fn; }
    std::function<u8()>& bind() { return fn; }
    u8 operator()() { return fn ? fn() : 0; }
    u8 operator()(offs_t) { return fn ? fn() : 0; }
};

/// @brief A ROM the owner hands over (required_region_ptr / required_memory_region alike).
struct memory_region {
    const u8* data = nullptr;
    u32 size = 0;
    const u8* base() const { return data; }
    u32 bytes() const { return size; }
};
/// @brief The ROM the next device constructed gets: set by the owner just before.
inline memory_region* shimRegion = nullptr;
template <typename T>
struct required_region_ptr {
    memory_region* region = nullptr;
    template <typename D> required_region_ptr(D&, const char*) : region(shimRegion) {}
    const T& operator[](std::size_t i) const { return reinterpret_cast<const T*>(region->data)[i]; }
    const T* target() const { return reinterpret_cast<const T*>(region->data); }
    u32 bytes() const { return region->size; }
    u32 length() const { return region->size / sizeof(T); }
    operator const T*() const { return target(); }
};
struct required_memory_region {
    memory_region* region = nullptr;
    template <typename D> required_memory_region(D&, const char*) : region(shimRegion) {}
    memory_region* operator->() const { return region; }
};

class device_t {
public:
    device_t(const machine_config&, device_type, const char*, device_t*, u32 clk) : m_clock(clk) {}
    virtual ~device_t() = default;
    u32 clock() const { return m_clock; }
    u32 unscaled_clock() const { return m_clock; }
    void set_unscaled_clock(u32 c)
    {
        m_clock = c;
        device_clock_changed();
    }
    void set_clock(u32 c) { set_unscaled_clock(c); }
    running_machine& machine() { return m_machine; }
    const running_machine& machine() const { return m_machine; }
    attotime clocks_to_attotime(u64 c) const { return attotime::from_ticks(c, m_clock); }
    u64 attotime_to_clocks(const attotime& t) const { return t.as_ticks(m_clock); }
    template <typename T> void save_item(T&&) {}
    template <typename T> void save_item(T&&, const char*) {}
    template <typename T, typename N> void save_pointer(T&&, N) {}
    void logerror(const char*, ...) const {}
    template <typename T> emu_timer* timer_alloc(void (T::*fn)(s32), const char*, T* obj)
    {
        timers.push_back(std::make_unique<emu_timer>());
        emu_timer* t = timers.back().get();
        t->machine = &m_machine;
        t->callback = [obj, fn](s32 p) { (obj->*fn)(p); };
        return t;
    }
    virtual const tiny_rom_entry* device_rom_region() const { return nullptr; }
    virtual void device_start() {}
    virtual void device_reset() {}
    virtual void device_clock_changed() {}
    virtual void device_post_load() {}
    void reset() { device_reset(); }
    /// @brief Start the device as MAME would (for the owner).
    void startDevice() { device_start(); device_reset(); }

    // --- for the owner ------------------------------------------------------------------
    std::vector<std::unique_ptr<emu_timer>> timers;
    /// @brief The earliest pending timer, in seconds from now (infinity for none).
    double nextTimer() const
    {
        double t = std::numeric_limits<double>::infinity();
        for (const auto& x : timers)
            if (x->enabled) t = std::min(t, x->at);
        return t - m_machine.now;
    }
    /// @brief Move the clock on by @p seconds, firing the timers due on the way.
    void advance(double seconds)
    {
        const double end = m_machine.now + seconds;
        for (;;) {
            emu_timer* due = nullptr;
            for (const auto& x : timers)
                if (x->enabled && x->at <= end && (!due || x->at < due->at)) due = x.get();
            if (!due) break;
            m_machine.now = std::max(m_machine.now, due->at);
            if (std::isinf(due->period)) due->enabled = false, due->at = std::numeric_limits<double>::infinity();
            else due->at += due->period;
            due->callback(due->prm);
        }
        m_machine.now = end;
    }

protected:
    u32 m_clock;
    running_machine m_machine;
};

class device_sound_interface {
public:
    device_sound_interface(const machine_config&, device_t&) {}
    virtual ~device_sound_interface() = default;
    sound_stream* stream_alloc(int, int, u32 rate)
    {
        own.set_sample_rate(rate);
        return &own;
    }
    virtual void sound_stream_update(sound_stream& stream) = 0;
    sound_stream own;   ///< the owner reads the rate here
};
