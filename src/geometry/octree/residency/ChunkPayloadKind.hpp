#pragma once

#include <cstdint>

// Stored chunk payload representation. Explicit container field; never inferred
// from filenames or magic bytes alone.
enum class ChunkPayloadKind : std::uint32_t {
    OctreeGzip = 0,
    SdfCmp01Native = 1
};

inline constexpr const char* chunkPayloadKindName(ChunkPayloadKind kind) {
    switch (kind) {
        case ChunkPayloadKind::OctreeGzip: return "OCTREE_GZIP";
        case ChunkPayloadKind::SdfCmp01Native: return "SDFCMP01_NATIVE";
    }
    return "Unknown";
}
