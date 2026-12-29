#include "SessionStore.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

/// @file SessionStore.cpp
/// @brief The sessions' files on disk (SessionStore.hpp).

namespace fs = std::filesystem;

namespace {

constexpr const char* magic = "twonk-session 1\n";
constexpr const char* extension = ".gcs";

std::uint32_t crc32(const char* data, std::size_t size)
{
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= static_cast<unsigned char>(data[i]);
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

/// @brief Write all of @p text to @p fd.
bool writeAll(int fd, const std::string& text)
{
    std::size_t done = 0;
    while (done < text.size()) {
        const ssize_t n = ::write(fd, text.data() + done, text.size() - done);
        if (n <= 0)
            return false;
        done += static_cast<std::size_t>(n);
    }
    return true;
}

}  // namespace

SessionStore::~SessionStore()
{
    stop();
}

void SessionStore::start(std::string root)
{
    if (active())
        return;
    if (!root.empty() && root.back() != '/')
        root += '/';
    sessionsDir = root + "sessions/";
    autosaveDir = root + "autosave/";
    std::error_code ec;
    fs::create_directories(sessionsDir, ec);
    fs::create_directories(autosaveDir, ec);

    for (const Entry& entry : listDirectory(autosaveDir))
        if (entry.valid)
            nextSeq = std::max(nextSeq, entry.seq + 1);

    stopping = false;
    worker = std::thread(&SessionStore::run, this);
}

void SessionStore::stop()
{
    if (!worker.joinable())
        return;
    {
        std::lock_guard<std::mutex> guard(lock);
        stopping = true;
    }
    wake.notify_one();
    worker.join();
}

void SessionStore::pushAutosave(std::string body)
{
    if (!active())
        return;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (!ringJob)
            outstanding.fetch_add(1, std::memory_order_relaxed);
        ringJob = std::move(body);
    }
    wake.notify_one();
}

void SessionStore::save(std::string name, std::string body)
{
    if (!active() || !validName(name))
        return;
    {
        std::lock_guard<std::mutex> guard(lock);
        outstanding.fetch_add(1, std::memory_order_relaxed);
        saveJobs.emplace_back(sessionsDir + name + extension, std::move(body));
    }
    wake.notify_one();
}

std::vector<std::pair<std::string, std::string>> SessionStore::takeUnwritten()
{
    std::lock_guard<std::mutex> guard(lock);
    return std::exchange(unwritten, {});
}

void SessionStore::run()
{
    // Linux applies nice() per thread: keep SD card work behind the UI.
    if (::nice(5) == -1) { /* best effort */ }

    std::unique_lock<std::mutex> guard(lock);
    for (;;) {
        wake.wait(guard, [this] { return stopping || ringJob || !saveJobs.empty(); });
        if (!saveJobs.empty()) {
            auto job = std::move(saveJobs.front());
            saveJobs.pop_front();
            guard.unlock();
            if (!write(job.first, 0, job.second)) {
                std::lock_guard<std::mutex> keep(lock);
                unwritten.emplace_back(fs::path(job.first).stem().string(), std::move(job.second));
            }
        } else if (ringJob) {
            std::string body = std::move(*ringJob);
            ringJob.reset();
            guard.unlock();
            const std::uint64_t seq = nextSeq++;
            char slot[32];
            std::snprintf(slot, sizeof slot, "auto-%02d%s", static_cast<int>(seq % ringSize), extension);
            write(autosaveDir + slot, seq, body);
        } else {
            return;  // stopping, and everything queued has been written
        }
        outstanding.fetch_sub(1, std::memory_order_relaxed);
        guard.lock();
    }
}

bool SessionStore::write(const std::string& path, std::uint64_t seq, const std::string& body)
{
    std::string text = magic;
    char line[64];
    std::snprintf(line, sizeof line, "seq %llu\ntime %lld\n", static_cast<unsigned long long>(seq),
                  static_cast<long long>(std::time(nullptr)));
    text += line;
    text += body;
    std::snprintf(line, sizeof line, "end %08x\n", crc32(text.data(), text.size()));
    text += line;

    const std::string temporary = path + ".tmp";
    const int fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    bool ok = fd >= 0 && writeAll(fd, text) && ::fsync(fd) == 0;
    if (fd >= 0)
        ::close(fd);
    ok = ok && ::rename(temporary.c_str(), path.c_str()) == 0;
    if (ok) {  // make the rename itself durable
        const int dir = ::open(fs::path(path).parent_path().c_str(), O_RDONLY | O_DIRECTORY);
        if (dir >= 0) {
            ::fsync(dir);
            ::close(dir);
        }
    } else {
        std::fprintf(stderr, "session: writing %s failed\n", path.c_str());
        ::unlink(temporary.c_str());
    }
    writeFailed.store(!ok, std::memory_order_relaxed);
    return ok;
}

bool SessionStore::read(const std::string& path, std::string& body, Entry* info)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();

    // the header: sessions saved before the project was renamed to Twonk say "groovecan-session 1"
    constexpr const char* legacyMagic = "groovecan-session 1\n";
    std::size_t magicSize = std::char_traits<char>::length(magic);
    if (text.compare(0, magicSize, magic) != 0) {
        magicSize = std::char_traits<char>::length(legacyMagic);
        if (text.compare(0, magicSize, legacyMagic) != 0)
            return false;
    }
    if (text.back() != '\n')
        return false;
    const std::size_t endLine = text.rfind("\nend ", text.size() - 2);
    if (endLine == std::string::npos)
        return false;
    const std::size_t contentSize = endLine + 1;
    std::uint32_t stored = 0;
    if (std::sscanf(text.c_str() + contentSize, "end %8x", &stored) != 1 ||
        stored != crc32(text.data(), contentSize))
        return false;

    unsigned long long seq = 0;
    long long time = 0;
    int consumed = 0;
    if (std::sscanf(text.c_str() + magicSize, "seq %llu\ntime %lld\n%n", &seq, &time, &consumed) != 2 || consumed <= 0)
        return false;
    const std::size_t bodyStart = magicSize + static_cast<std::size_t>(consumed);
    if (bodyStart > contentSize)
        return false;
    body = text.substr(bodyStart, contentSize - bodyStart);
    if (info) {
        info->seq = seq;
        info->time = time;
    }
    return true;
}

std::vector<SessionStore::Entry> SessionStore::listDirectory(const std::string& dir) const
{
    std::vector<Entry> entries;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != extension)
            continue;
        Entry entry;
        entry.path = it->path().string();
        entry.name = it->path().stem().string();
        std::string body;
        entry.valid = read(entry.path, body, &entry);
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::vector<SessionStore::Entry> SessionStore::sessions() const
{
    std::vector<Entry> entries = listDirectory(sessionsDir);
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return entries;
}

std::vector<SessionStore::Entry> SessionStore::autosaves() const
{
    std::vector<Entry> entries = listDirectory(autosaveDir);
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.seq > b.seq; });
    return entries;
}

bool SessionStore::exists(const std::string& name) const
{
    std::error_code ec;
    return fs::exists(sessionsDir + name + extension, ec);
}

bool SessionStore::validName(const std::string& name)
{
    if (name.empty() || name.size() > 24)
        return false;
    return std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}
