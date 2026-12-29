#include "LoopRecorder.hpp"

#include <sndfile.h>

#include <cmath>
#include <cstring>

/// @file LoopRecorder.cpp
/// @brief The recording thread and the FLAC encoder: see LoopRecorder.hpp.

// --- the encoder: libsndfile's FLAC writer over a vector -----------------------------------------
struct FlacIo {
    static LoopRecorder::Flac& of(void* user) { return *static_cast<LoopRecorder::Flac*>(user); }
    static sf_count_t length(void* user) { return static_cast<sf_count_t>(of(user).bytes.size()); }
    static sf_count_t seek(sf_count_t offset, int whence, void* user)
    {
        LoopRecorder::Flac& f = of(user);
        const std::int64_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? f.pos : static_cast<std::int64_t>(f.bytes.size());
        f.pos = std::max<std::int64_t>(0, base + offset);
        return f.pos;
    }
    static sf_count_t read(void* ptr, sf_count_t count, void* user)
    {
        LoopRecorder::Flac& f = of(user);
        const std::int64_t have = std::max<std::int64_t>(0, static_cast<std::int64_t>(f.bytes.size()) - f.pos);
        const std::int64_t n = std::min<std::int64_t>(have, count);
        if (n > 0) std::memcpy(ptr, f.bytes.data() + f.pos, static_cast<std::size_t>(n));
        f.pos += n;
        return n;
    }
    static sf_count_t write(const void* ptr, sf_count_t count, void* user)
    {
        LoopRecorder::Flac& f = of(user);
        const std::size_t end = static_cast<std::size_t>(f.pos + count);
        if (end > f.bytes.size()) f.bytes.resize(end);
        std::memcpy(f.bytes.data() + f.pos, ptr, static_cast<std::size_t>(count));
        f.pos += count;
        return count;
    }
    static sf_count_t tell(void* user) { return of(user).pos; }
};

namespace {
SF_VIRTUAL_IO virtualIo = {FlacIo::length, FlacIo::seek, FlacIo::read, FlacIo::write, FlacIo::tell};
}

LoopRecorder::Flac::Flac(unsigned rate, int channels)
{
    bytes.reserve(4u << 20);
    SF_INFO info{};
    info.samplerate = static_cast<int>(rate);
    info.channels = channels;
    info.format = SF_FORMAT_FLAC | SF_FORMAT_PCM_24;
    SNDFILE* f = sf_open_virtual(&virtualIo, SFM_WRITE, &info, this);
    if (!f) return;
    double level = 0.5;   // libsndfile's 0..1: FLAC level ~5, fast and well below real time on the Pi
    sf_command(f, SFC_SET_COMPRESSION_LEVEL, &level, sizeof level);
    sf_command(f, SFC_SET_CLIPPING, nullptr, SF_TRUE);
    file = f;
}

LoopRecorder::Flac::~Flac()
{
    if (file) sf_close(static_cast<SNDFILE*>(file));
}

void LoopRecorder::Flac::write(const float* interleaved, std::int64_t frames)
{
    if (!file || frames <= 0) return;
    sf_writef_float(static_cast<SNDFILE*>(file), interleaved, frames);
    written += frames;
}

std::vector<std::uint8_t> LoopRecorder::Flac::finish()
{
    if (file) {
        sf_close(static_cast<SNDFILE*>(file));   // writes the STREAMINFO back at the start
        file = nullptr;
    }
    return std::move(bytes);
}

// --- the recorder ------------------------------------------------------------------------------
LoopRecorder::LoopRecorder(std::function<void(MasterTap*)> a, const TransportLine& l) : attach(std::move(a)), line(l)
{
    worker = std::thread([this] { run(); });
}

LoopRecorder::~LoopRecorder()
{
    setOn(false);
    quit = true;
    if (worker.joinable()) worker.join();
}

void LoopRecorder::setOn(bool want)
{
    if (on.exchange(want) == want) return;
    if (attach) attach(want ? &tap : nullptr);
    std::lock_guard<std::mutex> guard(lock);
    state.on = want;
}

std::shared_ptr<const LoopRecorder::Loop> LoopRecorder::last() const
{
    std::lock_guard<std::mutex> guard(lock);
    return lastLoop;
}

LoopRecorder::Status LoopRecorder::status() const
{
    std::lock_guard<std::mutex> guard(lock);
    Status s = state;
    s.dropped = tap.droppedBlocks();
    return s;
}

void LoopRecorder::run()
{
    std::unique_ptr<Flac> enc;
    std::int64_t encIndex = -1;      // the loop being encoded
    bool encWhole = false;           // it began on its boundary
    std::int64_t expect = -1;        // the frame the next block should start on
    double encBpm = 120.0;
    int encBars = 4;
    std::vector<float> samples;
    MasterTap::Block b;
    const auto abandon = [&] { enc.reset(); encIndex = -1; encWhole = false; };
    const auto publish = [&](unsigned rate) {
        auto loop = std::make_shared<Loop>();
        loop->frames = enc->frames();
        loop->flac = enc->finish();
        loop->rate = rate;
        loop->bpm = encBpm;
        loop->bars = encBars;
        loop->index = encIndex;
        loop->finished = std::chrono::system_clock::now();
        std::lock_guard<std::mutex> guard(lock);
        previousLoop = lastLoop;
        lastLoop = loop;
        ++state.loopsDone;
    };
    while (!quit) {
        if (!on) {
            abandon();
            expect = -1;
            tap.clear();
            {
                std::lock_guard<std::mutex> guard(lock);
                state.recording = false;
                state.progress = 0.0;
                state.bytesSoFar = 0;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        if (!tap.pop(b, samples)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        if (expect >= 0 && b.frame != expect) abandon();   // a gap: what was being recorded is not whole
        expect = b.frame + b.frames;
        const TransportLine::Snapshot s = line.read();
        const int bars = barCount.load();
        const double loopTicks = static_cast<double>(bars) * 4.0 * TransportLine::ppqn;
        double progress = 0.0;
        std::int64_t i = 0;
        const std::int64_t n = b.frames;
        while (i < n) {
            if (!s.running || s.ticksPerFrame() <= 0.0) { abandon(); break; }
            const std::int64_t f = b.frame + i;
            const double tick = s.tickAt(f);
            if (tick < 0.0) {   // before the start: on to the frame tick 0 falls on
                const std::int64_t zero = static_cast<std::int64_t>(std::ceil(s.frameAt(0.0)));
                i = std::max(i + 1, zero - b.frame);
                continue;
            }
            const std::int64_t idx = static_cast<std::int64_t>(std::floor(tick / loopTicks));
            const std::int64_t next = static_cast<std::int64_t>(std::ceil(s.frameAt(static_cast<double>(idx + 1) * loopTicks)));
            const std::int64_t end = std::clamp<std::int64_t>(next - b.frame, i + 1, n);
            if (idx != encIndex) {
                if (enc && encWhole && idx == encIndex + 1 && encBars == bars) publish(b.rate);
                enc = std::make_unique<Flac>(b.rate);
                encIndex = idx;
                encWhole = tick - static_cast<double>(idx) * loopTicks < s.ticksPerFrame() * 1.5;   // on its first frame
                encBpm = s.bpm;
                encBars = bars;
            }
            enc->write(samples.data() + 2 * i, end - i);
            progress = (tick - static_cast<double>(idx) * loopTicks) / loopTicks;
            i = end;
        }
        std::lock_guard<std::mutex> guard(lock);
        state.recording = enc != nullptr;
        state.progress = enc ? progress : 0.0;
        state.bytesSoFar = enc ? enc->size() : 0;
    }
}
