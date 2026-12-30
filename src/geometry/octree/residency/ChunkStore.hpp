#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "src/geometry/octree/residency/ChunkCodecOptions.hpp"
#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkFileHeader.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"
#include "src/geometry/octree/residency/ChunkStoreFaults.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"

// Versioned independent-chunk directory store.
//
// Layout:
//   <root>/manifest.vkchunk
//   <root>/v1/layers/<layerId>/<shard>/l<level>_<gridX>_<gridY>_<gridZ>.chk
//
// Every path component is integer-derived and deterministic; no pointer,
// float filename or wall-clock value enters durable identity. Chunk files are
// written through a unique O_EXCL temp file in the destination directory,
// checked/flushed/fsynced/closed, atomically renamed and (by default) followed
// by a parent-directory fsync. Readers only open final files and validate the
// fixed header, identity, bounds, declared sizes, actual file length and CRC32
// before allocating payload memory.
//
// Durability contract: a successful publishChunk means the file bytes and the
// directory entry were fsynced on the reported filesystem (assuming the
// filesystem honours fsync/rename semantics; Linux POSIX local filesystems).
// A directory-sync failure after rename reports IoDirectorySyncFailed even
// though the complete new final file is visible; the caller must not advance
// its durable revision ledger in that case.
class ChunkStore {
public:
    static constexpr const char* kManifestFileName = "manifest.vkchunk";
    static constexpr const char* kFormatDirectory = "v1";

    ChunkStore(std::string rootPath, ChunkStoreManifest manifest,
               const ChunkStoreFaults* faults = nullptr);
    ChunkStore(const ChunkStore&) = delete;
    ChunkStore& operator=(const ChunkStore&) = delete;

    static ChunkResult create(const std::string& rootPath,
                              const ChunkStoreManifest& manifest,
                              std::unique_ptr<ChunkStore>& out,
                              const ChunkStoreFaults* faults = nullptr);
    static ChunkResult open(const std::string& rootPath,
                            std::unique_ptr<ChunkStore>& out,
                            const ChunkStoreFaults* faults = nullptr);

    const std::string& rootPath() const { return rootPath_; }
    const ChunkStoreManifest& manifest() const { return manifest_; }
    std::string manifestPath() const;

    ChunkError validateKey(const ChunkKey& key) const;
    ChunkResult boundsForKey(const ChunkKey& key, glm::vec3& cubeMin,
                             float& cubeLength) const;

    // Deterministic integer-derived relative/absolute path.
    std::string relativeChunkPath(const ChunkKey& key) const;
    std::string chunkPath(const ChunkKey& key) const;
    ChunkResult ensureChunkDirectory(const ChunkKey& key) const;

    // Cheap existence/header probes used by the residency manager to seed
    // persisted metadata after store reopen without reading payload bytes.
    bool hasChunkFile(const ChunkKey& key) const;
    ChunkResult readChunkHeader(const ChunkKey& key,
                                ChunkFileHeader& outHeader) const;

    // Validates header identity/bounds/key against this store without touching
    // disk. Header-only structural checks are repeated through decode().
    ChunkResult validateHeaderFor(const ChunkKey& key,
                                  const ChunkFileHeader& header) const;

    // Atomic durable publication. The optional revisionGuard runs after the
    // temp file is written/fsynced/closed and before rename; a non-Ok guard
    // result removes the temp file and leaves the previous final untouched.
    ChunkResult publishChunk(
        const ChunkKey& key, const ChunkFileHeader& header,
        std::span<const std::uint8_t> payload,
        const std::function<ChunkResult()>& revisionGuard = {},
        bool syncFile = true, bool syncDirectory = true);

    // Bounded, validated load. Parses and validates the header and file size
    // before allocating stored-payload memory; enforces caps and CRC32.
    ChunkResult readChunk(const ChunkKey& key,
                          const ChunkCodecOptions& options,
                          ChunkFileHeader& outHeader,
                          std::vector<std::uint8_t>& outStoredPayload) const;

private:
    std::string rootPath_;
    ChunkStoreManifest manifest_;
    const ChunkStoreFaults* faults_ = nullptr;
    mutable std::mutex directoryMutex_;
    std::atomic<std::uint64_t> tempCounter_{0};
};
