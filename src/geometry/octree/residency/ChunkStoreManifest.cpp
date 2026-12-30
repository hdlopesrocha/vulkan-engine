#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"

#include <bit>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <fcntl.h>
#include <filesystem>
#include <limits>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/detail/ChunkByteIo.hpp"
#include "src/geometry/octree/residency/detail/ChunkChecksum.hpp"

namespace {

constexpr std::size_t kMaxWorldIdBytes = 1024u;
constexpr std::size_t kMaxLayerNameBytes = 256u;
constexpr std::uint32_t kMaxLayers = 4096u;

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool writeAll(int fd, const std::uint8_t* data, std::size_t size,
              bool injectWriteFailure, std::int64_t failAfter) {
    std::size_t written = 0;
    while (written < size) {
        if (injectWriteFailure) {
            if (failAfter >= 0 &&
                written >= static_cast<std::size_t>(failAfter))
                return false;
        }
        std::size_t chunk = size - written;
        if (injectWriteFailure && failAfter >= 0) {
            const std::size_t limit = static_cast<std::size_t>(failAfter);
            if (written >= limit) return false;
            if (chunk > limit - written) chunk = limit - written;
        }
        const ssize_t n = ::write(fd, data + written, chunk);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        written += static_cast<std::size_t>(n);
    }
    return true;
}

} // namespace

ChunkStoreManifest::ChunkStoreManifest() = default;

ChunkStoreManifest::ChunkStoreManifest(const Spec& spec) : spec_(spec) {}

std::uint64_t ChunkStoreManifest::hashWorldId(const std::string& worldId) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char byte : worldId) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}

ChunkStoreManifest ChunkStoreManifest::create(const Spec& spec,
                                              std::string* error) {
    ChunkStoreManifest manifest(spec);
    ChunkError validation = manifest.validate();
    if (!validation.ok()) {
        if (error != nullptr) *error = validation.message;
        return ChunkStoreManifest();
    }
    return manifest;
}

bool ChunkStoreManifest::hasLayer(std::uint32_t layerId) const {
    for (const Layer& layer : spec_.layers)
        if (layer.id == layerId) return true;
    return false;
}

ChunkError ChunkStoreManifest::validate() const {
    const auto fail = [](ChunkErrorCode code, const char* message) {
        return ChunkError::failure(code, message);
    };
    if (spec_.schemaVersion != kSchemaVersion)
        return fail(ChunkErrorCode::ManifestVersionUnsupported,
                    "unsupported manifest schema version");
    if (spec_.implementationVersion == 0u ||
        spec_.implementationVersion > kImplementationVersion)
        return fail(ChunkErrorCode::ManifestVersionUnsupported,
                    "unsupported manifest implementation version");
    if (spec_.storeKind != StoreKind::SceneWorldLayers)
        return fail(ChunkErrorCode::ManifestInvalid, "unknown store kind");
    if (spec_.worldId.empty() || spec_.worldId.size() > kMaxWorldIdBytes)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "manifest world id is empty or too long");
    if (!finiteVec3(spec_.latticeOrigin))
        return fail(ChunkErrorCode::ManifestInvalid,
                    "manifest lattice origin is not finite");
    if (!std::isfinite(spec_.chunkSize) || spec_.chunkSize <= 0.0f)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "manifest chunk cell size is not finite/positive");
    if (spec_.hierarchyPolicy != HierarchyPolicy::FixedChunkCell &&
        spec_.hierarchyPolicy != HierarchyPolicy::DyadicSubdivision)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "unknown manifest hierarchy policy");
    if (!finiteVec3(spec_.rootMin) || !std::isfinite(spec_.rootLength) ||
        spec_.rootLength <= 0.0f)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "manifest root cube is invalid");
    if (spec_.defaultPayloadKind != ChunkPayloadKind::OctreeGzip &&
        spec_.defaultPayloadKind != ChunkPayloadKind::SdfCmp01Native)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "unknown default manifest payload kind");
    if (spec_.defaultGzipLevel < 1u || spec_.defaultGzipLevel > 9u)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "default gzip level must be in 1..9");
    if (spec_.defaultPayloadKind == ChunkPayloadKind::OctreeGzip &&
        spec_.defaultCodec != ChunkCodecId::Gzip)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "OCTREE_GZIP default requires gzip codec");
    if (spec_.defaultPayloadKind == ChunkPayloadKind::SdfCmp01Native &&
        spec_.defaultCodec != ChunkCodecId::None)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "SDFCMP01_NATIVE default requires codec none");
    if (spec_.layers.empty() || spec_.layers.size() > kMaxLayers)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "manifest layer table is empty or too large");
    for (std::size_t i = 0; i < spec_.layers.size(); ++i) {
        const Layer& layer = spec_.layers[i];
        if (layer.name.empty() || layer.name.size() > kMaxLayerNameBytes)
            return fail(ChunkErrorCode::ManifestInvalid,
                        "manifest layer name is empty or too long");
        for (std::size_t j = i + 1; j < spec_.layers.size(); ++j) {
            if (spec_.layers[j].id == layer.id)
                return fail(ChunkErrorCode::ManifestInvalid,
                            "duplicate manifest layer id");
        }
    }
    return ChunkError::success();
}

