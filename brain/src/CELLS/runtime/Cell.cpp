#include "Cell.hpp"
#include "cell/Lock.hpp"

#include <algorithm>
#include <bitset>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>

/// @file Cell.cpp
/// @brief The runtime every cell links: see Cell.hpp and cell/Abi.hpp.

namespace cell {

namespace {

std::atomic<bool> leaving{false};
Shared* starting = nullptr;   ///< The core's memory until the cell is ready (@ref alive).

void copyName(char* to, std::size_t size, const char* from) { std::snprintf(to, size, "%s", from ? from : ""); }

/// @brief Close every descriptor the core left open by mistake, but 0-2 and the memory.
void closeOthers(int keep)
{
    for (int fd = 3; fd < 1024; ++fd)
        if (fd != keep)
            close(fd);
}

/// @brief Touch the stack a realtime thread will use, so its pages are there (mlockall keeps them).
void prefaultStack()
{
    volatile char stack[64 * 1024];
    for (std::size_t i = 0; i < sizeof stack; i += 4096) stack[i] = 0;
}

/// @brief The values' words. @p told: the values they were last written for, to write only what has moved since;
///        null for all of them. Hundreds of words take longer than some cells' sound.
void writeTexts(Instance& in, const Processor& p, const Descriptor& d, const float* values, const float* told = nullptr)
{
    std::bitset<maxParams> moved;
    if (told) {
        for (std::uint32_t i = 0; i < d.paramCount; ++i)
            if (told[i] != values[i]) moved[static_cast<std::size_t>(std::clamp(p.wordsWith(static_cast<int>(i)), 0, maxParams - 1))] = true;
        if (moved.none()) return;
    }
    const std::uint32_t s = in.textSeq.load(std::memory_order_relaxed);
    in.textSeq.store(s + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    for (std::uint32_t i = 0; i < d.paramCount; ++i) {
        if (told && !moved[static_cast<std::size_t>(std::clamp(p.wordsWith(static_cast<int>(i)), 0, maxParams - 1))]) continue;
        char t[textSize] = {};
        const ParamInfo& info = d.params[i];   // the default text: an option's name, a value's number
        if (info.kind == option && info.options > 0) {
            const long o = std::clamp(std::lround(values[i]), 0L, static_cast<long>(info.options) - 1);
            std::snprintf(t, sizeof t, "%s", info.optionNames[o]);
        } else {
            std::snprintf(t, sizeof t, "%.2f", static_cast<double>(values[i]));
        }
        p.paramText(static_cast<int>(i), values[i], t, sizeof t);
        std::memcpy(in.text[i], t, sizeof t);
        in.stands[i].store(p.stands(static_cast<int>(i), values[i]), std::memory_order_relaxed);
    }
    in.textSeq.store(s + 2, std::memory_order_release);
}

/// @brief The values: the core's where it has set them, the defaults elsewhere.
void loadParams(Instance& in, const Descriptor& d, float* values, std::uint32_t& seen)
{
    seen = in.paramGen.load(std::memory_order_acquire);
    std::uint64_t set[setWords];
    for (int w = 0; w < setWords; ++w) set[w] = in.paramSet[w].load(std::memory_order_relaxed);
    for (std::uint32_t i = 0; i < d.paramCount; ++i)
        values[i] = (set[i / 64] >> (i % 64)) & 1u ? in.param[i].load(std::memory_order_relaxed) : d.params[i].def;
}

float rest(const MeterInfo& m) { return m.kind == gain ? 1.0f : 0.0f; }

/// @brief The values as set, each moved by the block's modulation (mod: units of its range).
void modulate(const Processor& of, const Descriptor& d, const float* values, const float* mod, std::uint64_t mask, float* out)
{
    for (std::uint32_t i = 0; i < d.paramCount; ++i) {
        float v = values[i];
        if (i < static_cast<std::uint32_t>(modParams) && ((mask >> i) & 1u)) {
            const ParamInfo& p = d.params[i];
            v = of.stands(static_cast<int>(i), v);
            if (p.kind == option) {
                const float top = static_cast<float>(p.options > 0 ? p.options - 1 : 1);
                v = std::clamp(std::round(v + mod[i] * top), 0.0f, top);
            } else {
                const float low = p.follows ? p.min + 1.0f : p.min;   // moved, it no longer follows
                v = std::clamp(v + mod[i] * (p.max - low), std::min(low, p.max), std::max(low, p.max));
            }
        }
        out[i] = v;
    }
}

/// @brief One instance's realtime thread: wait for a block, process it, stamp it.
void serve(Shared& shm, const Descriptor& d, int index, Processor& p, int priority, float rate)
{
    sched_param sp{};
    sp.sched_priority = priority;
    if (priority > 0 && pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0)
        std::fprintf(stderr, "cell %s: instance %d stays at normal priority\n", d.name, index + 1);
    prefaultStack();

    Instance& in = shm.instance[index];
    Lane& lane = in.lane;
    float values[maxParams];
    std::uint32_t seen = 0;
    loadParams(in, d, values, seen);
    p.traces = in.trace;
    p.setParams(values, static_cast<int>(d.paramCount));   // what has come since it was made
    writeTexts(in, p, d, values);
    float told[maxParams];   // the values the words are of
    std::copy_n(values, d.paramCount, told);
    const auto writeMoved = [&] { writeTexts(in, p, d, values, told), std::copy_n(values, d.paramCount, told); };
    float meters[maxMeters], reading[maxMeters];
    for (std::uint32_t m = 0; m < d.meterCount; ++m) {
        meters[m] = rest(d.meters[m]);
        in.meter[m].store(meters[m], std::memory_order_relaxed);
    }
    std::uint32_t take = in.meterTake.load(std::memory_order_acquire);
    // meters: start again from rest when the core has taken them
    const auto writeMeters = [&] {
        const std::uint32_t t = in.meterTake.load(std::memory_order_acquire);
        const bool taken = t != take;
        take = t;
        for (std::uint32_t m = 0; m < d.meterCount; ++m) reading[m] = rest(d.meters[m]);
        p.readMeters(reading, static_cast<int>(d.meterCount));
        for (std::uint32_t m = 0; m < d.meterCount; ++m) {
            const float base = taken ? rest(d.meters[m]) : meters[m];
            meters[m] = d.meters[m].kind == latest ? reading[m] : d.meters[m].kind == gain ? std::min(base, reading[m]) : std::max(base, reading[m]);
            in.meter[m].store(meters[m], std::memory_order_relaxed);
        }
    };
    MidiEvent midi[midiSlots], part[midiSlots];
    Locks locks;              // the parameter locks (cell/Lock.hpp)
    float locked[maxParams];
    float moved[maxParams];   // the values with the block's modulation
    bool modded = false;      // the block before was modulated
    std::uint32_t last = lane.request.load(std::memory_order_acquire);
    const timespec idle{0, 100 * 1000 * 1000};
    auto lastBlock = std::chrono::steady_clock::now();

    while (!leaving.load(std::memory_order_relaxed) && shm.stop.load(std::memory_order_acquire) == 0) {
        const std::uint32_t r = lane.request.load(std::memory_order_acquire);
        if (r == last) {
            // no block: take new values now all the same (the core wakes this thread for them), so
            // the texts follow the knobs with the transport stopped too
            if (in.paramGen.load(std::memory_order_acquire) != seen) {
                loadParams(in, d, values, seen);
                p.setParams(values, static_cast<int>(d.paramCount));
                writeMoved();
                continue;
            }
            // a cell's own work goes on without blocks, but never in between two of them
            if (std::chrono::steady_clock::now() - lastBlock > std::chrono::milliseconds(80)) {
                const bool more = p.idle();
                if (p.changed()) writeTexts(in, p, d, values);
                writeMeters();   // what they tell of that work, and levels back at rest
                if (more) continue;
            }
            futexWait(lane.request, last, &idle);
            continue;
        }
        last = r;   // the newest; any between were too late to matter
        Block& b = lane.block[r % pipelineDepth];
        lane.busy.store(r, std::memory_order_release);
        if (b.seq != r) {   // already written over by a newer block
            lane.busy.store(0, std::memory_order_release);
            continue;
        }

        const float sr = static_cast<float>(shm.sampleRate.load(std::memory_order_acquire));
        if (sr > 0.0f && sr != rate) {
            rate = sr;
            p.prepare(rate);
        }
        bool fresh = false;
        if (in.paramGen.load(std::memory_order_acquire) != seen) {
            loadParams(in, d, values, seen);
            fresh = true;
        }
        // the core's modulation rides on the block: the values as set, moved for this block
        const std::uint64_t mask = b.modMask;
        if (mask) {
            modulate(p, d, values, b.mod, mask, moved);
            p.setBase(values, static_cast<int>(d.paramCount));
            p.setParams(moved, static_cast<int>(d.paramCount));
        } else if (fresh || modded) {
            p.setParams(values, static_cast<int>(d.paramCount));
        }
        modded = mask != 0;
        if (fresh)
            writeMoved();   // the set values' texts, not the moved ones
        unsigned int midiCount = 0;
        while (midiCount < static_cast<unsigned int>(midiSlots) && in.midiIn.pop(midi[midiCount]))
            if (!locks.take(midi[midiCount])) ++midiCount;
        if (b.flags & laneReset)
            p.reset();

        Io io{};
        for (int c = 0; c < maxChannels; ++c) io.in[c] = b.in[c];
        for (int c = 0; c < maxChannelsOut; ++c) io.out[c] = b.out[c];
        io.frames = std::min<std::uint32_t>(b.frames, static_cast<std::uint32_t>(maxFrames));
        io.midi = midi;
        io.midiCount = midiCount;
        io.midiOut = &in.midiOut;
        io.transport = b.transport;
        io.rawIn = shm.rawIn;
        io.rawOut = shm.rawOut;
        io.devices = &shm.devices;
        io.controls = shm.panel.control;
        io.states = shm.panel.state;
        io.extra = shm.extraBytes ? static_cast<void*>(&shm + 1) : nullptr;
        io.traces = in.trace;
        if (!locks.any()) {
            p.process(io);
        } else {   // the block in pieces, cut where a lock begins or ends; the values as set are the ones shown
            const float* const under = mask ? moved : values;
            p.setBase(values, static_cast<int>(d.paramCount));
            const Io whole = io;
            for (std::uint32_t at = 0; at < whole.frames;) {
                locks.moveTo(at);
                std::copy_n(under, d.paramCount, locked);
                locks.over(locked, d);
                p.setParams(locked, static_cast<int>(d.paramCount));
                const std::uint32_t end = locks.nextChange(whole.frames);
                io.frames = end - at;
                for (int c = 0; c < maxChannels; ++c) io.in[c] = b.in[c] + at;
                for (int c = 0; c < maxChannelsOut; ++c) io.out[c] = b.out[c] + at;
                io.midiCount = 0;
                for (unsigned int m = 0; m < midiCount; ++m) {
                    if (midi[m].frame < at && at > 0) continue;
                    if (midi[m].frame >= end && end < whole.frames) continue;
                    part[io.midiCount] = midi[m];
                    part[io.midiCount++].frame = midi[m].frame - at;
                }
                io.midi = part;
                io.transport.beat = whole.transport.beat + whole.transport.beatsPerFrame * at;
                io.transport.frame = whole.transport.frame + at;
                if (at > 0) io.transport.flags &= ~transportMoved;
                p.process(io);
                at = end;
            }
            locks.endBlock(whole.frames);
            modded = true;   // the next block sets them afresh
        }
        lastBlock = std::chrono::steady_clock::now();
        if (p.changed())
            writeTexts(in, p, d, values);

        writeMeters();

        b.doneSeq.store(r, std::memory_order_release);
        futexWake(b.doneSeq);   // a core that waits for it (synchronous)
        lane.busy.store(0, std::memory_order_release);
        p.after();
    }
}

struct Job {
    Shared* shm;
    const Descriptor* d;
    int index;
    Processor* p;
    int priority;
    float rate;
};

void* serveJob(void* arg)
{
    const Job& j = *static_cast<const Job*>(arg);
    serve(*j.shm, *j.d, j.index, *j.p, j.priority, j.rate);
    return nullptr;
}

}  // namespace

void Processor::paramText(int /*index*/, float /*value*/, char* /*out*/, std::size_t /*size*/) const {}

void addParam(Descriptor& d, const char* id, const char* label, const char* group, float min, float max, float def, Widget widget)
{
    if (d.paramCount >= static_cast<std::uint32_t>(maxParams))
        return;
    ParamInfo& p = d.params[d.paramCount++];
    copyName(p.id, sizeof p.id, id);
    copyName(p.label, sizeof p.label, label);
    copyName(p.group, sizeof p.group, group);
    p.kind = real;
    p.options = 0;
    p.widget = widget == slider ? slider : knob;   // a real value turns or slides
    p.min = min;
    p.max = max;
    p.def = def;
}

void addFollowing(Descriptor& d, const char* id, const char* label, const char* group, int max, Widget widget)
{
    const std::uint32_t before = d.paramCount;
    addParam(d, id, label, group, -1.0f, static_cast<float>(max), -1.0f, widget);
    if (d.paramCount > before)
        d.params[before].follows = 1;
}

void addOption(Descriptor& d, const char* id, const char* label, const char* group, std::initializer_list<const char*> names, int def,
               Widget widget)
{
    if (d.paramCount >= static_cast<std::uint32_t>(maxParams))
        return;
    ParamInfo& p = d.params[d.paramCount++];
    copyName(p.id, sizeof p.id, id);
    copyName(p.label, sizeof p.label, label);
    copyName(p.group, sizeof p.group, group);
    p.kind = option;
    p.options = 0;
    for (const char* n : names)
        if (p.options < static_cast<std::uint32_t>(maxOptions))
            copyName(p.optionNames[p.options++], textSize, n);
    if (p.options == 0)   // a button or a switch with no names of its own
        for (const char* n : {"OFF", "ON"}) copyName(p.optionNames[p.options++], textSize, n);
    p.widget = widget == knob || widget == slider ? list : widget;   // an option is picked, not turned
    p.min = 0;
    p.max = static_cast<float>(p.options > 0 ? p.options - 1 : 0);
    p.def = static_cast<float>(def);
}

void addMeter(Descriptor& d, const char* id, MeterKind kind)
{
    if (d.meterCount >= static_cast<std::uint32_t>(maxMeters))
        return;
    MeterInfo& m = d.meters[d.meterCount++];
    copyName(m.id, sizeof m.id, id);
    m.kind = kind;
}

void setCategory(Descriptor& d, const char* category) { copyName(d.category, sizeof d.category, category); }

void setAudio(Descriptor& d, unsigned in, unsigned out, unsigned pairsIn, unsigned pairsOut)
{
    d.channelsIn = std::min<unsigned>(in, maxChannels);
    d.channelsOut = std::min<unsigned>(out, maxChannelsOut);
    d.pairsIn = std::min(pairsIn, d.channelsIn / 2);
    d.pairsOut = std::min(pairsOut, d.channelsOut / 2);
}

void setMidi(Descriptor& d, std::uint32_t in, std::uint32_t out)
{
    d.midiIn = in & (midiAll | midiKnobs);
    d.midiOut = out & midiAll;
}

void requestRawMidi(Descriptor& d, unsigned in, unsigned out)
{
    d.rawMidiIn = std::min<unsigned>(in, maxRawMidi);
    d.rawMidiOut = std::min<unsigned>(out, maxRawMidi);
}

void wantDevices(Descriptor& d) { d.wantsDevices = 1; }

void wantDevice(RawPort& p, const char* name)
{
    copyName(p.want, sizeof p.want, name);
    p.wantSeq.store(p.wantSeq.load(std::memory_order_relaxed) + 1, std::memory_order_release);
}

void ringBell(RawPort& p)
{
    p.bell.store(p.bell.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    futexWake(p.bell);
}

bool copyDevices(const DeviceList& from, DeviceList& to)
{
    for (int attempt = 0; attempt < 8; ++attempt) {
        const std::uint32_t s = from.seq.load(std::memory_order_acquire);
        if (s & 1u) continue;
        to.inCount = std::min<std::uint32_t>(from.inCount, maxDevices);
        to.outCount = std::min<std::uint32_t>(from.outCount, maxDevices);
        std::memcpy(to.in, from.in, sizeof to.in);
        std::memcpy(to.out, from.out, sizeof to.out);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (from.seq.load(std::memory_order_relaxed) == s) {
            to.seq.store(s, std::memory_order_relaxed);
            return true;
        }
    }
    return false;
}

namespace {

void printString(std::FILE* to, const char* s)
{
    std::fputc('"', to);
    for (; *s; ++s) {
        const unsigned char c = static_cast<unsigned char>(*s);
        if (c == '"' || c == '\\') std::fprintf(to, "\\%c", c);
        else if (c < 0x20) std::fprintf(to, "\\u%04x", c);
        else std::fputc(c, to);
    }
    std::fputc('"', to);
}

}  // namespace

void printDescriptor(const Descriptor& d, std::FILE* to)
{
    std::fprintf(to, "{\"abi\":%u,\"name\":", abiVersion);
    printString(to, d.name);
    std::fprintf(to, ",\"category\":");
    printString(to, d.category);
    std::fprintf(to, ",\"deduced\":");
    printString(to, deducedCategory(d));
    std::fprintf(to, ",\"instances\":%u,\"audio\":{\"in\":%u,\"out\":%u,\"pairsIn\":%u,\"pairsOut\":%u}", d.instances, d.channelsIn,
                 d.channelsOut, d.pairsIn, d.pairsOut);
    std::fprintf(to, ",\"midi\":{\"in\":%u,\"out\":%u,\"rawIn\":%u,\"rawOut\":%u,\"devices\":%s}", d.midiIn, d.midiOut, d.rawMidiIn,
                 d.rawMidiOut, d.wantsDevices ? "true" : "false");
    std::fprintf(to, ",\"controls\":%u", d.controls);
    std::fprintf(to, ",\"params\":[");
    for (std::uint32_t i = 0; i < d.paramCount; ++i) {
        std::fprintf(to, "%s{\"id\":", i ? "," : "");
        printString(to, d.params[i].id);
        std::fprintf(to, ",\"label\":");
        printString(to, d.params[i].label);
        std::fprintf(to, ",\"group\":");
        printString(to, d.params[i].group);
        const ParamInfo& p = d.params[i];
        std::fprintf(to, ",\"min\":%.9g,\"max\":%.9g,\"default\":%.9g", static_cast<double>(p.min), static_cast<double>(p.max), static_cast<double>(p.def));
        if (p.kind == option) {
            std::fprintf(to, ",\"options\":[");
            for (std::uint32_t o = 0; o < p.options; ++o) {
                if (o) std::fprintf(to, ",");
                printString(to, p.optionNames[o]);
            }
            std::fprintf(to, "]");
        }
        std::fprintf(to, "}");
    }
    std::fprintf(to, "],\"meters\":[");
    for (std::uint32_t m = 0; m < d.meterCount; ++m) {
        std::fprintf(to, "%s", m ? "," : "");
        printString(to, d.meters[m].id);
    }
    std::fprintf(to, "]}\n");
}

void alive()
{
    if (starting) starting->heartbeat.fetch_add(1, std::memory_order_relaxed);
}

int run(int argc, char** argv, const Spec& spec)
{
    if (argc > 1 && std::strcmp(argv[1], "--describe") == 0) {   // the core's list of cells
        static Descriptor d{};
        spec.describe(d);
        printDescriptor(d, stdout);
        return 0;
    }
    const int fd = argc > 1 ? std::atoi(argv[1]) : 3;
    const int priority = argc > 2 ? std::atoi(argv[2]) : 0;
    prctl(PR_SET_PDEATHSIG, SIGKILL);   // the core gone, the cell goes too
    closeOthers(fd);

    struct stat st{};
    if (fstat(fd, &st) != 0 || static_cast<std::size_t>(st.st_size) < sizeof(Shared)) {
        std::fprintf(stderr, "cell: fd %d is not the core's memory (run by the core, not by hand)\n", fd);
        return 2;
    }
    void* mem = mmap(nullptr, static_cast<std::size_t>(st.st_size), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd, 0);
    if (mem == MAP_FAILED) {
        std::fprintf(stderr, "cell: mmap: %s\n", std::strerror(errno));
        return 2;
    }
    Shared& shm = *static_cast<Shared*>(mem);
    if (shm.magic != magic || shm.abi != abiVersion || shm.size != sizeof(Shared)) {
        std::fprintf(stderr, "cell: the core speaks another version (abi %u, this cell %u): rebuild both\n", shm.abi, abiVersion);
        return 2;
    }
    if (getppid() != static_cast<pid_t>(shm.parent))
        return 3;
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0)
        std::fprintf(stderr, "cell: memory not locked (%s)\n", std::strerror(errno));

    starting = &shm;
    Descriptor& d = shm.desc;
    std::memset(static_cast<void*>(&d), 0, sizeof d);
    spec.describe(d);
    d.instances = std::clamp<std::uint32_t>(d.instances, 1, static_cast<std::uint32_t>(maxInstances));
    d.channelsIn = std::min<std::uint32_t>(d.channelsIn, static_cast<std::uint32_t>(maxChannels));
    d.channelsOut = std::min<std::uint32_t>(d.channelsOut, static_cast<std::uint32_t>(maxChannelsOut));
    d.rawMidiIn = std::min<std::uint32_t>(d.rawMidiIn, static_cast<std::uint32_t>(maxRawMidi));
    d.rawMidiOut = std::min<std::uint32_t>(d.rawMidiOut, static_cast<std::uint32_t>(maxRawMidi));

    std::uint32_t rate = shm.sampleRate.load(std::memory_order_acquire);
    if (rate == 0)
        rate = 48000;
    std::vector<std::unique_ptr<Processor>> procs;
    for (std::uint32_t i = 0; i < d.instances; ++i) {
        procs.push_back(spec.make(static_cast<int>(i)));
        Processor& p = *procs.back();
        p.prepare(static_cast<float>(rate));
        float values[maxParams];
        std::uint32_t seen = 0;
        loadParams(shm.instance[i], d, values, seen);
        p.setParams(values, static_cast<int>(d.paramCount));
        writeTexts(shm.instance[i], p, d, values);
    }

    // small stacks: mlockall keeps every page of each, and the default is 8 MB
    std::vector<Job> jobs(d.instances);
    std::vector<pthread_t> threads(d.instances);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    for (std::uint32_t i = 0; i < d.instances; ++i) {
        jobs[i] = Job{&shm, &d, static_cast<int>(i), procs[i].get(), priority, static_cast<float>(rate)};
        if (pthread_create(&threads[i], &attr, serveJob, &jobs[i]) != 0) {
            std::fprintf(stderr, "cell %s: no thread for instance %u\n", d.name, i + 1);
            return 4;
        }
    }
    pthread_attr_destroy(&attr);

    starting = nullptr;
    shm.ready.store(static_cast<std::uint32_t>(getpid()), std::memory_order_release);
    futexWake(shm.ready);
    std::fprintf(stderr, "cell %s: serving %u instance%s at %u Hz\n", d.name, d.instances, d.instances == 1 ? "" : "s", rate);

    // the heartbeat; leave when asked, or when the core is gone
    const timespec tick{0, 100 * 1000 * 1000};
    while (shm.stop.load(std::memory_order_acquire) == 0 && getppid() == static_cast<pid_t>(shm.parent)) {
        nanosleep(&tick, nullptr);
        shm.heartbeat.fetch_add(1, std::memory_order_relaxed);
    }
    leaving.store(true, std::memory_order_relaxed);
    for (std::uint32_t i = 0; i < d.instances; ++i) futexWake(shm.instance[i].lane.request);
    for (pthread_t t : threads) pthread_join(t, nullptr);
    return 0;
}

}  // namespace cell
