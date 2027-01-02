#pragma once

// Deterministic land/ocean/biome classification derived from the procedural
// Earth elevation field. The numeric values are the stable material ids shared
// with the global globe shader (shaders/renderer/earth/EarthGlobe.frag) and
// the CPU surface samples; never reorder without updating the shader palette.
enum class EarthSurfaceClass : int {
    Ocean = 0,
    ShallowWater = 1,
    Beach = 2,
    Grassland = 3,
    Forest = 4,
    Desert = 5,
    MountainRock = 6,
    SnowIce = 7,
    Plateau = 8,
    River = 9,
    Lake = 10,
};

inline constexpr int kEarthSurfaceClassCount = 11;

inline const char* earthSurfaceClassName(EarthSurfaceClass surfaceClass) {
    switch (surfaceClass) {
        case EarthSurfaceClass::Ocean: return "ocean";
        case EarthSurfaceClass::ShallowWater: return "shallow-water";
        case EarthSurfaceClass::Beach: return "beach";
        case EarthSurfaceClass::Grassland: return "grassland";
        case EarthSurfaceClass::Forest: return "forest";
        case EarthSurfaceClass::Desert: return "desert";
        case EarthSurfaceClass::MountainRock: return "mountain-rock";
        case EarthSurfaceClass::SnowIce: return "snow-ice";
        case EarthSurfaceClass::Plateau: return "plateau";
        case EarthSurfaceClass::River: return "river";
        case EarthSurfaceClass::Lake: return "lake";
    }
    return "ocean";
}

inline bool earthSurfaceClassIsWater(EarthSurfaceClass surfaceClass) {
    return surfaceClass == EarthSurfaceClass::Ocean ||
           surfaceClass == EarthSurfaceClass::ShallowWater ||
           surfaceClass == EarthSurfaceClass::River ||
           surfaceClass == EarthSurfaceClass::Lake;
}