std::vector<std::uint8_t> ChunkStoreManifest::encode() const {
    std::vector<std::uint8_t> bytes;
    ChunkByteIo::putBytes(bytes, kMagic, kMagicBytes);
    ChunkByteIo::putU32(bytes, spec_.schemaVersion);
    ChunkByteIo::putU32(bytes, spec_.implementationVersion);
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec_.storeKind));
    ChunkByteIo::putU64(bytes, spec_.worldIdHash);
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec_.worldId.size()));
    ChunkByteIo::putBytes(bytes, spec_.worldId.data(), spec_.worldId.size());
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.latticeOrigin.x)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.latticeOrigin.y)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.latticeOrigin.z)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.chunkSize)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec_.hierarchyPolicy));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.rootMin.x)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.rootMin.y)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.rootMin.z)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(std::bit_cast<std::uint32_t>(spec_.rootLength)));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec_.defaultPayloadKind));
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec_.defaultCodec));
    ChunkByteIo::putU32(bytes, spec_.defaultGzipLevel);
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec_.layers.size()));
    for (const Layer& layer : spec_.layers) {
        ChunkByteIo::putU32(bytes, layer.id);
        ChunkByteIo::putU32(bytes, layer.role);
        ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(layer.name.size()));
        ChunkByteIo::putBytes(bytes, layer.name.data(), layer.name.size());
    }
    ChunkByteIo::putU32(bytes, 0u); // reserved
    const std::uint32_t crc = ChunkChecksum::crc32(bytes.data(), bytes.size());
    ChunkByteIo::putU32(bytes, crc);
    return bytes;
}

