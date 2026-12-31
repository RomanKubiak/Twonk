#include "CellHost.hpp"
#include "cell/Lock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>

/// @file CellHost.cpp
/// @brief Starting, watching and restarting a cell; the audio side of its pipeline.

extern char** environ;

#ifndef P_PIDFD
#define P_PIDFD 3
#endif
#ifndef SYS_pidfd_open
#define SYS_pidfd_open 434
#endif
#ifndef SYS_pidfd_send_signal
#define SYS_pidfd_send_signal 424
#endif

namespace {

using Clock = std::chrono::steady_clock;

constexpr auto readyTimeout = std::chrono::seconds(5);
constexpr auto heartbeatTimeout = std::chrono::seconds(2);
constexpr auto stuckTimeout = std::chrono::seconds(1);
constexpr auto quickFailure = std::chrono::seconds(30);
constexpr auto firstPause = std::chrono::milliseconds(500);
constexpr auto longestPause = std::chrono::seconds(10);

std::int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

int pidfdOpen(pid_t pid) { return static_cast<int>(syscall(SYS_pidfd_open, pid, 0)); }
int pidfdSignal(int fd, int sig) { return static_cast<int>(syscall(SYS_pidfd_send_signal, fd, sig, nullptr, 0)); }

/// @brief The audio side of one instance: where its pipeline stands, and the block before as
///        it came in (the dry signal, for a block the cell has not finished). Only the thread
///        that runs the instance touches it, apart from the counters.
struct Pipe {
    std::uint32_t seq = 0;            ///< The last block published.
    unsigned int frames = 0;          ///< Its length.
    std::vector<float> prev[2];       ///< Its input, before SEND.
    std::vector<float> cur[2];        ///< This block's input, while the output is written over it.
    std::atomic<std::int64_t> lastBack{0};   ///< When a block last came back (ms).
    std::atomic<std::int64_t> lastOut{0};    ///< When a block last went out (ms).
    std::atomic<std::uint64_t> late{0};      ///< Blocks that came back dry. One writer: the instance's thread.
    bool reset = false;                      ///< Ask the cell to clear its state with the next block.
    double nextBeat = -1.0;                  ///< Where the transport should be next block if it runs on.
    bool sync = false;                       ///< The mode the last block went in.
    bool sent = false;                       ///< beginBlock: the block went to the cell.
    bool ready = false;                      ///< ... and the block before is in @c cur (pipelined).
    std::uint32_t heard = 0;                 ///< The block endBlock last gave (@ref CellHost::output), 0: none.
    enum class From { nothing, cell, dry } from = From::nothing;   ///< What @ref CellHost::process gave last.
    float last[2] = {0.0f, 0.0f};            ///< ... and the sample it ended on.
    unsigned int counted = 0, missed = 0;    ///< Of so many blocks waited for, so many came too late.

    /// @brief The block going out, @p now the cell's or dry: where that changes it goes on from the sample before, and
    ///        glides over to what it is now. A miss is then a dip of the effect, not a click.
    void join(From now, float* left, float* right, unsigned int n)
    {
        constexpr unsigned int glide = 96;   // 2 ms
        if (from != From::nothing && from != now) {
            const unsigned int over = std::min(n, glide);
            float* const side[2] = {left, right};
            for (int c = 0; c < 2; ++c) {
                const float step = last[c] - side[c][0];
                for (unsigned int i = 0; i < over; ++i) {
                    const float u = 1.0f - static_cast<float>(i) / static_cast<float>(over);
                    side[c][i] += step * u * u * (3.0f - 2.0f * u);
                }
            }
        }
        if (now == From::cell || from != From::nothing) from = now;   // until the cell has been heard there is nothing to leave
        last[0] = left[n - 1], last[1] = right[n - 1];
    }
};

/// @brief An insert waited for that misses this many of so many blocks (some two seconds) is a block behind from there on.
constexpr unsigned int missesMost = 12, missesOf = 400;

}  // namespace

struct CellHost::Impl {
    std::string name, path;
    int priority = 0;
    int memfd = -1;
    cell::Shared* shm = nullptr;
    std::size_t mapSize = 0;
    std::size_t extraBytes = 0;
    const CellHost* owner = nullptr;   ///< Whose this is.
    bool saidBehind = false;           ///< The supervisor's: it said so.

