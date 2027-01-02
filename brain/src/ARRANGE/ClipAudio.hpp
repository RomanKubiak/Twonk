#pragma once

#include <future>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

/// @file ClipAudio.hpp
/// @brief The sound files of the ARRANGE page's clips, in memory: read on a thread of their own, one after another.

/// @brief Files asked for by name, there once they are read.
class ClipAudio {
public:
    static constexpr double longest = 900.0;      ///< seconds of one file; a longer one is not read
    static constexpr std::size_t room = std::size_t{600} << 20;   ///< bytes for all of them
    static constexpr int peakFrames = 256;        ///< frames a peak
    /// @brief One file.
    struct Sound {
        std::vector<float> left, right;           ///< at the engine's rate
        std::vector<float> peaks;                 ///< the most of each stretch of @ref peakFrames, for the screen
        double seconds = 0.0;
    };
    enum State { absent, loading, ready, failed };

    /// @brief The file, or null while it is read or when it cannot be (@ref state). Asking for it starts that.
    std::shared_ptr<const Sound> get(const std::string& file);
    State state(const std::string& file) const;
    std::string error(const std::string& file) const;   ///< why it failed
    /// @brief Every frame: what was read is taken up, the next begun, what is not in @p wanted let go. Another @p rate: all anew.
    void poll(const std::vector<std::string>& wanted, unsigned rate);
    std::string root;                             ///< the media folder, "@" in a name
    std::string resolved(const std::string& file) const;   ///< @brief "@/loops/a.wav" as a path.
    std::string named(const std::string& path) const;      ///< @brief The other way, for what is in the folder.
    ~ClipAudio();

private:
    struct Entry { State state = absent; std::shared_ptr<const Sound> sound; std::string error; };
    std::map<std::string, Entry> files;
    std::string reading;
    std::future<std::pair<std::shared_ptr<const Sound>, std::string>> job;
    unsigned rate = 0;
};
