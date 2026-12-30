#include "src/geometry/octree/residency/ChunkStore.hpp"

#include <bit>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>

#include "src/geometry/octree/residency/ChunkCodec.hpp"
#include "src/geometry/octree/residency/detail/ChunkChecksum.hpp"

namespace {

bool sameFloatBits(float a, float b) {
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

bool sameCube(const glm::vec3& aMin, float aLen, const glm::vec3& bMin,
              float bLen) {
    return sameFloatBits(aMin.x, bMin.x) && sameFloatBits(aMin.y, bMin.y) &&
           sameFloatBits(aMin.z, bMin.z) && sameFloatBits(aLen, bLen);
}

std::string shardFor(const ChunkKey& key) {
    static constexpr char kHex[] = "0123456789abcdef";
    const unsigned hash = static_cast<unsigned>(key.stableHash() & 0xFFu);
    std::string shard;
    shard.push_back(kHex[(hash >> 4u) & 0xFu]);
    shard.push_back(kHex[hash & 0xFu]);
    return shard;
}

std::string fileNameFor(const ChunkKey& key) {
    return "l" + std::to_string(key.chunkLevel) + "_" +
           std::to_string(key.gridX) + "_" + std::to_string(key.gridY) + "_" +
           std::to_string(key.gridZ) + ".chk";
}

bool writeBytes(int fd, const std::uint8_t* data, std::size_t size,
                std::uint64_t& totalWritten, const ChunkStoreFaults* faults) {
    std::size_t offset = 0;
    while (offset < size) {
        std::size_t chunk = size - offset;
        bool injectFailure = false;
        if (faults != nullptr && faults->failWrite && faults->failWriteAfterBytes >= 0) {
            const std::uint64_t limit =
                static_cast<std::uint64_t>(faults->failWriteAfterBytes);
            if (totalWritten >= limit) return false;
            const std::uint64_t allow = limit - totalWritten;
            if (chunk > allow) chunk = static_cast<std::size_t>(allow);
            if (chunk == 0u) return false;
            injectFailure = true;
        }
        const ssize_t n = ::write(fd, data + offset, chunk);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        offset += static_cast<std::size_t>(n);
        totalWritten += static_cast<std::uint64_t>(n);
        if (injectFailure && faults != nullptr &&
            totalWritten >= static_cast<std::uint64_t>(faults->failWriteAfterBytes)) {
            if (offset < size) return false;
        }
    }
    return true;
}

} // namespace

ChunkStore::ChunkStore(std::string rootPath, ChunkStoreManifest manifest,
                       const ChunkStoreFaults* faults)
    : rootPath_(std::move(rootPath)),
      manifest_(std::move(manifest)),
      faults_(faults) {}

ChunkResult ChunkStore::create(const std::string& rootPath,
                               const ChunkStoreManifest& manifest,
                               std::unique_ptr<ChunkStore>& out,
                               const ChunkStoreFaults* faults) {
    ChunkError validation = manifest.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    try {
        const std::filesystem::path root(rootPath);
        const std::filesystem::path layers =
            root / kFormatDirectory / "layers";
        std::error_code ec;
        std::filesystem::create_directories(layers, ec);
        if (ec)
            return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                     "cannot create store directories: " +
                                         ec.message());
    } catch (const std::exception& exception) {
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 exception.what());
    }
    const std::string manifestPath =
        rootPath + "/" + std::string(kManifestFileName);
    ChunkResult manifestResult =
        ChunkStoreManifest::saveAtomic(manifestPath, manifest, faults);
    if (!manifestResult.success) return manifestResult;
    out = std::make_unique<ChunkStore>(rootPath, manifest, faults);
    return ChunkResult::ok();
}