    std::atomic<bool> quit{false};
    std::atomic<bool> restartAsked{false};
    std::atomic<bool> isLive{false};
    std::atomic<unsigned int> gen{0};
    std::atomic<int> childPid{0};
    std::atomic<unsigned int> restartCount{0};
    std::atomic<int> instanceCount{0};

    mutable std::mutex lock;   ///< Guards desc and event, which the supervisor writes.
    cell::Descriptor desc{};
    std::string event = "not started";

    std::array<Pipe, cell::maxInstances> pipes;
    std::array<std::uint32_t, cell::maxInstances> paramGen{};   ///< The control thread's own count.
    std::array<std::array<std::uint64_t, cell::setWords>, cell::maxInstances> paramSet{};   ///< ... and mask.
    std::array<std::uint32_t, cell::maxInstances> meterTake{};
    std::thread supervisor;

    void say(const std::string& what)
    {
        std::printf("cell %s: %s\n", name.c_str(), what.c_str());
        std::fflush(stdout);
        std::lock_guard<std::mutex> g(lock);
        event = what;
    }

    bool map()
    {
        mapSize = (sizeof(cell::Shared) + extraBytes + 4095) & ~static_cast<std::size_t>(4095);
        const int fd = memfd_create(("cell-" + name).c_str(), MFD_CLOEXEC);
        if (fd < 0 || ftruncate(fd, static_cast<off_t>(mapSize)) != 0) {
            say(std::string("no shared memory: ") + std::strerror(errno));
            return false;
        }
        // above the standard descriptors and 3, so that dup2 onto 3 in the child is a real copy
        // (dup2 of a descriptor onto itself would leave it close-on-exec)
        memfd = fcntl(fd, F_DUPFD_CLOEXEC, 10);
        close(fd);
        void* p = mmap(nullptr, mapSize, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, memfd, 0);
        if (memfd < 0 || p == MAP_FAILED) {
            say(std::string("no shared memory: ") + std::strerror(errno));
            return false;
        }
        mlock(p, mapSize);   // the core's mlockall covers it too; this also covers the host tests
        shm = new (p) cell::Shared();
        shm->magic = cell::magic;
        shm->abi = cell::abiVersion;
        shm->size = static_cast<std::uint32_t>(sizeof(cell::Shared));
        shm->parent = static_cast<std::uint32_t>(getpid());
        shm->extraBytes = static_cast<std::uint32_t>(extraBytes);
        if (shm->sampleRate.load(std::memory_order_relaxed) == 0)
            shm->sampleRate.store(48000, std::memory_order_relaxed);
        for (Pipe& pipe : pipes)
            for (int c = 0; c < 2; ++c) {
                pipe.prev[c].assign(cell::maxFrames, 0.0f);
                pipe.cur[c].assign(cell::maxFrames, 0.0f);
            }
        return true;
    }

