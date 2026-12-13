#include "Cell.hpp"

#include <algorithm>
#include <cerrno>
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

void writeTexts(Instance& in, const Processor& p, const Descriptor& d, const float* values)
{
    const std::uint32_t s = in.textSeq.load(std::memory_order_relaxed);
    in.textSeq.store(s + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    for (std::uint32_t i = 0; i < d.paramCount; ++i) {
        char t[textSize] = {};
        p.paramText(static_cast<int>(i), values[i], t, sizeof t);
        std::memcpy(in.text[i], t, sizeof t);
    }
    in.textSeq.store(s + 2, std::memory_order_release);
}

/// @brief The values: the core's where it has set them, the defaults elsewhere.
void loadParams(Instance& in, const Descriptor& d, float* values, std::uint32_t& seen)
{
    seen = in.paramGen.load(std::memory_order_acquire);
    const std::uint64_t set = in.paramSet.load(std::memory_order_relaxed);
    for (std::uint32_t i = 0; i < d.paramCount; ++i)
        values[i] = (set >> i) & 1u ? in.param[i].load(std::memory_order_relaxed) : d.params[i].def;
}

float rest(const MeterInfo& m) { return m.kind == gain ? 1.0f : 0.0f; }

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
    float meters[maxMeters], reading[maxMeters];
    for (std::uint32_t m = 0; m < d.meterCount; ++m) {
        meters[m] = rest(d.meters[m]);
        in.meter[m].store(meters[m], std::memory_order_relaxed);
    }
    std::uint32_t take = in.meterTake.load(std::memory_order_acquire);
    MidiEvent midi[midiSlots];
    std::uint32_t last = lane.request.load(std::memory_order_acquire);
    const timespec idle{0, 100 * 1000 * 1000};

    while (!leaving.load(std::memory_order_relaxed) && shm.stop.load(std::memory_order_acquire) == 0) {
        const std::uint32_t r = lane.request.load(std::memory_order_acquire);
        if (r == last) {
            // no block: take new values now all the same (the core wakes this thread for them), so
            // the texts follow the knobs with the transport stopped too
            if (in.paramGen.load(std::memory_order_acquire) != seen) {
                loadParams(in, d, values, seen);
                p.setParams(values, static_cast<int>(d.paramCount));
                writeTexts(in, p, d, values);
                continue;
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
        if (in.paramGen.load(std::memory_order_acquire) != seen) {
            loadParams(in, d, values, seen);
            p.setParams(values, static_cast<int>(d.paramCount));
            writeTexts(in, p, d, values);
        }
        unsigned int midiCount = 0;
        while (midiCount < static_cast<unsigned int>(midiSlots) && in.midiIn.pop(midi[midiCount])) ++midiCount;
        if (b.flags & laneReset)
            p.reset();

        Io io{};
        for (int c = 0; c < maxChannels; ++c) {
            io.in[c] = b.in[c];
            io.out[c] = b.out[c];
        }
        io.frames = std::min<std::uint32_t>(b.frames, static_cast<std::uint32_t>(maxFrames));
        io.midi = midi;
        io.midiCount = midiCount;
        io.midiOut = &in.midiOut;
        p.process(io);

        // meters: start again from rest when the core has taken them
        const std::uint32_t t = in.meterTake.load(std::memory_order_acquire);
        const bool taken = t != take;
        take = t;
        p.readMeters(reading, static_cast<int>(d.meterCount));
        for (std::uint32_t m = 0; m < d.meterCount; ++m) {
            const float base = taken ? rest(d.meters[m]) : meters[m];
            meters[m] = d.meters[m].kind == gain ? std::min(base, reading[m]) : std::max(base, reading[m]);
            in.meter[m].store(meters[m], std::memory_order_relaxed);
        }

        b.doneSeq.store(r, std::memory_order_release);
        lane.busy.store(0, std::memory_order_release);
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

void Processor::paramText(int /*index*/, float value, char* out, std::size_t size) const
{
    std::snprintf(out, size, "%.2f", static_cast<double>(value));
}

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

int run(int argc, char** argv, const Spec& spec)
{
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

    Descriptor& d = shm.desc;
    std::memset(static_cast<void*>(&d), 0, sizeof d);
    spec.describe(d);
    d.instances = std::clamp<std::uint32_t>(d.instances, 1, static_cast<std::uint32_t>(maxInstances));
    d.channelsIn = std::min<std::uint32_t>(d.channelsIn, static_cast<std::uint32_t>(maxChannels));
    d.channelsOut = std::min<std::uint32_t>(d.channelsOut, static_cast<std::uint32_t>(maxChannels));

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

    shm.ready.store(static_cast<std::uint32_t>(getpid()), std::memory_order_release);
    futexWake(shm.ready);
    std::fprintf(stderr, "cell %s: serving %u instance%s at %u Hz\n", d.name, d.instances, d.instances == 1 ? "" : "s", rate);

    // the heartbeat; leave when asked, or when the core is gone
    const timespec tick{0, 100 * 1000 * 1000};
    std::uint32_t beat = 0;
    while (shm.stop.load(std::memory_order_acquire) == 0 && getppid() == static_cast<pid_t>(shm.parent)) {
        nanosleep(&tick, nullptr);
        shm.heartbeat.store(++beat, std::memory_order_relaxed);
    }
    leaving.store(true, std::memory_order_relaxed);
    for (std::uint32_t i = 0; i < d.instances; ++i) futexWake(shm.instance[i].lane.request);
    for (pthread_t t : threads) pthread_join(t, nullptr);
    return 0;
}

}  // namespace cell