ChunkResult ChunkStore::open(const std::string& rootPath,
                             std::unique_ptr<ChunkStore>& out,
                             const ChunkStoreFaults* faults) {
    ChunkStoreManifest manifest;
    const std::string manifestPath =
        rootPath + "/" + std::string(kManifestFileName);
    ChunkResult loaded = ChunkStoreManifest::load(manifestPath, manifest);
    if (!loaded.success) return loaded;
    out = std::make_unique<ChunkStore>(rootPath, manifest, faults);
    return ChunkResult::ok();
}

std::string ChunkStore::manifestPath() const {
    return rootPath_ + "/" + std::string(kManifestFileName);
}

ChunkError ChunkStore::validateKey(const ChunkKey& key) const {
    return manifest_.validateKey(key);
}

ChunkResult ChunkStore::boundsForKey(const ChunkKey& key, glm::vec3& cubeMin,
                                     float& cubeLength) const {
    return manifest_.boundsForKey(key, cubeMin, cubeLength);
}

std::string ChunkStore::relativeChunkPath(const ChunkKey& key) const {
    std::string path = std::string(kFormatDirectory) + "/layers/" +
                       std::to_string(key.layerId) + "/" + shardFor(key) + "/" +
                       fileNameFor(key);
    return path;
}

std::string ChunkStore::chunkPath(const ChunkKey& key) const {
    return rootPath_ + "/" + relativeChunkPath(key);
}

ChunkResult ChunkStore::ensureChunkDirectory(const ChunkKey& key) const {
    const std::string path = chunkPath(key);
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    std::lock_guard<std::mutex> lock(directoryMutex_);
    std::error_code ec;
    std::filesystem::create_directories(parent, ec);
    if (ec)
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "cannot create chunk directory: " + ec.message(),
                                 key);
    return ChunkResult::ok();
}

bool ChunkStore::hasChunkFile(const ChunkKey& key) const {
    if (!validateKey(key).ok()) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(chunkPath(key), ec) && !ec;
}

ChunkResult ChunkStore::readChunkHeader(const ChunkKey& key,
                                        ChunkFileHeader& outHeader) const {
    ChunkError keyError = validateKey(key);
    if (!keyError.ok()) return ChunkResult::fail(keyError);
    const std::string path = chunkPath(key);
    int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "cannot open chunk file header", key);
    }
    std::uint8_t bytes[ChunkFileHeader::kFixedHeaderBytes] = {};
    std::size_t readBytes = 0;
    while (readBytes < sizeof(bytes)) {
        const ssize_t n =
            ::read(fd, bytes + readBytes, sizeof(bytes) - readBytes);
        if (n < 0) {
            if (errno == EINTR) continue;
            ::close(fd);
            return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                     "cannot read chunk file header", key);
        }
        if (n == 0) break;
        readBytes += static_cast<std::size_t>(n);
    }
    ::close(fd);
    if (readBytes < sizeof(bytes)) {
        return ChunkResult::fail(ChunkErrorCode::HeaderTruncated,
                                 "chunk file header is truncated", key);
    }
    ChunkFileHeader header;
    ChunkResult decoded =
        ChunkFileHeader::decode(bytes, sizeof(bytes), header);
    if (!decoded.success) return decoded;
    ChunkResult validated = validateHeaderFor(key, header);
    if (!validated.success) return validated;
    outHeader = header;
    return ChunkResult::ok();
}

