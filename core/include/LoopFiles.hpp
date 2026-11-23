#pragma once

#include "Looper.hpp"

#include <cstddef>
#include <string>
#include <vector>

/// @file LoopFiles.hpp
/// @brief The looper's files and analysis: where a loop's hits are, loops read from WAV files,
///        and whole racks saved and loaded.
namespace loopfiles {

// --- rhythm ---------------------------------------------------------------------------------
/// @brief The hits in a loop: onsets found by spectral flux (a 1024-point FFT every 256
///        frames, the rise in log magnitude summed over the bins) against an adaptive
///        threshold, each moved back to where its attack starts and onto a zero crossing,
///        so a cut there does not click. @p sensitivity 0..1: more finds softer hits.
/// @return frames, ascending, none in the first 10 ms.
std::vector<std::size_t> onsets(const std::vector<float>& left, const std::vector<float>& right, unsigned int rate, float sensitivity);
/// @brief The marker in @p marks nearest @p frame, or @p frame itself when none is within
///        @p reach frames.
std::size_t snap(const std::vector<std::size_t>& marks, std::size_t frame, std::size_t reach);
/// @brief The transport's grid over a loop: a marker every @p beatsEach beats (1: beats,
///        0.25: sixteenths), in frames.
std::vector<std::size_t> grid(const Looper::Loop& loop, double beatsEach);

// --- audio files ----------------------------------------------------------------------------
/// @brief Read a WAV file (PCM 8 / 16 / 24 / 32 bit, float 32 / 64, any channels: mono doubled,
///        more than two taken as the first two) at @p rate, resampled if it was another.
/// @return false, with @p error, when it is not one.
bool readWav(const std::string& path, unsigned int rate, std::vector<float>& left, std::vector<float>& right, std::string& error);
/// @brief Write @p left / @p right as a 32-bit float stereo WAV.
bool writeWav(const std::string& path, unsigned int rate, const std::vector<float>& left, const std::vector<float>& right);
/// @brief A loop from a WAV file: its length in beats rounded at @p bpm (to whole beats, or
///        quarters under one), its name the file's.
Looper::LoopPtr loadLoop(const std::string& path, unsigned int rate, double bpm, std::string& error);
/// @brief The WAV files in @p dir (and one folder down), sorted.
std::vector<std::string> audioFiles(const std::string& dir);

// --- racks ----------------------------------------------------------------------------------
/// @brief Save @p loops as a rack in folder @p dir (made if missing): rack.txt and a WAV each.
bool saveRack(const std::vector<Looper::LoopPtr>& loops, const std::string& dir, unsigned int rate, std::string& error);
/// @brief The loops of the rack saved in @p dir, read at @p rate.
std::vector<Looper::LoopPtr> loadRack(const std::string& dir, unsigned int rate, std::string& error);
/// @brief The racks saved under @p root (each a folder with a rack.txt), newest first.
std::vector<std::string> savedRacks(const std::string& root);

}  // namespace loopfiles
