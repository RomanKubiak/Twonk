#pragma once

#include "Protocol.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

/// @file Frame.hpp
/// @brief Reading and writing the protocol's frames, with no socket in sight.
///
/// Kept apart from the server and the client so both use the same code and the tests can run it
/// over a buffer. Nothing here allocates beyond the payload it is handed.
namespace telepathy {

/// @brief One frame, as it is read: what it is and what it carries.
struct Frame {
    Kind kind = Kind::json;
    std::vector<std::uint8_t> payload;

    /// @brief The payload as text, for @ref Kind::json.
    std::string text() const { return std::string(payload.begin(), payload.end()); }
};

/// @brief Puts the 5-byte header of a @p kind frame of @p bytes at @p to.
/// @note @p to must have room for @ref headerBytes.
void writeHeader(std::uint8_t* to, Kind kind, std::uint32_t bytes);

/// @brief Appends a whole frame to @p out.
void append(std::vector<std::uint8_t>& out, Kind kind, const void* data, std::size_t bytes);

/// @brief Appends a @ref Kind::json frame carrying @p json.
void appendJson(std::vector<std::uint8_t>& out, const std::string& json);

/// @brief Appends a @ref Kind::blob frame: @p request, then @p bytes of @p data.
void appendBlob(std::vector<std::uint8_t>& out, std::uint32_t request, const void* data, std::size_t bytes);

/// @brief Appends a @ref Kind::audio frame: @p when on the server clock, then the samples.
/// @param samples interleaved 16-bit stereo at @ref audioRate.
void appendAudio(std::vector<std::uint8_t>& out, double when, const std::int16_t* samples, std::size_t count);

/// @brief Takes the first whole frame out of @p in.
/// @param[out] out the frame, when one was there.
/// @param[out] why why the stream is no good, when false is returned with @p in untouched.
/// @return true when @p out was filled and those bytes removed from @p in; false when more bytes
///         are needed (@p why empty) or the stream is broken (@p why says how).
bool take(std::vector<std::uint8_t>& in, Frame& out, std::string& why);

/// @brief What a @ref Kind::blob payload holds.
struct Blob {
    std::uint32_t request = 0;
    const std::uint8_t* data = nullptr;
    std::size_t bytes = 0;
};

/// @brief Reads a @ref Kind::blob payload; false if it is too short to be one.
/// @note @p out points into @p payload and lives only as long as it does.
bool readBlob(const std::vector<std::uint8_t>& payload, Blob& out);

/// @brief What a @ref Kind::audio payload holds.
struct Audio {
    double when = 0.0;             ///< the server time the first sample was made
    const std::int16_t* samples = nullptr;
    std::size_t count = 0;         ///< samples, not frames: two to a frame
};

/// @brief Reads a @ref Kind::audio payload; false if it is too short or not a whole frame count.
/// @note @p out points into @p payload and lives only as long as it does.
bool readAudio(const std::vector<std::uint8_t>& payload, Audio& out);

}  // namespace telepathy