ChunkResult ChunkStore::validateHeaderFor(const ChunkKey& key,
                                          const ChunkFileHeader& header) const {
    ChunkError keyError = validateKey(key);
    if (!keyError.ok()) return ChunkResult::fail(keyError);
    glm::vec3 expectedMin{0.0f};
    float expectedLength = 0.0f;
    ChunkResult bounds = boundsForKey(key, expectedMin, expectedLength);
    if (!bounds.success) return bounds;
    const ChunkFileHeader::Spec& spec = header.spec();
    if (spec.layerId != key.layerId)
        return ChunkResult::fail(ChunkErrorCode::LayerMismatch,
                                 "chunk header layer id differs from key", key,
                                 spec.chunkRevision);
    if (spec.chunkLevel != key.chunkLevel || spec.gridX != key.gridX ||
        spec.gridY != key.gridY || spec.gridZ != key.gridZ)
        return ChunkResult::fail(ChunkErrorCode::KeyMismatch,
                                 "chunk header coordinates differ from key", key,
                                 spec.chunkRevision);
    if (spec.worldIdHash != key.worldIdHash ||
        spec.worldIdHash != manifest_.worldIdHash())
        return ChunkResult::fail(ChunkErrorCode::IdentityMismatch,
                                 "chunk header world identity mismatch", key,
                                 spec.chunkRevision);
    if (!sameCube(spec.cubeMin, spec.cubeLength, expectedMin, expectedLength))
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "chunk header cube bounds differ from manifest lattice",
                                 key, spec.chunkRevision);
    // Re-run structural header validation on an encoded copy so callers cannot
    // publish a default-constructed/unvalidated header object.
    const std::vector<std::uint8_t> encoded = header.encode();
    ChunkFileHeader checked;
    ChunkResult decoded =
        ChunkFileHeader::decode(encoded.data(), encoded.size(), checked);
    if (!decoded.success) {
        decoded.error.key = key;
        decoded.error.revision = spec.chunkRevision;
        return decoded;
    }
    return ChunkResult::ok();
}

