#include "telepathy/LoopStore.hpp"

#include "telepathy/Auth.hpp"

#include "json.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>

using nlohmann::json;
namespace fs = std::filesystem;

namespace telepathy {
namespace {

/// @brief Whether @p id is 64 lower-case hex digits, so it is safe to build a path from.
bool looksLikeId(const std::string& id)
{
    if (id.size() != 64) return false;
    return std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

json toJson(const LoopInfo& i)
{
    return json{{"id", i.id},   {"user", i.user}, {"codec", i.codec},             {"bytes", i.bytes},
                {"frames", i.frames}, {"rate", i.rate}, {"bpm", i.bpm},           {"bars", i.bars},
                {"beatsPerBar", i.beatsPerBar}, {"tick", i.tick}, {"at", i.at}};
}

bool fromJson(const json& j, LoopInfo& out)
{
    if (!j.is_object()) return false;
    out.id = j.value("id", "");
    out.user = j.value("user", "");
    out.codec = j.value("codec", "flac");
    out.bytes = j.value("bytes", std::uint64_t{0});
    out.frames = j.value("frames", std::int64_t{0});
    out.rate = j.value("rate", audioRate);
    out.bpm = j.value("bpm", 120.0);
    out.bars = j.value("bars", 4);
    out.beatsPerBar = j.value("beatsPerBar", 4);
    out.tick = j.value("tick", 0.0);
    out.at = j.value("at", 0.0);
    return looksLikeId(out.id);
}

}  // namespace

LoopStore::LoopStore(fs::path where) : root(std::move(where))
{
    std::error_code ec;
    fs::create_directories(root, ec);
    scan();
}

fs::path LoopStore::pathOf(const std::string& id) const { return root / id.substr(0, 2) / (id + ".flac"); }

fs::path LoopStore::partOf(const std::string& id) const { return root / id.substr(0, 2) / (id + ".part"); }

void LoopStore::scan()
{
    std::error_code ec;
    for (const fs::directory_entry& top : fs::directory_iterator(root, ec)) {
        if (!top.is_directory()) continue;
        std::error_code inner;
        for (const fs::directory_entry& e : fs::directory_iterator(top.path(), inner)) {
            if (e.path().extension() != ".json") continue;
            std::ifstream in(e.path(), std::ios::binary);
            if (!in) continue;
            LoopInfo info;
            if (!fromJson(json::parse(in, nullptr, false), info)) continue;
            std::error_code there;
            if (!fs::exists(pathOf(info.id), there)) continue;
            loops[info.id] = info;
        }
    }
}

bool LoopStore::has(const std::string& id) const
{
    std::lock_guard<std::mutex> guard(lock);
    return loops.find(id) != loops.end();
}

std::vector<LoopInfo> LoopStore::list() const
{
    std::lock_guard<std::mutex> guard(lock);
    std::vector<LoopInfo> out;
    out.reserve(loops.size());
    for (const auto& [id, info] : loops) out.push_back(info);
    std::sort(out.begin(), out.end(), [](const LoopInfo& a, const LoopInfo& b) { return a.at > b.at; });
    return out;
}

bool LoopStore::get(const std::string& id, LoopInfo& out) const
{
    std::lock_guard<std::mutex> guard(lock);
    const auto it = loops.find(id);
    if (it == loops.end()) return false;
    out = it->second;
    return true;
}

std::uint64_t LoopStore::progress(const std::string& id) const
{
    if (!looksLikeId(id)) return 0;
    std::error_code ec;
    const auto n = fs::file_size(partOf(id), ec);
    return ec ? 0 : static_cast<std::uint64_t>(n);
}

bool LoopStore::write(const std::string& id, std::uint64_t offset, const void* bytes, std::size_t count)
{
    if (!looksLikeId(id)) return false;
    std::error_code ec;
    fs::create_directories(partOf(id).parent_path(), ec);
    if (offset != progress(id)) return false;   // only ever appended to, so a lost chunk cannot leave a hole
    std::ofstream out(partOf(id), std::ios::binary | std::ios::app);
    if (!out) return false;
    out.write(static_cast<const char*>(bytes), static_cast<std::streamsize>(count));
    return out.good();
}

bool LoopStore::finish(const LoopInfo& offered, std::string& why)
{
    why.clear();
    if (!looksLikeId(offered.id)) {
        why = "that is not an id";
        return false;
    }
    std::ifstream in(partOf(offered.id), std::ios::binary);
    if (!in) {
        why = "nothing of it arrived";
        return false;
    }
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    if (bytes.size() != offered.bytes) {
        why = "it is " + std::to_string(bytes.size()) + " bytes, not the " + std::to_string(offered.bytes) + " offered";
        abandon(offered.id);
        return false;
    }
    if (auth::contentId(bytes) != offered.id) {
        why = "the bytes are not the ones that id names";
        abandon(offered.id);
        return false;
    }
    std::error_code ec;
    fs::rename(partOf(offered.id), pathOf(offered.id), ec);
    if (ec) {
        why = ec.message();
        return false;
    }
    LoopInfo stored = offered;
    std::ofstream side(root / offered.id.substr(0, 2) / (offered.id + ".json"), std::ios::binary);
    if (side) side << toJson(stored).dump(2);
    {
        std::lock_guard<std::mutex> guard(lock);
        loops[stored.id] = stored;
    }
    return true;
}

void LoopStore::abandon(const std::string& id)
{
    if (!looksLikeId(id)) return;
    std::error_code ec;
    fs::remove(partOf(id), ec);
}

std::vector<std::uint8_t> LoopStore::read(const std::string& id, std::uint64_t offset, std::size_t count) const
{
    if (!looksLikeId(id)) return {};
    std::ifstream in(pathOf(id), std::ios::binary);
    if (!in) return {};
    in.seekg(static_cast<std::streamoff>(offset));
    if (!in) return {};
    std::vector<std::uint8_t> out(count);
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count));
    out.resize(static_cast<std::size_t>(in.gcount()));
    return out;
}

}  // namespace telepathy
