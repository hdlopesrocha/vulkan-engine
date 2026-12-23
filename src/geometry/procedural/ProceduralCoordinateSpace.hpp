#pragma once

#include <cstdint>

// Coordinate space of the continuous 3D procedural material function.
// World: q = worldPos * frequency (continuous, seamless, default).
// Local: q = rotateY(yaw) * (worldPos - origin) * frequency, a rigid
//        material-local frame that stays continuous across octree cells.
enum class ProceduralCoordinateSpace : uint32_t {
    World = 0,
    Local = 1,
    Count,
};

inline constexpr uint32_t kProceduralCoordinateSpaceCount =
    static_cast<uint32_t>(ProceduralCoordinateSpace::Count);

const char* proceduralCoordinateSpaceName(ProceduralCoordinateSpace space);
