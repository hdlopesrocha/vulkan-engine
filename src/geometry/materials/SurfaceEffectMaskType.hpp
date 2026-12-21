#pragma once
#include <cstdint>

enum class SurfaceEffectMaskType : uint32_t {
    None = 0,
    Sphere = 1,
    Capsule = 2,
    RoundedBox = 3,
    Box = 4,
    Cylinder = 5,
    Cone = 6,
    Torus = 7,
    Segment = 8,
    RepeatedPrimitive = 9,
    Voronoi = 10,
    Worley = 11,
    Perlin = 12,
    Fbm = 13,
    Ridged = 14,
    Directional = 15,
    Anisotropic = 16,
    Fracture = 17,
    Graph = 18,
    Count = 19,
};

inline constexpr uint32_t kSurfaceEffectMaskTypeCount =
    static_cast<uint32_t>(SurfaceEffectMaskType::Count);

const char* surfaceEffectMaskTypeName(SurfaceEffectMaskType type);
SurfaceEffectMaskType surfaceEffectMaskTypeFromName(const char* name);
bool surfaceEffectMaskIsPrimitive(SurfaceEffectMaskType type);