ChunkResult ChunkStoreManifest::decode(const std::uint8_t* data, std::size_t size,
                                       ChunkStoreManifest& out) {
    const auto fail = [](ChunkErrorCode code, const char* message) {
        return ChunkResult::fail(code, message);
    };
    if (data == nullptr)
        return fail(ChunkErrorCode::ManifestInvalid, "null manifest data");
    if (size < 16u)
        return fail(ChunkErrorCode::PayloadTruncated, "truncated manifest");
    if (size > kMaxEncodedBytes)
        return fail(ChunkErrorCode::SizeLimitExceeded, "manifest exceeds size cap");
    if (std::memcmp(data, kMagic, kMagicBytes) != 0)
        return fail(ChunkErrorCode::ManifestInvalid, "invalid manifest magic");
    const std::uint32_t storedCrc = ChunkByteIo::decodeU32(data + size - 4u);
    if (ChunkChecksum::crc32(data, size - 4u) != storedCrc)
        return fail(ChunkErrorCode::HeaderChecksumMismatch,
                    "manifest CRC32 mismatch");
    std::size_t offset = kMagicBytes;
    Spec spec;
    std::uint32_t storeKind = 0, worldLen = 0;
    std::uint32_t latticeX = 0, latticeY = 0, latticeZ = 0, chunkSizeBits = 0;
    std::uint32_t hierarchy = 0, rootX = 0, rootY = 0, rootZ = 0, rootLenBits = 0;
    std::uint32_t payloadKind = 0, codec = 0;
    ChunkByteIo::getU32(data, size, offset, spec.schemaVersion);
    ChunkByteIo::getU32(data, size, offset, spec.implementationVersion);
    ChunkByteIo::getU32(data, size, offset, storeKind);
    ChunkByteIo::getU64(data, size, offset, spec.worldIdHash);
    ChunkByteIo::getU32(data, size, offset, worldLen);
    if (worldLen == 0u || worldLen > kMaxWorldIdBytes ||
        offset + worldLen > size)
        return fail(ChunkErrorCode::ManifestInvalid, "invalid manifest world id");
    spec.worldId.assign(reinterpret_cast<const char*>(data + offset), worldLen);
    offset += worldLen;
    if (!ChunkByteIo::getU32(data, size, offset, latticeX) ||
        !ChunkByteIo::getU32(data, size, offset, latticeY) ||
        !ChunkByteIo::getU32(data, size, offset, latticeZ) ||
        !ChunkByteIo::getU32(data, size, offset, chunkSizeBits) ||
        !ChunkByteIo::getU32(data, size, offset, hierarchy) ||
        !ChunkByteIo::getU32(data, size, offset, rootX) ||
        !ChunkByteIo::getU32(data, size, offset, rootY) ||
        !ChunkByteIo::getU32(data, size, offset, rootZ) ||
        !ChunkByteIo::getU32(data, size, offset, rootLenBits) ||
        !ChunkByteIo::getU32(data, size, offset, payloadKind) ||
        !ChunkByteIo::getU32(data, size, offset, codec) ||
        !ChunkByteIo::getU32(data, size, offset, spec.defaultGzipLevel))
        return fail(ChunkErrorCode::PayloadTruncated, "truncated manifest fields");
    spec.storeKind = static_cast<StoreKind>(storeKind);
    spec.latticeOrigin.x = std::bit_cast<float>(latticeX);
    spec.latticeOrigin.y = std::bit_cast<float>(latticeY);
    spec.latticeOrigin.z = std::bit_cast<float>(latticeZ);
    spec.chunkSize = std::bit_cast<float>(chunkSizeBits);
    spec.hierarchyPolicy = static_cast<HierarchyPolicy>(hierarchy);
    spec.rootMin.x = std::bit_cast<float>(rootX);
    spec.rootMin.y = std::bit_cast<float>(rootY);
    spec.rootMin.z = std::bit_cast<float>(rootZ);
    spec.rootLength = std::bit_cast<float>(rootLenBits);
    spec.defaultPayloadKind = static_cast<ChunkPayloadKind>(payloadKind);
    spec.defaultCodec = static_cast<ChunkCodecId>(codec);
    std::uint32_t layerCount = 0;
    if (!ChunkByteIo::getU32(data, size, offset, layerCount) ||
        layerCount == 0u || layerCount > kMaxLayers)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "invalid manifest layer count");
    spec.layers.reserve(layerCount);
    for (std::uint32_t i = 0; i < layerCount; ++i) {
        Layer layer;
        std::uint32_t nameLen = 0;
        if (!ChunkByteIo::getU32(data, size, offset, layer.id) ||
            !ChunkByteIo::getU32(data, size, offset, layer.role) ||
            !ChunkByteIo::getU32(data, size, offset, nameLen))
            return fail(ChunkErrorCode::PayloadTruncated,
                        "truncated manifest layer");
        if (nameLen == 0u || nameLen > kMaxLayerNameBytes ||
            offset + nameLen > size)
            return fail(ChunkErrorCode::ManifestInvalid,
                        "invalid manifest layer name length");
        layer.name.assign(reinterpret_cast<const char*>(data + offset), nameLen);
        offset += nameLen;
        spec.layers.push_back(std::move(layer));
    }
    std::uint32_t reserved = 0;
    if (!ChunkByteIo::getU32(data, size, offset, reserved))
        return fail(ChunkErrorCode::PayloadTruncated, "truncated manifest tail");
    if (reserved != 0u)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "manifest reserved field must be zero");
    if (offset + 4u != size)
        return fail(ChunkErrorCode::ManifestInvalid,
                    "manifest contains trailing bytes");
    ChunkStoreManifest manifest(spec);
    ChunkError validation = manifest.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    out = manifest;
    return ChunkResult::ok();
}

ChunkResult ChunkStoreManifest::saveAtomic(const std::string& path,
                                           const ChunkStoreManifest& manifest,
                                           const ChunkStoreFaults* faults) {
    ChunkError validation = manifest.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    const std::vector<std::uint8_t> bytes = manifest.encode();
    try {
        const std::filesystem::path target(path);
        if (target.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(target.parent_path(), ec);
            if (ec)
                return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                         "cannot create manifest directory: " +
                                             ec.message());
        }
    } catch (const std::exception& exception) {
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed, exception.what());
    }
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const std::string temp = path + ".tmp." + std::to_string(::getpid()) +
                             "." + std::to_string(stamp) + "." +
                             std::to_string(static_cast<unsigned long long>(
                                 ChunkChecksum::crc32(bytes.data(), bytes.size())));
    if (faults != nullptr && faults->failTempCreate)
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "injected manifest temp create failure");
    const int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
                          0666);
    if (fd < 0)
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "cannot create manifest temp file");
    bool ok = true;
    if (faults != nullptr && faults->failManifestWrite) ok = false;
    if (ok && !writeAll(fd, bytes.data(), bytes.size(), false, -1)) ok = false;
    if (ok && faults != nullptr && faults->failFileFsync) ok = false;
    if (ok && ::fsync(fd) != 0) ok = false;
    const int closeResult = ::close(fd);
    if (ok && faults != nullptr && faults->failClose) ok = false;
    if (ok && closeResult != 0) ok = false;
    if (ok && faults != nullptr && faults->failRename) ok = false;
    if (ok && ::rename(temp.c_str(), path.c_str()) != 0) ok = false;
    if (!ok) {
        ::unlink(temp.c_str());
        return ChunkResult::fail(ChunkErrorCode::IoWriteFailed,
                                 "manifest atomic publication failed");
    }
    if (faults != nullptr && faults->failDirectoryFsync) {
        return ChunkResult::fail(ChunkErrorCode::IoDirectorySyncFailed,
                                 "injected manifest directory sync failure");
    }
    try {
        const std::filesystem::path parent =
            std::filesystem::path(path).parent_path();
        const std::string dir = parent.empty() ? std::string(".") : parent.string();
        const int dirFd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dirFd < 0)
            return ChunkResult::fail(ChunkErrorCode::IoDirectorySyncFailed,
                                     "cannot open manifest parent directory");
        const int syncResult = ::fsync(dirFd);
        ::close(dirFd);
        if (syncResult != 0)
            return ChunkResult::fail(ChunkErrorCode::IoDirectorySyncFailed,
                                     "manifest parent directory fsync failed");
    } catch (const std::exception& exception) {
        return ChunkResult::fail(ChunkErrorCode::IoDirectorySyncFailed,
                                 exception.what());
    }
    return ChunkResult::ok();
}

