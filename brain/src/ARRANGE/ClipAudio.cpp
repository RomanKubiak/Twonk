#include "ClipAudio.hpp"

#include "LOOP/LoopFiles.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

/// @file ClipAudio.cpp
/// @brief The clips' sound files: read, kept, let go.

ClipAudio::~ClipAudio()
{
    if (job.valid()) job.wait();
}

std::string ClipAudio::resolved(const std::string& file) const { return file.rfind("@/", 0) == 0 ? root + file.substr(1) : file; }
std::string ClipAudio::named(const std::string& path) const { return !root.empty() && path.rfind(root + "/", 0) == 0 ? "@" + path.substr(root.size()) : path; }

std::shared_ptr<const ClipAudio::Sound> ClipAudio::get(const std::string& file)
{
    const auto it = files.find(file);
    if (it == files.end()) { files[file].state = loading; return nullptr; }
    return it->second.sound;
}
ClipAudio::State ClipAudio::state(const std::string& file) const
{
    const auto it = files.find(file);
    return it == files.end() ? absent : it->second.state;
}
std::string ClipAudio::error(const std::string& file) const
{
    const auto it = files.find(file);
    return it == files.end() ? std::string() : it->second.error;
}

void ClipAudio::poll(const std::vector<std::string>& wanted, unsigned now)
{
    if (job.valid()) {
        if (job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        auto [sound, why] = job.get();
        if (const auto it = files.find(reading); it != files.end()) it->second = {sound ? ready : failed, sound, why};
    }
    if (now == 0) return;
    if (now != rate) files.clear(), rate = now;
    for (auto it = files.begin(); it != files.end();) it = std::find(wanted.begin(), wanted.end(), it->first) == wanted.end() ? files.erase(it) : std::next(it);
    std::size_t used = 0;
    for (const auto& [name, e] : files)
        if (e.sound) used += e.sound->left.size() * 2 * sizeof(float);
    for (const std::string& name : wanted) {
        if (name.empty()) continue;
        Entry& e = files[name];
        if (e.state == ready || e.state == failed) continue;
        e.state = loading, reading = name;
        job = std::async(std::launch::async, [path = resolved(name), now, used]() -> std::pair<std::shared_ptr<const Sound>, std::string> {
            std::error_code ec;
            const auto size = std::filesystem::file_size(path, ec);
            if (ec) return {nullptr, "NOT THERE"};
            if (size > room || used + size > room) return {nullptr, "NO ROOM IN MEMORY"};
            auto s = std::make_shared<Sound>();
            std::string why;
            if (!loopfiles::readWav(path, now, s->left, s->right, why)) return {nullptr, why};
            s->seconds = static_cast<double>(s->left.size()) / now;
            if (s->seconds > longest) return {nullptr, "TOO LONG"};
            if (used + s->left.size() * 2 * sizeof(float) > room) return {nullptr, "NO ROOM IN MEMORY"};
            for (std::size_t i = 0; i < s->left.size(); i += peakFrames) {
                float most = 0.0f;
                for (std::size_t k = i; k < std::min(s->left.size(), i + peakFrames); ++k) most = std::max({most, std::fabs(s->left[k]), std::fabs(s->right[k])});
                s->peaks.push_back(most);
            }
            return {std::move(s), ""};
        });
        return;
    }
}
