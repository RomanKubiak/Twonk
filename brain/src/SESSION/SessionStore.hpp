#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

/// @file SessionStore.hpp
/// @brief Session files on the SD card: named saves and the autosave ring, written on their own thread.

/// @brief Keeps session files on disk without ever blocking the UI on the SD card.
///
/// Named saves go to `<root>/sessions/NAME.gcs`. Autosaves go to a ring of @ref ringSize files,
/// `<root>/autosave/auto-NN.gcs`: each write takes the next sequence number and replaces slot
/// `sequence % ringSize`, so the last @ref ringSize states always exist. The sequence number is in
/// each file, so the ring carries on where it left off after a restart.
///
/// Every write goes to a temporary file, is fsynced and then renamed over the target, so a power
/// cut leaves either the old file or the new one. The file format wraps the body from
/// `Session`:
///
///     twonk-session 1
///     seq 17
///     time 1762600000
///     ...body lines...
///     end 1a2b3c4d          (CRC-32 of everything above this line)
///
/// If the writer falls behind, only the newest autosave waits in memory; named saves are all kept.
class SessionStore {
public:
    static constexpr int ringSize = 20;  ///< Autosave states kept.

    /// @brief One file on disk.
    struct Entry {
        std::string path;       ///< Full path.
        std::string name;       ///< File name without directory or extension.
        std::int64_t time = 0;  ///< Unix time it was written.
        std::uint64_t seq = 0;  ///< Autosave sequence number (0 for named saves).
        bool valid = false;     ///< Header and CRC check out.
    };

    SessionStore() = default;
    ~SessionStore();
    SessionStore(const SessionStore&) = delete;
    SessionStore& operator=(const SessionStore&) = delete;

    /// @brief Create the directories, find where the ring left off and start the writer thread.
    /// @param root Directory holding `sessions/` and `autosave/`.
    void start(std::string root);

    /// @brief Finish every queued write and stop the writer thread. Safe to call twice.
    void stop();

    bool active() const { return worker.joinable(); }  ///< @brief Whether @ref start has run.

    /// @brief Queue a state for the ring; a state still waiting is replaced by this newer one.
    /// @param body Session body text.
    void pushAutosave(std::string body);

    /// @brief Queue a named save.
    /// @param name File name without extension (see @ref validName).
    /// @param body Session body text.
    void save(std::string name, std::string body);

    /// @brief The named saves that could not be written (name, body), once: for another folder.
    ///        Call it while stopped.
    std::vector<std::pair<std::string, std::string>> takeUnwritten();

    /// @brief Whether a write is queued or in progress.
    bool busy() const { return outstanding.load(std::memory_order_relaxed) > 0; }

    /// @brief Whether the most recent write failed (disk full, read-only, ...).
    bool lastWriteFailed() const { return writeFailed.load(std::memory_order_relaxed); }

    std::vector<Entry> sessions() const;   ///< @brief Named saves, sorted by name.
    std::vector<Entry> autosaves() const;  ///< @brief Ring entries, newest first.

    /// @brief Whether a named save exists.
    bool exists(const std::string& name) const;

    /// @brief Whether @p name is a safe file name: 1-24 of A-Z, 0-9, '-' and '_'.
    static bool validName(const std::string& name);

    /// @brief Read and verify a session file.
    /// @param path      File to read.
    /// @param[out] body The session body, when valid.
    /// @param[out] info Header fields; may be nullptr.
    /// @return @c true if the file is complete and its CRC matches.
    static bool read(const std::string& path, std::string& body, Entry* info = nullptr);

private:
    void run();                                ///< @brief Writer thread body.
    bool write(const std::string& path, std::uint64_t seq, const std::string& body);  ///< @brief Atomic write. @return whether it is on disk.
    std::vector<Entry> listDirectory(const std::string& dir) const;  ///< @brief Read every file of a directory.

    std::string sessionsDir;                   ///< Named saves.
    std::string autosaveDir;                   ///< The ring.
    std::thread worker;                        ///< Writer thread.
    mutable std::mutex lock;                   ///< Guards the job fields below.
    std::condition_variable wake;              ///< Signals the writer.
    std::optional<std::string> ringJob;        ///< Newest autosave waiting to be written.
    std::deque<std::pair<std::string, std::string>> saveJobs;  ///< (path, body) of named saves.
    std::vector<std::pair<std::string, std::string>> unwritten;  ///< See @ref takeUnwritten.
    bool stopping = false;                     ///< The writer should drain and exit.
    std::uint64_t nextSeq = 1;                 ///< Next autosave sequence number (writer thread).
    std::atomic<int> outstanding{0};           ///< Writes queued or running.
    std::atomic<bool> writeFailed{false};      ///< Last write failed.
};
