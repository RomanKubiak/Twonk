#pragma once

#include "Protocol.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

/// @file LoopStore.hpp
/// @brief Where a session's loops are kept: by the hash of their bytes, not by any name.
namespace telepathy {

/// @brief The loops on disk, found by id.
///
/// A loop lives at `<root>/<first two of the id>/<id>.flac`, with its description beside it as
/// `<id>.json`. Because the id is the hash of the file, two peers who record the same bars store
/// one copy, a half-finished upload can be resumed, and a client's cache of a loop it has already
/// fetched is good for ever.
///
/// An upload in progress is written to `<id>.part` and renamed only once its bytes hash to the id
/// they were offered under, so a store never holds a file that is not what it claims to be.
///
/// @note Every method is safe to call from any thread.
class LoopStore {
public:
    /// @brief Opens (and creates) the store under @p root, reading what is already there.
    /// @param root the folder the loops live in.
    explicit LoopStore(std::filesystem::path root);

    /// @brief Whether a whole loop of this id is stored.
    bool has(const std::string& id) const;

    /// @brief What is known about every stored loop, newest first.
    std::vector<LoopInfo> list() const;

    /// @brief What is known about one loop; false when it is not stored.
    bool get(const std::string& id, LoopInfo& out) const;

    /// @brief How much of a part-written loop is already on disk, so an upload resumes there.
    /// @return the bytes held, or 0 when none of it is.
    std::uint64_t progress(const std::string& id) const;

    /// @brief Adds @p bytes to the part-written loop @p id.
    /// @param offset where these bytes belong; anything but the end of what is held is refused.
    /// @return false when the offset does not follow on, or the file cannot be written.
    bool write(const std::string& id, std::uint64_t offset, const void* bytes, std::size_t count);

    /// @brief Finishes an upload: checks the hash, stores the description and makes it visible.
    /// @param info what the uploader said it is; its `id` and `bytes` are checked, not trusted.
    /// @param[out] why why it was refused, when false is returned.
    /// @return false when the bytes do not hash to the id, or the size is not the one offered.
    bool finish(const LoopInfo& info, std::string& why);

    /// @brief Throws away a part-written loop, when an upload is abandoned.
    void abandon(const std::string& id);

    /// @brief Reads up to @p count bytes of a stored loop from @p offset.
    /// @return what was read; empty at the end of the file or when there is no such loop.
    std::vector<std::uint8_t> read(const std::string& id, std::uint64_t offset, std::size_t count) const;

private:
    /// @brief Where a finished loop of this id lives.
    std::filesystem::path pathOf(const std::string& id) const;
    /// @brief Where it lives while it is still arriving.
    std::filesystem::path partOf(const std::string& id) const;
    /// @brief Reads the descriptions of everything under @ref root into @ref loops.
    void scan();

    std::filesystem::path root;
    mutable std::mutex lock;
    std::map<std::string, LoopInfo> loops;   ///< id -> what it is, for the ones that are finished
};

}  // namespace telepathy