    /// @brief Start the cell; its pidfd, or -1.
    int spawn(pid_t& pid)
    {
        shm->ready.store(0, std::memory_order_relaxed);
        shm->heartbeat.store(0, std::memory_order_relaxed);
        shm->stop.store(0, std::memory_order_release);

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions, memfd, 3);
        posix_spawnattr_t attr;
        posix_spawnattr_init(&attr);
        sigset_t none, all;
        sigemptyset(&none);
        sigfillset(&all);
        posix_spawnattr_setsigmask(&attr, &none);
        posix_spawnattr_setsigdefault(&attr, &all);
        // the cell starts as an ordinary process; it makes its own processing threads realtime
        sched_param sp{};
        posix_spawnattr_setschedpolicy(&attr, SCHED_OTHER);
        posix_spawnattr_setschedparam(&attr, &sp);
        posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSCHEDULER);
        const std::string prio = std::to_string(priority);
        char* argv[] = {const_cast<char*>(path.c_str()), const_cast<char*>("3"), const_cast<char*>(prio.c_str()), nullptr};
        const int err = posix_spawn(&pid, path.c_str(), &actions, &attr, argv, environ);
        posix_spawn_file_actions_destroy(&actions);
        posix_spawnattr_destroy(&attr);
        if (err != 0) {
            say("could not start " + path + ": " + std::strerror(err));
            return -1;
        }
        const int fd = pidfdOpen(pid);
        if (fd < 0) {   // no pidfd (a kernel before 5.3): do without it, by kill and waitpid
            say(std::string("no pidfd: ") + std::strerror(errno));
            ::kill(pid, SIGKILL);
            waitpid(pid, nullptr, 0);
            return -1;
        }
        return fd;
    }

    static std::string exitText(const siginfo_t& info)
    {
        char t[64];
        if (info.si_code == CLD_EXITED)
            std::snprintf(t, sizeof t, "exited (status %d)", info.si_status);
        else
            std::snprintf(t, sizeof t, "killed (signal %d%s)", info.si_status, info.si_code == CLD_DUMPED ? ", core dumped" : "");
        return t;
    }

    /// @brief Take the cell's descriptor, checked: false if it makes no sense.
    bool takeDescriptor()
    {
        const auto room = std::make_unique<cell::Descriptor>();   // large for a thread's stack
        cell::Descriptor& d = *room;
        std::memcpy(&d, &shm->desc, sizeof d);
        if (d.instances < 1 || d.instances > static_cast<std::uint32_t>(cell::maxInstances) || d.paramCount > static_cast<std::uint32_t>(cell::maxParams) ||
            d.meterCount > static_cast<std::uint32_t>(cell::maxMeters) || d.channelsIn > static_cast<std::uint32_t>(cell::maxChannels) ||
            d.channelsOut > static_cast<std::uint32_t>(cell::maxChannelsOut))
            return false;
        d.name[cell::nameSize - 1] = 0;
        for (std::uint32_t i = 0; i < d.paramCount; ++i) {
            d.params[i].id[cell::nameSize - 1] = d.params[i].label[cell::nameSize - 1] = d.params[i].group[cell::nameSize - 1] = 0;
            d.params[i].options = std::min(d.params[i].options, static_cast<std::uint32_t>(cell::maxOptions));
            for (auto& name : d.params[i].optionNames) name[cell::textSize - 1] = 0;
            if (d.params[i].widget >= cell::widgetCount)   // one from a newer cell: as its kind draws
                d.params[i].widget = d.params[i].kind == cell::option ? cell::list : cell::knob;
            if (!(d.params[i].max > d.params[i].min)) d.params[i].max = d.params[i].min + 1.0f;
        }
        for (std::uint32_t m = 0; m < d.meterCount; ++m) d.meters[m].id[cell::textSize - 1] = 0;
        d.category[cell::nameSize - 1] = 0;
        d.pairsIn = std::min(d.pairsIn, d.channelsIn / 2);
        d.pairsOut = std::min(d.pairsOut, d.channelsOut / 2);
        d.midiIn &= cell::midiAll | cell::midiKnobs;
        d.midiOut &= cell::midiAll;
        d.rawMidiIn = std::min(d.rawMidiIn, static_cast<std::uint32_t>(cell::maxRawMidi));
        d.rawMidiOut = std::min(d.rawMidiOut, static_cast<std::uint32_t>(cell::maxRawMidi));
        d.wantsDevices = d.wantsDevices ? 1 : 0;
        std::lock_guard<std::mutex> g(lock);
        desc = d;
        instanceCount.store(static_cast<int>(d.instances), std::memory_order_release);
        return true;
    }

    void kill(int pidfd, const std::string& why)
    {
        say(why + ", killing it");
        isLive.store(false, std::memory_order_release);
        pidfdSignal(pidfd, SIGKILL);
    }

    /// @brief Block @p seq into the slot the cell is done with - unless the cell is so far behind
    ///        that it may still be reading it: then it is not sent, and false. No input: silence.
    bool publish(Pipe& pipe, cell::Lane& lane, std::uint32_t seq, unsigned int frames, const float* left, const float* right,
                 const cell::Transport& transport, const CellBlockOptions& options)
    {
        if (lane.busy.load(std::memory_order_acquire) == seq - cell::pipelineDepth && seq > cell::pipelineDepth)
            return false;
        cell::Block& b = lane.block[seq % cell::pipelineDepth];
        if (left) std::copy(left, left + frames, b.in[0]);
        else std::fill(b.in[0], b.in[0] + frames, 0.0f);
        if (right) std::copy(right, right + frames, b.in[1]);
        else std::fill(b.in[1], b.in[1] + frames, 0.0f);
        for (int c = 2; c < cell::maxChannels; ++c) {   // the sidechain, this block's (ABI 9)
            if (options.sidechain) std::copy(options.sidechain, options.sidechain + frames, b.in[c]);
            else std::fill(b.in[c], b.in[c] + frames, 0.0f);
        }
        for (int c = 0; options.feeds && c < cell::maxChannels; ++c)
            if (options.feeds[c]) std::copy(options.feeds[c], options.feeds[c] + frames, b.in[c]);
        b.transport = transport;
        if (b.transport.beatsPerBar == 0) b.transport.beatsPerBar = b.transport.beatUnit = 4;
        if (std::fabs(transport.beat - pipe.nextBeat) > 1e-6 + transport.beatsPerFrame)
            b.transport.flags |= cell::transportMoved;
        pipe.nextBeat = transport.beat + transport.beatsPerFrame * frames;
        b.modMask = options.mod ? options.modMask : 0u;
        if (b.modMask)
            std::copy(options.mod, options.mod + cell::modParams, b.mod);
        b.seq = seq;
        b.frames = frames;
        b.flags = pipe.reset ? cell::laneReset : 0;
        pipe.reset = false;
        lane.request.store(seq, std::memory_order_release);
        cell::futexWake(lane.request);
        return true;
    }

    /// @brief Sleep on block @p seq's doneSeq (the cell wakes it) until @p deadlineNs. No spinning
    ///        first: a cell's round trip is ~150 us, far longer than a spin could usefully last,
    ///        and a spinning audio thread is CPU the rest of the core lacks.
    static bool waitFor(cell::Lane& lane, std::uint32_t seq, std::int64_t deadlineNs)
    {
        cell::Block& b = lane.block[seq % cell::pipelineDepth];
        for (;;) {
            const std::uint32_t done = b.doneSeq.load(std::memory_order_acquire);
            if (done == seq)
                return true;
            const std::int64_t remain = deadlineNs - CellHost::nowNs();
            if (remain <= 0)
                return false;
            const timespec wait{static_cast<time_t>(remain / 1000000000), static_cast<long>(remain % 1000000000)};
            cell::futexWait(b.doneSeq, done, &wait);
        }
    }

    void supervise()
    {
        auto pause = firstPause;
        auto nextStart = Clock::now();
        while (!quit.load(std::memory_order_acquire)) {
            if (Clock::now() < nextStart) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            pid_t pid = 0;
            const int pidfd = spawn(pid);
            if (pidfd < 0) {
                nextStart = Clock::now() + longestPause;
                continue;
            }
            childPid.store(pid, std::memory_order_release);
            const auto started = Clock::now();
            auto lastBeat = started;
            std::uint32_t beat = 0;
            say("started, pid " + std::to_string(pid));

            bool exited = false;
            while (!exited) {
                pollfd p{pidfd, POLLIN, 0};
                if (poll(&p, 1, 50) > 0) {
                    exited = true;
                    break;
                }
                if (quit.load(std::memory_order_acquire)) {
                    // ask it to leave; then make sure
                    shm->stop.store(1, std::memory_order_release);
                    for (int i = 0; i < cell::maxInstances; ++i) cell::futexWake(shm->instance[i].lane.request);
                    if (poll(&p, 1, 300) <= 0)
                        pidfdSignal(pidfd, SIGKILL);
                    poll(&p, 1, 1000);
                    exited = true;
                    break;
                }
                const auto now = Clock::now();
                const bool live = isLive.load(std::memory_order_relaxed);
                if (!live) {
                    if (shm->ready.load(std::memory_order_acquire) == static_cast<std::uint32_t>(pid)) {
                        if (!takeDescriptor()) {
                            kill(pidfd, "its descriptor makes no sense");
                            continue;
                        }
                        const std::int64_t ms = nowMs();
                        for (Pipe& pipe : pipes) pipe.lastBack.store(ms, std::memory_order_relaxed);
                        lastBeat = now;
                        gen.fetch_add(1, std::memory_order_release);
                        isLive.store(true, std::memory_order_release);
                        say("ready, pid " + std::to_string(pid));
                    } else if (const std::uint32_t b = shm->heartbeat.load(std::memory_order_relaxed); b != beat) {
                        beat = b;   // it is long in the making, and says so (cell::alive)
                        lastBeat = now;
                    } else if (now - lastBeat > readyTimeout) {
                        kill(pidfd, "not ready after 5 s");
                    }
                    continue;
                }
                const std::uint32_t b = shm->heartbeat.load(std::memory_order_relaxed);
                if (b != beat) {
                    beat = b;
                    lastBeat = now;
                } else if (now - lastBeat > heartbeatTimeout) {
                    kill(pidfd, "no heartbeat for 2 s");
                    continue;
                }
                const std::int64_t ms = nowMs();
                for (int i = 0; i < instanceCount.load(std::memory_order_relaxed); ++i) {
                    const Pipe& pipe = pipes[static_cast<std::size_t>(i)];
                    const std::int64_t out = pipe.lastOut.load(std::memory_order_relaxed), back = pipe.lastBack.load(std::memory_order_relaxed);
                    if (ms - out < 100 && out - back > std::chrono::duration_cast<std::chrono::milliseconds>(stuckTimeout).count()) {
                        kill(pidfd, "instance " + std::to_string(i + 1) + " has sent nothing back for 1 s");
                        break;
                    }
                }
                if (restartAsked.exchange(false))
                    kill(pidfd, "restart asked");
                if (const bool b = owner && owner->fellBehind(); b != saidBehind) {
                    saidBehind = b;
                    if (b) say("kept missing its time: a block behind from here on");
                }
            }

            isLive.store(false, std::memory_order_release);
            childPid.store(0, std::memory_order_release);
            siginfo_t info{};
            if (waitid(static_cast<idtype_t>(P_PIDFD), static_cast<id_t>(pidfd), &info, WEXITED) == 0 && !quit.load())
                say(exitText(info));
            close(pidfd);
            if (quit.load(std::memory_order_acquire))
                break;
            restartCount.fetch_add(1, std::memory_order_relaxed);
            pause = Clock::now() - started > quickFailure ? firstPause : std::min<std::chrono::milliseconds>(pause * 2, longestPause);
            nextStart = Clock::now() + pause;
        }
    }
};