ChunkResult ChunkStore::publishChunk(
    const ChunkKey& key, const ChunkFileHeader& header,
    std::span<const std::uint8_t> payload,
    const std::function<ChunkResult()>& revisionGuard, bool syncFile,
    bool syncDirectory) {
    ChunkResult headerCheck = validateHeaderFor(key, header);
    if (!headerCheck.success) return headerCheck;
    const ChunkFileHeader::Spec& spec = header.spec();
    if (spec.storedBytes != static_cast<std::uint64_t>(payload.size()))
        return ChunkResult::fail(ChunkErrorCode::SizeMismatch,
                                 "payload size differs from header storedBytes",
                                 key, spec.chunkRevision);
    const std::uint32_t payloadCrc =
        ChunkChecksum::crc32(payload.data(), payload.size());
    if (payloadCrc != spec.payloadCrc32)
        return ChunkResult::fail(ChunkErrorCode::PayloadChecksumMismatch,
                                 "payload CRC32 differs from header", key,
                                 spec.chunkRevision);
    std::uint64_t totalBytes = 0;
    if (!header.totalBytes(totalBytes))
        return ChunkResult::fail(ChunkErrorCode::SizeOverflow,
                                 "chunk file size overflows", key,
                                 spec.chunkRevision);

    ChunkResult dirResult = ensureChunkDirectory(key);
    if (!dirResult.success) {
        dirResult.error.revision = spec.chunkRevision;
        return dirResult;
    }
    const std::string finalPath = chunkPath(key);
    const std::string parentPath =
        std::filesystem::path(finalPath).parent_path().string();
    std::vector<std::uint8_t> headerBytes = header.encode();
    if (headerBytes.size() != ChunkFileHeader::kFixedHeaderBytes)
        return ChunkResult::fail(ChunkErrorCode::InternalError,
                                 "encoded header size mismatch", key,
                                 spec.chunkRevision);

    if (faults_ != nullptr && faults_->failTempCreate)
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "injected temp file create failure", key,
                                 spec.chunkRevision);
    std::string tempPath;
    int fd = -1;
    for (int attempt = 0; attempt < 32; ++attempt) {
        const std::uint64_t id = tempCounter_.fetch_add(1,
                                                        std::memory_order_relaxed);
        tempPath = finalPath + ".tmp." + std::to_string(::getpid()) + "." +
                   std::to_string(id);
        fd = ::open(tempPath.c_str(),
                    O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
        if (fd >= 0) break;
        if (errno != EEXIST) break;
    }
    if (fd < 0)
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "cannot create unique chunk temp file", key,
                                 spec.chunkRevision);
    const auto cleanupTemp = [&]() {
        if (!tempPath.empty()) ::unlink(tempPath.c_str());
    };

    std::uint64_t written = 0;
    bool writeOk = writeBytes(fd, headerBytes.data(), headerBytes.size(),
                              written, faults_);
    if (writeOk && !payload.empty()) {
        writeOk = writeBytes(fd, payload.data(), payload.size(), written, faults_);
    }
    if (faults_ != nullptr && faults_->failWrite && faults_->failWriteAfterBytes < 0)
        writeOk = false;
    if (!writeOk || written != totalBytes) {
        ::close(fd);
        cleanupTemp();
        return ChunkResult::fail(ChunkErrorCode::IoWriteFailed,
                                 "failed writing chunk temp file", key,
                                 spec.chunkRevision);
    }
    if (syncFile) {
        if (faults_ != nullptr && faults_->failFileFsync) {
            ::close(fd);
            cleanupTemp();
            return ChunkResult::fail(ChunkErrorCode::IoFsyncFailed,
                                     "injected chunk file fsync failure", key,
                                     spec.chunkRevision);
        }
        if (::fsync(fd) != 0) {
            ::close(fd);
            cleanupTemp();
            return ChunkResult::fail(ChunkErrorCode::IoFsyncFailed,
                                     "chunk temp file fsync failed", key,
                                     spec.chunkRevision);
        }
    }
    const int closeResult = ::close(fd);
    if ((faults_ != nullptr && faults_->failClose) || closeResult != 0) {
        cleanupTemp();
        return ChunkResult::fail(ChunkErrorCode::IoCloseFailed,
                                 "chunk temp file close failed", key,
                                 spec.chunkRevision);
    }
    if (revisionGuard) {
        ChunkResult guard = revisionGuard();
        if (!guard.success) {
            cleanupTemp();
            guard.error.key = key;
            guard.error.revision = spec.chunkRevision;
            return guard;
        }
    }
    if (faults_ != nullptr && faults_->failRename) {
        cleanupTemp();
        return ChunkResult::fail(ChunkErrorCode::IoRenameFailed,
                                 "injected chunk rename failure", key,
                                 spec.chunkRevision);
    }
    if (::rename(tempPath.c_str(), finalPath.c_str()) != 0) {
        cleanupTemp();
        return ChunkResult::fail(ChunkErrorCode::IoRenameFailed,
                                 "atomic chunk rename failed", key,
                                 spec.chunkRevision);
    }
    if (syncDirectory) {
        if (faults_ != nullptr && faults_->failDirectoryFsync)
            return ChunkResult::fail(ChunkErrorCode::IoDirectorySyncFailed,
                                     "injected chunk directory sync failure",
                                     key, spec.chunkRevision);
        const int dirFd =
            ::open(parentPath.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dirFd < 0)
            return ChunkResult::fail(ChunkErrorCode::IoDirectorySyncFailed,
                                     "cannot open chunk directory for fsync", key,
                                     spec.chunkRevision);
        const int syncResult = ::fsync(dirFd);
        ::close(dirFd);
        if (syncResult != 0)
            return ChunkResult::fail(ChunkErrorCode::IoDirectorySyncFailed,
                                     "chunk parent directory fsync failed", key,
                                     spec.chunkRevision);
    }
    return ChunkResult::ok();
}

