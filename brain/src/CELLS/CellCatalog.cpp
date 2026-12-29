#include "CellCatalog.hpp"

#include "CellHost.hpp"
#include "cell/Abi.hpp"
#include "json.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

/// @file CellCatalog.cpp
/// @brief The cells there are; see CellCatalog.hpp.

namespace {

constexpr int describeMs = 2000;          ///< A cell that has not answered by then is killed.
constexpr std::size_t maxAnswer = 1u << 20;

/// @brief Run @p path --describe and take what it prints on stdout: no shared memory, no
///        realtime threads, stdin from /dev/null. False and @p error when it fails.
bool describe(const std::string& path, std::string& out, std::string& error)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) {
        error = "no pipe";
        return false;
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&actions, fds[1], 1);
    posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    char arg0[] = "cell", arg1[] = "--describe";
    char* argv[] = {arg0, arg1, nullptr};
    pid_t pid = 0;
    const int rc = posix_spawn(&pid, path.c_str(), &actions, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(fds[1]);
    if (rc != 0) {
        close(fds[0]);
        error = std::string("cannot run: ") + std::strerror(rc);
        return false;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(describeMs);
    char buf[4096];
    bool timedOut = false;
    for (;;) {
        const int left = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count());
        if (left <= 0) {
            timedOut = true;
            break;
        }
        pollfd p{fds[0], POLLIN, 0};
        if (poll(&p, 1, left) <= 0) continue;
        const ssize_t n = read(fds[0], buf, sizeof buf);
        if (n <= 0) break;
        out.append(buf, static_cast<std::size_t>(n));
        if (out.size() > maxAnswer) {
            timedOut = true;
            break;
        }
    }
    close(fds[0]);
    if (timedOut) kill(pid, SIGKILL);
    int status = 0;
    waitpid(pid, &status, 0);
    if (timedOut) {
        error = "did not answer --describe";
        return false;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        error = "--describe failed";
        return false;
    }
    return true;
}

}  // namespace

bool CellCatalog::parse(const std::string& text, Entry& e, std::string& error)
{
    try {
        const nlohmann::json j = nlohmann::json::parse(text);
        const unsigned abi = j.value("abi", 0u);
        if (abi != cell::abiVersion) {
            error = "built for abi " + std::to_string(abi) + ", the core is " + std::to_string(cell::abiVersion) + ": rebuild it";
            return false;
        }
        e.name = j.value("name", std::string());
        e.category = j.value("category", std::string());
        e.deduced = e.category.empty();
        if (e.deduced) e.category = j.value("deduced", std::string("utility"));
        const nlohmann::json audio = j.value("audio", nlohmann::json::object());
        e.audioIn = audio.value("in", 0u);
        e.audioOut = audio.value("out", 0u);
        e.pairsIn = audio.value("pairsIn", 0u);
        e.pairsOut = audio.value("pairsOut", 0u);
        const nlohmann::json midi = j.value("midi", nlohmann::json::object());
        e.midiIn = midi.value("in", 0u);
        e.midiOut = midi.value("out", 0u);
        e.rawIn = midi.value("rawIn", 0u);
        e.rawOut = midi.value("rawOut", 0u);
        e.devices = midi.value("devices", false);
        e.params = static_cast<unsigned>(static_cast<unsigned>(j.value("params", nlohmann::json::array()).size())) + j.value("controls", 0u);   // an instrument's are its panel's
        e.meters = static_cast<unsigned>(j.value("meters", nlohmann::json::array()).size());
        if (e.name.empty()) {
            error = "no name";
            return false;
        }
        return true;
    } catch (const std::exception& ex) {
        error = std::string("not a description: ") + ex.what();
        return false;
    }
}

std::string CellCatalog::midiKinds(std::uint32_t bits)
{
    static const char* const names[] = {"NOTE", "POLY AT", "CC", "PROGRAM", "AT", "BEND", "CLOCK", "SYSEX", "KNOBS"};
    std::string s;
    for (int i = 0; i < 9; ++i)
        if (bits & (1u << i)) s += (s.empty() ? "" : " ") + std::string(names[i]);
    return s.empty() ? "-" : s;
}

void CellCatalog::scan(const std::string& where)
{
    dir = where;
    if (dir.empty()) {
        dir = CellHost::defaultPath("");
        if (!dir.empty() && dir.back() == '/') dir.pop_back();
    }
    list.clear();
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    std::vector<std::string> names;
    while (const dirent* f = readdir(d)) {
        if (f->d_name[0] == '.') continue;
        const std::string path = dir + "/" + f->d_name;
        struct stat st{};
        if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & S_IXUSR)) names.push_back(f->d_name);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const std::string& n : names) {
        Entry e;
        e.program = n;
        std::string text, error;
        if (!describe(dir + "/" + n, text, error) || !parse(text, e, error)) {
            e.error = error;
            if (e.name.empty()) e.name = n;
            std::fprintf(stderr, "cells: %s: %s\n", n.c_str(), error.c_str());
        }
        list.push_back(std::move(e));
    }
    std::fprintf(stderr, "cells: %zu in %s\n", list.size(), dir.c_str());
}

std::map<std::string, std::vector<const CellCatalog::Entry*>> CellCatalog::byCategory() const
{
    std::map<std::string, std::vector<const Entry*>> groups;
    for (const Entry& e : list)
        if (e.error.empty()) groups[e.category].push_back(&e);
    return groups;
}

const CellCatalog::Entry* CellCatalog::find(const std::string& program) const
{
    for (const Entry& e : list)
        if (e.program == program) return &e;
    return nullptr;
}
