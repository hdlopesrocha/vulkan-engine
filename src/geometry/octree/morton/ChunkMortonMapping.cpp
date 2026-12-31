#include "src/geometry/octree/morton/ChunkMortonMapping.hpp"

#include <cmath>
#include <limits>

namespace {

bool finiteVec3(const glm::vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) &&
           std::isfinite(value.z);
}

constexpr std::int64_t kMaxGridOriginMagnitude = std::int64_t{1} << 30;
constexpr std::int64_t kMaxScaleBits = ChunkStoreManifest::kMaxChunkLevel;

bool multiplyShiftSafe(std::int64_t value, std::uint32_t shift,
                       std::int64_t& out) {
    if (shift > kMaxScaleBits) return false;
    const std::int64_t factor = std::int64_t{1} << shift;
    if (value > std::numeric_limits<std::int64_t>::max() / factor ||
        value < std::numeric_limits<std::int64_t>::min() / factor)
        return false;
    out = value * factor;
    return true;
}

bool gridOriginAtLevel(const glm::i64vec3& rootOrigin,
                       std::uint32_t level,
                       std::int64_t& outX, std::int64_t& outY,
                       std::int64_t& outZ) {
    return multiplyShiftSafe(rootOrigin.x, level, outX) &&
           multiplyShiftSafe(rootOrigin.y, level, outY) &&
           multiplyShiftSafe(rootOrigin.z, level, outZ);
}

void setError(std::string* error, const char* message) {
    if (error != nullptr) *error = message != nullptr ? message : "";
}

} // namespace

ChunkMortonMapping::ChunkMortonMapping(const ChunkStoreManifest& manifest,
                                       std::uint32_t windowBits,
                                       glm::i64vec3 gridOrigin,
                                       std::uint32_t maxDepth,
                                       const MortonLattice& lattice)
    : manifest_(manifest),
      windowBits_(windowBits),
      gridOrigin_(gridOrigin),
      maxDepth_(maxDepth),
      lattice_(lattice) {}

std::optional<ChunkMortonMapping> ChunkMortonMapping::create(
    const ChunkStoreManifest& manifest, std::uint32_t windowBits,
    std::optional<glm::i64vec3> gridOrigin) {
    if (!manifest.validate().ok()) return std::nullopt;
    const bool fixed = manifest.hierarchyPolicy() ==
                       ChunkStoreManifest::HierarchyPolicy::FixedChunkCell;
    const bool dyadic = manifest.hierarchyPolicy() ==
                        ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision;
    if (!fixed && !dyadic) return std::nullopt;
    const std::uint32_t bits = windowBits == 0u
        ? (dyadic ? kDefaultDyadicWindowBits : kDefaultFixedWindowBits)
        : windowBits;
    const std::uint32_t extra = dyadic ? ChunkStoreManifest::kMaxChunkLevel : 0u;
    if (bits == 0u || bits > MortonCode::kMaxDepth ||
        bits + extra > MortonCode::kMaxDepth)
        return std::nullopt;
    const std::uint32_t maxDepth = bits + extra;
    const glm::i64vec3 origin = gridOrigin.value_or(glm::i64vec3(
        -(std::int64_t{1} << (bits - 1u)),
        -(std::int64_t{1} << (bits - 1u)),
        -(std::int64_t{1} << (bits - 1u))));
    if (origin.x > kMaxGridOriginMagnitude ||
        origin.x < -kMaxGridOriginMagnitude ||
        origin.y > kMaxGridOriginMagnitude ||
        origin.y < -kMaxGridOriginMagnitude ||
        origin.z > kMaxGridOriginMagnitude ||
        origin.z < -kMaxGridOriginMagnitude)
        return std::nullopt;
    const float chunkSize = manifest.chunkSize();
    const glm::vec3 latticeOrigin = manifest.latticeOrigin();
    const glm::vec3 rootMin =
        latticeOrigin + glm::vec3(static_cast<float>(origin.x),
                                  static_cast<float>(origin.y),
                                  static_cast<float>(origin.z)) * chunkSize;
    const float rootLength =
        chunkSize * static_cast<float>(std::uint64_t{1} << bits);
    if (!finiteVec3(rootMin) ||
        !std::isfinite(rootLength) || rootLength <= 0.0f)
        return std::nullopt;
    std::optional<MortonLattice> lattice =
        MortonLattice::create(rootMin, rootLength, maxDepth);
    if (!lattice.has_value()) return std::nullopt;
    return ChunkMortonMapping(manifest, bits, origin, maxDepth, *lattice);
}