ChunkResult ChunkStore::readChunk(const ChunkKey& key,
                                  const ChunkCodecOptions& options,
                                  ChunkFileHeader& outHeader,
                                  std::vector<std::uint8_t>& outStoredPayload) const {
    ChunkError keyError = validateKey(key);
    if (!keyError.ok()) return ChunkResult::fail(keyError);
    const std::string path = chunkPath(key);
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        if (errno == ENOENT)
            return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                     "chunk file does not exist", key);
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "cannot open chunk file", key);
    }
    struct FdGuard {
        int fd;
        ~FdGuard() { if (fd >= 0) ::close(fd); }
    } guard{fd};
    struct stat info {};
    if (::fstat(fd, &info) != 0)
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "cannot stat chunk file", key);
    if (info.st_size < 0 ||
        static_cast<std::uint64_t>(info.st_size) <
            ChunkFileHeader::kFixedHeaderBytes)
        return ChunkResult::fail(ChunkErrorCode::HeaderTruncated,
                                 "chunk file is shorter than fixed header", key);
    const std::uint64_t fileSize = static_cast<std::uint64_t>(info.st_size);
    std::vector<std::uint8_t> headerBytes(ChunkFileHeader::kFixedHeaderBytes);
    std::size_t headerRead = 0;
    while (headerRead < headerBytes.size()) {
        const ssize_t n = ::read(fd, headerBytes.data() + headerRead,
                                 headerBytes.size() - headerRead);
        if (n < 0) {
            if (errno == EINTR) continue;
            return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                     "failed reading chunk header", key);
        }
        if (n == 0)
            return ChunkResult::fail(ChunkErrorCode::HeaderTruncated,
                                     "chunk header truncated during read", key);
        headerRead += static_cast<std::size_t>(n);
    }
    ChunkFileHeader header;
    ChunkResult decoded =
        ChunkFileHeader::decode(headerBytes.data(), headerBytes.size(), header);
    if (!decoded.success) {
        decoded.error.key = key;
        return decoded;
    }
    const ChunkFileHeader::Spec& spec = header.spec();
    ChunkResult identity = validateHeaderFor(key, header);
    if (!identity.success) return identity;
    if (spec.storedBytes > options.maxStoredBytes)
        return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                 "declared stored payload exceeds maxStoredBytes",
                                 key, spec.chunkRevision);
    if (spec.uncompressedBytes > options.maxUncompressedBytes)
        return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                 "declared payload exceeds maxUncompressedBytes",
                                 key, spec.chunkRevision);
    if (spec.nodeCount > options.maxNodeCount)
        return ChunkResult::fail(ChunkErrorCode::NodeCountLimitExceeded,
                                 "declared node count exceeds maxNodeCount", key,
                                 spec.chunkRevision);
    std::uint64_t expectedTotal = 0;
    if (!header.totalBytes(expectedTotal))
        return ChunkResult::fail(ChunkErrorCode::SizeOverflow,
                                 "chunk file size overflows", key,
                                 spec.chunkRevision);
    if (fileSize < expectedTotal)
        return ChunkResult::fail(ChunkErrorCode::PayloadTruncated,
                                 "chunk file is shorter than declared payload",
                                 key, spec.chunkRevision);
    if (fileSize > expectedTotal)
        return ChunkResult::fail(ChunkErrorCode::PayloadCorrupt,
                                 "chunk file has trailing bytes after payload",
                                 key, spec.chunkRevision);
    if (spec.storedBytes >
        static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()))
        return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                 "stored payload exceeds addressable size", key,
                                 spec.chunkRevision);
    std::vector<std::uint8_t> payload(static_cast<std::size_t>(spec.storedBytes));
    std::size_t payloadRead = 0;
    while (payloadRead < payload.size()) {
        const ssize_t n = ::read(fd, payload.data() + payloadRead,
                                 payload.size() - payloadRead);
        if (n < 0) {
            if (errno == EINTR) continue;
            return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                     "failed reading chunk payload", key,
                                     spec.chunkRevision);
        }
        if (n == 0)
            return ChunkResult::fail(ChunkErrorCode::PayloadTruncated,
                                     "chunk payload truncated during read", key,
                                     spec.chunkRevision);
        payloadRead += static_cast<std::size_t>(n);
    }
    if (ChunkChecksum::crc32(payload.data(), payload.size()) !=
        spec.payloadCrc32)
        return ChunkResult::fail(ChunkErrorCode::PayloadChecksumMismatch,
                                 "stored payload CRC32 mismatch", key,
                                 spec.chunkRevision);
    outHeader = header;
    outStoredPayload = std::move(payload);
    return ChunkResult::ok();
}