CellHost::CellHost(std::string name, std::string path, int priority, std::size_t extraBytes) : impl(std::make_unique<Impl>())
{
    impl->name = std::move(name);
    impl->path = std::move(path);
    impl->priority = priority;
    impl->extraBytes = extraBytes;
    impl->owner = this;
    if (impl->map())
        impl->supervisor = std::thread([this] { impl->supervise(); });
}

CellHost::~CellHost()
{
    impl->quit.store(true, std::memory_order_release);
    if (impl->supervisor.joinable())
        impl->supervisor.join();
    if (impl->shm)
        munmap(impl->shm, impl->mapSize);
    if (impl->memfd >= 0)
        close(impl->memfd);
}

std::string CellHost::defaultPath(const std::string& name)
{
    if (const char* dir = std::getenv("TWONK_CELLS"); dir && *dir)
        return std::string(dir) + "/" + name;
    char exe[4096];
    const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    std::string dir = n > 0 ? std::string(exe, static_cast<std::size_t>(n)) : std::string(".");
    const std::size_t slash = dir.rfind('/');
    dir = slash == std::string::npos ? "." : dir.substr(0, slash);
    return dir + "/cells/" + name;
}

void CellHost::setSampleRate(unsigned int rate)
{
    if (impl->shm && rate > 0)
        impl->shm->sampleRate.store(rate, std::memory_order_release);
}

