#pragma once

#include <cstdint>

// Stored payload codec. SDFCMP01_NATIVE is always stored with None so the
// native document bytes are never wrapped in gzip or recompressed.
enum class ChunkCodecId : std::uint32_t {
    None = 0,
    Gzip = 1
};

inline constexpr const char* chunkCodecIdName(ChunkCodecId codec) {
    switch (codec) {
        case ChunkCodecId::None: return "none";
        case ChunkCodecId::Gzip: return "gzip";
    }
    return "unknown";
}
