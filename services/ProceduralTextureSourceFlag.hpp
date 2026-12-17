#pragma once

#include <cstdint>

// Data-quality and wetness flags derived from the audited source texture packs
// (docs/procedural_texture_analysis.md). Stored as a bitmask on each
// ProceduralTextureSourceMetrics record; the GPU studio definition uses these
// flags to choose realism operators and to document reference-map caveats.
enum class ProceduralTextureSourceFlag : uint32_t {
    None = 0u,
    ConstantHeight = 1u << 0,
    LowHeightRelief = 1u << 1,
    UniformRoughness = 1u << 2,
    NearZeroRoughness = 1u << 3,
    NearOneRoughness = 1u << 4,
    FlatNormal = 1u << 5,
    NormalCarriesRelief = 1u << 6,
    SpecDerivedRoughness = 1u << 7,
    CatalogMismatch = 1u << 8,
    DryGlossLookalike = 1u << 9,
    WetTarget = 1u << 10,
    PuddleTarget = 1u << 11,
    CreviceWaterTarget = 1u << 12,
    NonWaterFluid = 1u << 13,
    FrozenSnow = 1u << 14,
    DampTrace = 1u << 15,
};

inline constexpr ProceduralTextureSourceFlag operator|(
    ProceduralTextureSourceFlag a, ProceduralTextureSourceFlag b) {
    return static_cast<ProceduralTextureSourceFlag>(
        static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline constexpr ProceduralTextureSourceFlag operator&(
    ProceduralTextureSourceFlag a, ProceduralTextureSourceFlag b) {
    return static_cast<ProceduralTextureSourceFlag>(
        static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

inline constexpr bool hasSourceFlag(ProceduralTextureSourceFlag mask,
                                    ProceduralTextureSourceFlag bit) {
    return (static_cast<uint32_t>(mask) & static_cast<uint32_t>(bit)) != 0u;
}

const char* proceduralTextureAnomalyName(ProceduralTextureSourceFlag flag);