bool CellHost::live() const { return impl->isLive.load(std::memory_order_acquire); }
unsigned int CellHost::generation() const { return impl->gen.load(std::memory_order_acquire); }
int CellHost::pid() const { return impl->childPid.load(std::memory_order_acquire); }
unsigned int CellHost::restarts() const { return impl->restartCount.load(std::memory_order_relaxed); }
std::uint64_t CellHost::lateBlocks() const
{
    std::uint64_t n = 0;
    for (const Pipe& pipe : impl->pipes) n += pipe.late.load(std::memory_order_relaxed);
    return n;
}
int CellHost::instances() const { return impl->instanceCount.load(std::memory_order_acquire); }
void CellHost::restart() { impl->restartAsked.store(true, std::memory_order_release); }

std::string CellHost::lastEvent() const
{
    std::lock_guard<std::mutex> g(impl->lock);
    return impl->event;
}

cell::Shared* CellHost::shared() const { return impl->shm; }
void* CellHost::extra() const { return impl->shm && impl->extraBytes ? static_cast<void*>(impl->shm + 1) : nullptr; }

bool CellHost::descriptor(cell::Descriptor& out) const
{
    std::lock_guard<std::mutex> g(impl->lock);
    if (impl->desc.instances == 0)
        return false;
    out = impl->desc;
    return true;
}