ChunkResult ChunkStoreManifest::load(const std::string& path,
                                     ChunkStoreManifest& out) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                 "cannot open manifest file");
    struct FdGuard {
        int fd;
        ~FdGuard() { if (fd >= 0) ::close(fd); }
    } guard{fd};
    struct stat info {};
    if (::fstat(fd, &info) != 0)
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                 "cannot stat manifest file");
    if (info.st_size < 0 ||
        static_cast<std::uint64_t>(info.st_size) > kMaxEncodedBytes)
        return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                 "manifest file size exceeds cap");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(info.st_size));
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const ssize_t n = ::read(fd, bytes.data() + offset,
                                 bytes.size() - offset);
        if (n < 0) {
            if (errno == EINTR) continue;
            return ChunkResult::fail(ChunkErrorCode::IoOpenFailed,
                                     "failed reading manifest file");
        }
        if (n == 0)
            return ChunkResult::fail(ChunkErrorCode::PayloadTruncated,
                                     "manifest file truncated during read");
        offset += static_cast<std::size_t>(n);
    }
    return decode(bytes.data(), bytes.size(), out);
}

ChunkError ChunkStoreManifest::validateKey(const ChunkKey& key) const {
    ChunkError manifestError = validate();
    if (!manifestError.ok()) return manifestError;
    if (key.worldIdHash != spec_.worldIdHash)
        return ChunkError::failure(ChunkErrorCode::WorldMismatch,
                                   "chunk key world identity differs from manifest",
                                   key);
    if (!hasLayer(key.layerId))
        return ChunkError::failure(ChunkErrorCode::LayerMismatch,
                                   "chunk key layer id is absent from manifest",
                                   key);
    if (spec_.hierarchyPolicy == HierarchyPolicy::FixedChunkCell) {
        if (key.chunkLevel != 0u)
            return ChunkError::failure(
                ChunkErrorCode::KeyMismatch,
                "fixed manifest lattice requires chunkLevel 0", key);
    } else if (key.chunkLevel > kMaxChunkLevel) {
        return ChunkError::failure(ChunkErrorCode::KeyMismatch,
                                   "chunkLevel exceeds manifest policy limit",
                                   key);
    }
    glm::vec3 ignoredMin{0.0f};
    float ignoredLength = 0.0f;
    ChunkResult bounds = boundsForKey(key, ignoredMin, ignoredLength);
    if (!bounds.success) return bounds.error;
    return ChunkError::success();
}

ChunkResult ChunkStoreManifest::boundsForKey(const ChunkKey& key,
                                             glm::vec3& cubeMin,
                                             float& cubeLength) const {
    float edge = spec_.chunkSize;
    if (spec_.hierarchyPolicy == HierarchyPolicy::DyadicSubdivision) {
        if (key.chunkLevel > kMaxChunkLevel)
            return ChunkResult::fail(ChunkErrorCode::KeyMismatch,
                                     "chunkLevel exceeds manifest policy limit",
                                     key);
        for (std::uint32_t i = 0; i < key.chunkLevel; ++i) edge *= 0.5f;
    } else if (key.chunkLevel != 0u) {
        return ChunkResult::fail(
            ChunkErrorCode::KeyMismatch,
            "fixed manifest lattice requires chunkLevel 0", key);
    }
    if (!std::isfinite(edge) || edge <= 0.0f)
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "computed chunk cell edge is invalid", key);
    const glm::vec3 grid(static_cast<float>(key.gridX),
                         static_cast<float>(key.gridY),
                         static_cast<float>(key.gridZ));
    cubeMin = spec_.latticeOrigin + grid * edge;
    cubeLength = edge;
    if (!finiteVec3(cubeMin) || !std::isfinite(cubeLength) || cubeLength <= 0.0f)
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "computed chunk bounds are not finite", key);
    return ChunkResult::ok();
}
