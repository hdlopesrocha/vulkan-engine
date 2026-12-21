#pragma once
#include <cstdint>

// Coordinate domain for effect masks/patterns. World evaluates a continuous
// world-space 3D field; Surface follows the effective material mapping
// (triplanar / SDF surface-following / geodesic splines) when available and a
// field-safe normal-projected mapping in geometry-only modules; Object uses the
// authored object/local frame; Triplanar is an explicit continuous
// normal-projected world-aligned mapping available without shader derivatives.
enum class SurfaceEffectSpace : uint32_t {
    World = 0,
    Surface = 1,
    Object = 2,
    Triplanar = 3,
    Count = 4,
};

const char* surfaceEffectSpaceName(SurfaceEffectSpace space);
SurfaceEffectSpace surfaceEffectSpaceFromName(const char* name);
