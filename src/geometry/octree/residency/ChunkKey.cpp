#include "src/geometry/octree/residency/ChunkKey.hpp"

#include "src/geometry/octree/residency/detail/ChunkByteIo.hpp"

#include <tuple>

bool ChunkKey::operator<(const ChunkKey& other) const {
    return std::tie(worldIdHash, layerId, chunkLevel, gridX, gridY, gridZ) <
           std::tie(other.worldIdHash, other.layerId, other.chunkLevel,
                    other.gridX, other.gridY, other.gridZ);
}

std::uint64_t ChunkKey::stableHash() const {
    std::uint64_t hash = 1469598103934665603ull;
    const auto mix = [&](const std::uint8_t* data, std::size_t bytes) {
        for (std::size_t i = 0; i < bytes; ++i) {
            hash ^= data[i];
            hash *= 1099511628211ull;
        }
    };
    const auto mixU32 = [&](std::uint32_t value) {
        std::uint8_t bytes[4] = {};
        ChunkByteIo::encodeU32(value, bytes);
        mix(bytes, sizeof(bytes));
    };
    const auto mixU64 = [&](std::uint64_t value) {
        std::uint8_t bytes[8] = {};
        ChunkByteIo::encodeU64(value, bytes);
        mix(bytes, sizeof(bytes));
    };
    mixU64(worldIdHash);
    mixU32(layerId);
    mixU32(static_cast<std::uint32_t>(gridX));
    mixU32(static_cast<std::uint32_t>(gridY));
    mixU32(static_cast<std::uint32_t>(gridZ));
    mixU32(chunkLevel);
    return hash;
}
