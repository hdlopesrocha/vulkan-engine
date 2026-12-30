#pragma once

#include <cstdint>

// Representation carried by the persistent chunk. Only ExactOctree can be
// attached transactionally as editable authoritative octree nodes. Native
// compressed SDFCMP01 bytes are never treated as an exact octree substitute.
enum class ChunkRepresentationKind : std::uint8_t {
    Unknown = 0,
    ExactOctree,
    NativeCompressed
};

inline constexpr const char* chunkRepresentationKindName(
    ChunkRepresentationKind kind) {
    switch (kind) {
        case ChunkRepresentationKind::Unknown: return "Unknown";
        case ChunkRepresentationKind::ExactOctree: return "ExactOctree";
        case ChunkRepresentationKind::NativeCompressed: return "NativeCompressed";
    }
    return "Unknown";
}
