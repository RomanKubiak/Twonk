#include "telepathy/Frame.hpp"

namespace telepathy {
namespace {

/// @brief Puts @p v at @p to, little-endian, whatever this machine is.
void put32(std::uint8_t* to, std::uint32_t v)
{
    to[0] = static_cast<std::uint8_t>(v);
    to[1] = static_cast<std::uint8_t>(v >> 8);
    to[2] = static_cast<std::uint8_t>(v >> 16);
    to[3] = static_cast<std::uint8_t>(v >> 24);
}

/// @brief The little-endian value at @p from.
std::uint32_t get32(const std::uint8_t* from)
{
    return static_cast<std::uint32_t>(from[0]) | static_cast<std::uint32_t>(from[1]) << 8 |
           static_cast<std::uint32_t>(from[2]) << 16 | static_cast<std::uint32_t>(from[3]) << 24;
}

void appendBytes(std::vector<std::uint8_t>& out, const void* data, std::size_t bytes)
{
    const auto* p = static_cast<const std::uint8_t*>(data);
    out.insert(out.end(), p, p + bytes);
}

}  // namespace

void writeHeader(std::uint8_t* to, Kind kind, std::uint32_t bytes)
{
    to[0] = static_cast<std::uint8_t>(kind);
    put32(to + 1, bytes);
}

void append(std::vector<std::uint8_t>& out, Kind kind, const void* data, std::size_t bytes)
{
    std::uint8_t head[headerBytes];
    writeHeader(head, kind, static_cast<std::uint32_t>(bytes));
    appendBytes(out, head, headerBytes);
    if (bytes) appendBytes(out, data, bytes);
}

void appendJson(std::vector<std::uint8_t>& out, const std::string& json)
{
    append(out, Kind::json, json.data(), json.size());
}

void appendBlob(std::vector<std::uint8_t>& out, std::uint32_t request, const void* data, std::size_t bytes)
{
    std::uint8_t head[headerBytes + sizeof(std::uint32_t)];
    writeHeader(head, Kind::blob, static_cast<std::uint32_t>(bytes + sizeof(std::uint32_t)));
    put32(head + headerBytes, request);
    appendBytes(out, head, sizeof head);
    if (bytes) appendBytes(out, data, bytes);
}

void appendAudio(std::vector<std::uint8_t>& out, double when, const std::int16_t* samples, std::size_t count)
{
    const std::size_t sampleBytes = count * sizeof(std::int16_t);
    std::uint8_t head[headerBytes + sizeof(double)];
    writeHeader(head, Kind::audio, static_cast<std::uint32_t>(sampleBytes + sizeof(double)));
    std::memcpy(head + headerBytes, &when, sizeof when);
    appendBytes(out, head, sizeof head);
    if (sampleBytes) appendBytes(out, samples, sampleBytes);
}

bool take(std::vector<std::uint8_t>& in, Frame& out, std::string& why)
{
    why.clear();
    if (in.size() < headerBytes) return false;
    const std::uint32_t bytes = get32(in.data() + 1);
    if (bytes > maxPayload) {
        why = "a frame says it is " + std::to_string(bytes) + " bytes";
        return false;
    }
    const std::uint8_t kind = in[0];
    if (kind != static_cast<std::uint8_t>(Kind::json) && kind != static_cast<std::uint8_t>(Kind::blob) &&
        kind != static_cast<std::uint8_t>(Kind::audio)) {
        why = "a frame is of no known kind";
        return false;
    }
    if (in.size() < headerBytes + bytes) return false;
    out.kind = static_cast<Kind>(kind);
    out.payload.assign(in.begin() + headerBytes, in.begin() + headerBytes + bytes);
    in.erase(in.begin(), in.begin() + headerBytes + bytes);
    return true;
}

bool readBlob(const std::vector<std::uint8_t>& payload, Blob& out)
{
    if (payload.size() < sizeof(std::uint32_t)) return false;
    out.request = get32(payload.data());
    out.data = payload.data() + sizeof(std::uint32_t);
    out.bytes = payload.size() - sizeof(std::uint32_t);
    return true;
}

bool readAudio(const std::vector<std::uint8_t>& payload, Audio& out)
{
    if (payload.size() < sizeof(double)) return false;
    const std::size_t sampleBytes = payload.size() - sizeof(double);
    if (sampleBytes % audioBytesPerFrame != 0) return false;
    std::memcpy(&out.when, payload.data(), sizeof out.when);
    out.samples = reinterpret_cast<const std::int16_t*>(payload.data() + sizeof(double));
    out.count = sampleBytes / sizeof(std::int16_t);
    return true;
}

}  // namespace telepathy
