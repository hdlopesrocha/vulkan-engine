#include "src/geometry/octree/residency/ChunkPagerConfig.hpp"

#include <limits>
#include <string>

namespace {

std::uint64_t saturatingAdd(std::uint64_t a, std::uint64_t b) {
    if (a > std::numeric_limits<std::uint64_t>::max() - b)
        return std::numeric_limits<std::uint64_t>::max();
    return a + b;
}

constexpr std::uint64_t kFixedJobOverheadBytes = 64ull * 1024ull;

} // namespace

std::uint64_t ChunkPagerConfig::saveJobReservationBytes() const {
    std::uint64_t bytes = kFixedJobOverheadBytes;
    bytes = saturatingAdd(bytes, codec.maxSnapshotBytes);
    bytes = saturatingAdd(bytes, codec.maxUncompressedBytes);
    bytes = saturatingAdd(bytes, codec.maxStoredBytes);
    bytes = saturatingAdd(bytes,
                          static_cast<std::uint64_t>(codec.gzipBufferBytes) * 2ull);
    return bytes;
}

std::uint64_t ChunkPagerConfig::loadJobReservationBytes() const {
    std::uint64_t bytes = kFixedJobOverheadBytes;
    bytes = saturatingAdd(bytes, codec.maxStoredBytes);
    bytes = saturatingAdd(bytes, codec.maxUncompressedBytes);
    bytes = saturatingAdd(bytes, codec.maxSnapshotBytes);
    bytes = saturatingAdd(bytes,
                          static_cast<std::uint64_t>(codec.gzipBufferBytes) * 2ull);
    return bytes;
}

ChunkError ChunkPagerConfig::validate() const {
    const auto fail = [](const char* message) {
        return ChunkError::failure(ChunkErrorCode::InvalidArgument, message);
    };
    if (saveWorkers == 0u || saveWorkers > 64u)
        return fail("saveWorkers must be in 1..64");
    if (loadWorkers == 0u || loadWorkers > 64u)
        return fail("loadWorkers must be in 1..64");
    if (maxQueuedSaveRequests == 0u || maxQueuedSaveRequests > 4096u)
        return fail("maxQueuedSaveRequests must be in 1..4096");
    if (maxQueuedLoadRequests == 0u || maxQueuedLoadRequests > 4096u)
        return fail("maxQueuedLoadRequests must be in 1..4096");
    if (maxCompletedSaveNotices == 0u || maxCompletedSaveNotices > 4096u)
        return fail("maxCompletedSaveNotices must be in 1..4096");
    if (maxCompletedLoadNotices == 0u || maxCompletedLoadNotices > 4096u)
        return fail("maxCompletedLoadNotices must be in 1..4096");
    if (maxOpenFiles == 0u || maxOpenFiles > 4096u)
        return fail("maxOpenFiles must be in 1..4096");
    ChunkError codecError = codec.validate();
    if (!codecError.ok()) return codecError;
    if (maxSaveScratchBytes < saveJobReservationBytes())
        return ChunkError::failure(
            ChunkErrorCode::InvalidArgument,
            "maxSaveScratchBytes is smaller than one save job reservation");
    if (maxLoadScratchBytes < loadJobReservationBytes())
        return ChunkError::failure(
            ChunkErrorCode::InvalidArgument,
            "maxLoadScratchBytes is smaller than one load job reservation");
    return ChunkError::success();
}
