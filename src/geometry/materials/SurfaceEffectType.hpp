#pragma once
#include <cstdint>

// Built-in surface effect operators. Types 1..16 + Graph/MaterialLayer run in
// the material shading path (appearance); any type marked geometry-capable can
// also run as a geometric SDF layer through SurfaceEffectMode::Geometric, and
// SmoothSdf always modifies the geometric field.
enum class SurfaceEffectType : uint32_t {
    None = 0,
    Scratches = 1,
    Erosion = 2,
    Polish = 3,
    Cracks = 4,
    Rust = 5,
    Corrosion = 6,
    Dirt = 7,
    Pores = 8,
    Moss = 9,
    Lichen = 10,
    WetFilm = 11,
    Weathering = 12,
    Chips = 13,
    Grain = 14,
    PaintWear = 15,
    Mineral = 16,
    Graph = 17,
    MaterialLayer = 18,
    SmoothSdf = 19,
    Count = 20,
};

inline constexpr uint32_t kSurfaceEffectTypeCount =
    static_cast<uint32_t>(SurfaceEffectType::Count);

const char* surfaceEffectTypeName(SurfaceEffectType type);
SurfaceEffectType surfaceEffectTypeFromName(const char* name);
bool surfaceEffectTypeSupportsGeometry(SurfaceEffectType type);