int CellHost::paramIndex(const std::string& id) const
{
    std::lock_guard<std::mutex> g(impl->lock);
    for (std::uint32_t i = 0; i < impl->desc.paramCount; ++i)
        if (id == impl->desc.params[i].id)
            return static_cast<int>(i);
    return -1;
}

void CellHost::setParam(int instance, int index, float value)
{
    if (!impl->shm || instance < 0 || instance >= cell::maxInstances || index < 0 || index >= cell::maxParams)
        return;
    cell::Instance& in = impl->shm->instance[instance];
    in.param[index].store(value, std::memory_order_relaxed);
    std::uint64_t& set = impl->paramSet[static_cast<std::size_t>(instance)][static_cast<std::size_t>(index / 64)];
    if (!(set & (std::uint64_t{1} << (index % 64)))) {
        set |= std::uint64_t{1} << (index % 64);
        in.paramSet[index / 64].store(set, std::memory_order_relaxed);
    }
    // one writer: a plain store of the next count, released after the value; then the cell's
    // thread is woken, so it takes the value without waiting for a block (the control thread's
    // syscall, never the audio thread's)
    in.paramGen.store(++impl->paramGen[static_cast<std::size_t>(instance)], std::memory_order_release);
    cell::futexWake(in.lane.request);
}

bool CellHost::paramText(int instance, int index, char* out, std::size_t size) const
{
    if (!live() || instance < 0 || instance >= instances() || index < 0 || index >= cell::maxParams || size == 0)
        return false;
    const cell::Instance& in = impl->shm->instance[instance];
    const std::uint32_t before = in.textSeq.load(std::memory_order_acquire);
    if (before & 1u)
        return false;
    char t[cell::textSize];
    std::memcpy(t, in.text[index], sizeof t);
    std::atomic_thread_fence(std::memory_order_acquire);
    if (in.textSeq.load(std::memory_order_relaxed) != before)
        return false;
    t[cell::textSize - 1] = 0;
    std::snprintf(out, size, "%s", t);
    return t[0] != 0;
}

bool CellHost::stands(int instance, int index, float& out) const
{
    if (!live() || instance < 0 || instance >= instances() || index < 0 || index >= cell::maxParams)
        return false;
    out = impl->shm->instance[instance].stands[index].load(std::memory_order_relaxed);
    return true;
}

int CellHost::takeMeters(int instance, float* out, int capacity)
{
    if (!live() || instance < 0 || instance >= instances())
        return 0;
    int count;
    {
        std::lock_guard<std::mutex> g(impl->lock);
        count = std::min(static_cast<int>(impl->desc.meterCount), capacity);
    }
    cell::Instance& in = impl->shm->instance[instance];
    for (int m = 0; m < count; ++m) out[m] = in.meter[m].load(std::memory_order_relaxed);
    in.meterTake.store(++impl->meterTake[static_cast<std::size_t>(instance)], std::memory_order_release);
    return count;
}

int CellHost::trace(int instance, int index, float* out, int capacity) const
{
    if (!live() || instance < 0 || instance >= instances() || index < 0 || index >= cell::maxTraces) return 0;
    cell::Trace& t = impl->shm->instance[instance].trace[index];
    t.asked.store(t.asked.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);   // somebody looks
    return t.read(out, capacity);
}

bool CellHost::sendMidi(int instance, const cell::MidiEvent& event)
{
    return impl->shm && instance >= 0 && instance < instances() && impl->shm->instance[instance].midiIn.push(event);
}

bool CellHost::sendLock(int instance, std::uint32_t at, int index, float value, std::uint32_t frames)
{
    if (index < 0 || index >= cell::maxParams) return false;
    cell::MidiEvent events[cell::lockEvents];
    cell::encodeLock({at, static_cast<std::uint32_t>(index), value, frames}, events);
    for (const cell::MidiEvent& e : events)
        if (!sendMidi(instance, e)) return false;
    return true;
}