bool ChunkMortonMapping::tryEncodeKey(const ChunkKey& key, MortonCode& out,
                                      std::string* error) const {
    if (error != nullptr) error->clear();
    const ChunkError validation = manifest_.validateKey(key);
    if (!validation.ok()) {
        setError(error, validation.message.c_str());
        return false;
    }
    const bool dyadic = manifest_.hierarchyPolicy() ==
                        ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision;
    const std::uint32_t level = dyadic ? key.chunkLevel : 0u;
    const std::uint32_t depth = windowBits_ + level;
    if (level > ChunkStoreManifest::kMaxChunkLevel ||
        depth > maxDepth_) {
        setError(error, "chunk level exceeds Morton mapping depth");
        return false;
    }
    std::int64_t rootX = 0;
    std::int64_t rootY = 0;
    std::int64_t rootZ = 0;
    if (!gridOriginAtLevel(gridOrigin_, level, rootX, rootY, rootZ)) {
        setError(error, "chunk grid origin overflows level scaling");
        return false;
    }
    const std::uint64_t limit = std::uint64_t{1} << depth;
    const auto localCoordinate = [&](std::int32_t grid,
                                     std::int64_t root,
                                     std::int64_t& local) -> bool {
        const std::int64_t value = static_cast<std::int64_t>(grid) - root;
        if (value < 0 ||
            static_cast<std::uint64_t>(value) >= limit)
            return false;
        local = value;
        return true;
    };
    glm::i64vec3 local(0);
    if (!localCoordinate(key.gridX, rootX, local.x) ||
        !localCoordinate(key.gridY, rootY, local.y) ||
        !localCoordinate(key.gridZ, rootZ, local.z)) {
        setError(error, "chunk key falls outside the configured Morton window");
        return false;
    }
    if (!MortonCode::tryFromLocal(local, depth, out)) {
        setError(error, "Morton local coordinate encode failed");
        return false;
    }
    return true;
}

bool ChunkMortonMapping::tryDecodeKey(const MortonCode& key,
                                      std::uint32_t layerId, ChunkKey& out,
                                      std::string* error) const {
    if (error != nullptr) error->clear();
    const bool dyadic = manifest_.hierarchyPolicy() ==
                        ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision;
    const std::uint32_t depth = key.depth();
    std::uint32_t level = 0;
    if (dyadic) {
        if (depth < windowBits_ ||
            depth > windowBits_ + ChunkStoreManifest::kMaxChunkLevel) {
            setError(error, "Morton depth is not a valid dyadic chunk level");
            return false;
        }
        level = depth - windowBits_;
    } else {
        if (depth != windowBits_) {
            setError(error, "fixed chunk lattice requires mapping-depth key");
            return false;
        }
        level = 0;
    }
    glm::i64vec3 local(0);
    if (!key.tryLocal(local)) {
        setError(error, "Morton local coordinate decode failed");
        return false;
    }
    std::int64_t rootX = 0;
    std::int64_t rootY = 0;
    std::int64_t rootZ = 0;
    if (!gridOriginAtLevel(gridOrigin_, level, rootX, rootY, rootZ)) {
        setError(error, "chunk grid origin overflows level scaling");
        return false;
    }
    const auto gridValue = [](std::int64_t localCoord,
                              std::int64_t root,
                              std::int32_t& outGrid) -> bool {
        if (localCoord < 0 ||
            root > std::numeric_limits<std::int64_t>::max() - localCoord)
            return false;
        const std::int64_t value = root + localCoord;
        if (value < std::numeric_limits<std::int32_t>::min() ||
            value > std::numeric_limits<std::int32_t>::max())
            return false;
        outGrid = static_cast<std::int32_t>(value);
        return true;
    };
    ChunkKey result;
    result.worldIdHash = manifest_.worldIdHash();
    result.layerId = layerId;
    result.chunkLevel = level;
    if (!gridValue(local.x, rootX, result.gridX) ||
        !gridValue(local.y, rootY, result.gridY) ||
        !gridValue(local.z, rootZ, result.gridZ)) {
        setError(error, "decoded chunk grid coordinate overflows int32");
        return false;
    }
    const ChunkError validation = manifest_.validateKey(result);
    if (!validation.ok()) {
        setError(error, validation.message.c_str());
        return false;
    }
    out = result;
    return true;
}

bool ChunkMortonMapping::tryWorldBounds(const MortonCode& key,
                                        glm::vec3& cubeMin,
                                        float& cubeLength) const {
    return lattice_.tryCellBounds(key, cubeMin, cubeLength);
}
