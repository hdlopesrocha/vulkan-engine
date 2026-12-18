#pragma once

#include <cstdint>

// Procedural texture families. Each family owns a set of subtypes (brick bond
// patterns, rock formations, wood layouts, ...); the GPU shader switches on
// these numeric ids, so keep them stable and mirrored in
// shaders/includes/procedural/ProceduralTextureFields.glsl.
enum class ProceduralTextureFamily : uint32_t {
    Ground = 0,
    Grass,
    Rock,
    Sand,
    Mud,
    Gravel,
    Masonry,
    Tile,
    Wood,
    Bark,
    Metal,
    Coating,
    Organic,
    Count,
};

inline constexpr uint32_t kProceduralTextureFamilyCount =
    static_cast<uint32_t>(ProceduralTextureFamily::Count);

inline constexpr const char* proceduralTextureFamilyName(
    ProceduralTextureFamily family) {
    switch (family) {
        case ProceduralTextureFamily::Ground: return "Ground";
        case ProceduralTextureFamily::Grass: return "Grass";
        case ProceduralTextureFamily::Rock: return "Rock";
        case ProceduralTextureFamily::Sand: return "Sand";
        case ProceduralTextureFamily::Mud: return "Mud";
        case ProceduralTextureFamily::Gravel: return "Gravel";
        case ProceduralTextureFamily::Masonry: return "Masonry";
        case ProceduralTextureFamily::Tile: return "Tile / Roof / Ceramic";
        case ProceduralTextureFamily::Wood: return "Wood";
        case ProceduralTextureFamily::Bark: return "Bark";
        case ProceduralTextureFamily::Metal: return "Metal / Tech";
        case ProceduralTextureFamily::Coating: return "Coating / Floor";
        case ProceduralTextureFamily::Organic: return "Organic / Crystal";
        default: return "Unknown";
    }
}

// Number of authored subtypes for a family (0 for an invalid family).
uint32_t proceduralTextureSubtypeCount(ProceduralTextureFamily family);
// Human-readable subtype name (never null; "Unknown" when out of range).
const char* proceduralTextureSubtypeName(ProceduralTextureFamily family,
                                         uint32_t subtype);