bool CellHost::receiveMidi(int instance, cell::MidiEvent& event)
{
    return impl->shm && instance >= 0 && instance < instances() && impl->shm->instance[instance].midiOut.pop(event);
}

std::int64_t CellHost::nowNs()
{
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<std::int64_t>(t.tv_sec) * 1000000000 + t.tv_nsec;
}

bool CellHost::process(int instance, float* left, float* right, unsigned int frames, const cell::Transport& transport,
                       const BlockOptions& options)
{
    // once a cell has been up, an instance stays one block late while it is down (dry blocks),
    // so a crash or a restart does not make the signal jump
    const bool up = live();
    if ((!up && generation() == 0) || instance < 0 || instance >= instances() || frames == 0 ||
        frames > static_cast<unsigned int>(cell::maxFrames))
        return false;
    Pipe& pipe = impl->pipes[static_cast<std::size_t>(instance)];
    cell::Lane& lane = impl->shm->instance[instance].lane;
    const std::int64_t ms = nowMs();
    const bool sync = synchronous.load(std::memory_order_relaxed);
    if (sync != pipe.sync) {   // a new mode: the block before is not taken (it would come twice, or not at all)
        pipe.sync = sync;
        pipe.frames = 0;
    }
    std::copy(left, left + frames, pipe.cur[0].data());
    std::copy(right, right + frames, pipe.cur[1].data());

    Pipe::From from = Pipe::From::dry;
    // pipelined, the block before: the cell's output if it is back, else that block dry; a block
    // of a new length has no block before it and goes straight through (once)
    if (!sync && pipe.seq != 0 && pipe.frames == frames) {
        cell::Block& b = lane.block[pipe.seq % cell::pipelineDepth];
        if (up && b.doneSeq.load(std::memory_order_acquire) == pipe.seq) {
            for (unsigned int i = 0; i < frames; ++i) {
                left[i] = b.out[0][i];
                right[i] = b.out[1][i];
            }
            pipe.lastBack.store(ms, std::memory_order_relaxed);
            from = Pipe::From::cell;
        } else {
            std::copy(pipe.prev[0].data(), pipe.prev[0].data() + frames, left);
            std::copy(pipe.prev[1].data(), pipe.prev[1].data() + frames, right);
            if (up)
                pipe.late.store(pipe.late.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        }
    }

    // still on the block before, which went out dry: it hangs, or needs more than a whole block. Not waited for: the
    // cells after it have the time
    const bool open = sync && pipe.seq != 0 && pipe.sent && lane.block[pipe.seq % cell::pipelineDepth].doneSeq.load(std::memory_order_acquire) != pipe.seq;
    const std::uint32_t seq = pipe.seq + 1;
    const bool sent = up && impl->publish(pipe, lane, seq, frames, pipe.cur[0].data(), pipe.cur[1].data(), transport, options);

    // synchronous: this block's output, waited for until the deadline; missed, the block goes out dry
    if (sync) {
        const bool back = sent && impl->waitFor(lane, seq, open ? 0 : options.deadlineNs);
        if (back) {
            from = Pipe::From::cell;
            const cell::Block& b = lane.block[seq % cell::pipelineDepth];
            for (unsigned int i = 0; i < frames; ++i) {
                left[i] = b.out[0][i];
                right[i] = b.out[1][i];
            }
            pipe.lastBack.store(ms, std::memory_order_relaxed);
        } else if (up && pipe.seq != 0 && lane.block[pipe.seq % cell::pipelineDepth].doneSeq.load(std::memory_order_acquire) == pipe.seq) {
            // past the deadline, but the block before came back since: late, not stuck - the
            // watchdog leaves it be (the late count says it)
            pipe.lastBack.store(ms, std::memory_order_relaxed);
            if (pipe.frames == frames) ++pipe.missed;
        }
        if (!back && up && pipe.frames == frames)
            pipe.late.store(pipe.late.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        if (pipe.missed >= missesMost) {   // it has not the time here: better its sound a block later than one with holes
            synchronous.store(false, std::memory_order_relaxed);
            behind.store(true, std::memory_order_relaxed);
            pipe.counted = pipe.missed = 0;
        } else if (++pipe.counted >= missesOf) pipe.counted = pipe.missed = 0;
    }
    pipe.join(from, left, right, frames);
    pipe.sent = sent;
    pipe.lastOut.store(ms, std::memory_order_relaxed);
    pipe.seq = seq;
    pipe.frames = frames;
    std::swap(pipe.prev[0], pipe.cur[0]);
    std::swap(pipe.prev[1], pipe.cur[1]);
    return true;
}

bool CellHost::beginBlock(int instance, unsigned int frames, const cell::Transport& transport, const BlockOptions& options)
{
    if (!live() || instance < 0 || instance >= instances() || frames == 0 || frames > static_cast<unsigned int>(cell::maxFrames))
        return false;
    Pipe& pipe = impl->pipes[static_cast<std::size_t>(instance)];
    cell::Lane& lane = impl->shm->instance[instance].lane;
    const bool sync = synchronous.load(std::memory_order_relaxed);
    if (sync != pipe.sync) {
        pipe.sync = sync;
        pipe.frames = 0;
    }
    pipe.ready = false;
    if (!sync && pipe.seq != 0 && pipe.frames == frames) {   // the block before, taken before its slot is used again
        const cell::Block& b = lane.block[pipe.seq % cell::pipelineDepth];
        if (b.doneSeq.load(std::memory_order_acquire) == pipe.seq) {
            std::copy(b.out[0], b.out[0] + frames, pipe.cur[0].data());
            std::copy(b.out[1], b.out[1] + frames, pipe.cur[1].data());
            pipe.ready = true;
        }
    }
    const std::uint32_t seq = pipe.seq + 1;
    pipe.sent = impl->publish(pipe, lane, seq, frames, nullptr, nullptr, transport, options);
    pipe.seq = seq;
    return true;
}

bool CellHost::endBlock(int instance, float* left, float* right, unsigned int frames, std::int64_t deadlineNs)
{
    if (instance < 0 || instance >= instances())
        return false;
    Pipe& pipe = impl->pipes[static_cast<std::size_t>(instance)];
    cell::Lane& lane = impl->shm->instance[instance].lane;
    bool back;
    if (pipe.sync) {
        back = pipe.sent && impl->waitFor(lane, pipe.seq, deadlineNs);
        if (back) {
            const cell::Block& b = lane.block[pipe.seq % cell::pipelineDepth];
            std::copy(b.out[0], b.out[0] + frames, left);
            std::copy(b.out[1], b.out[1] + frames, right);
        }
    } else {
        back = pipe.ready;
        if (back) {
            std::copy(pipe.cur[0].data(), pipe.cur[0].data() + frames, left);
            std::copy(pipe.cur[1].data(), pipe.cur[1].data() + frames, right);
        }
    }
    const std::int64_t ms = nowMs();
    // past the deadline, but the block before came back since: late, not stuck (see process)
    const bool alive = back || (pipe.sync && pipe.seq > 1 &&
                                lane.block[(pipe.seq - 1) % cell::pipelineDepth].doneSeq.load(std::memory_order_acquire) == pipe.seq - 1);
    if (alive)
        pipe.lastBack.store(ms, std::memory_order_relaxed);
    if (!back && pipe.frames == frames)   // not the first block of a length
        pipe.late.store(pipe.late.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    pipe.lastOut.store(ms, std::memory_order_relaxed);
    pipe.frames = frames;
    pipe.heard = back ? pipe.sync ? pipe.seq : pipe.seq - 1 : 0;
    return back;
}

const float* CellHost::output(int instance, int channel) const
{
    if (instance < 0 || instance >= instances() || channel < 0 || channel >= cell::maxChannelsOut)
        return nullptr;
    const std::uint32_t seq = impl->pipes[static_cast<std::size_t>(instance)].heard;
    return seq == 0 ? nullptr : impl->shm->instance[instance].lane.block[seq % cell::pipelineDepth].out[channel];
}

void CellHost::restartPipe(int instance)
{
    if (instance < 0 || instance >= cell::maxInstances)
        return;
    Pipe& pipe = impl->pipes[static_cast<std::size_t>(instance)];
    pipe.frames = 0;
    pipe.from = Pipe::From::nothing;
    pipe.reset = true;
}
