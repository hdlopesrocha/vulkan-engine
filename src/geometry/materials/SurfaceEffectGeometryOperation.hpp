#pragma once
#include <cstdint>

// How a geometric layer's signed offset/primitive field combines with the
// combined material field. Displace uses the signed depth (+ recesses,
// - protrudes); Smooth* apply smooth CSG max/min with the layer smoothness.
enum class SurfaceEffectGeometryOperation : uint32_t {
    Displace = 0,
    SmoothCarve = 1,
    SmoothProtrude = 2,
    SmoothUnion = 3,
    SmoothIntersection = 4,
    SmoothSubtraction = 5,
    Count = 6,
};

inline constexpr uint32_t kSurfaceEffectGeometryOperationCount =
    static_cast<uint32_t>(SurfaceEffectGeometryOperation::Count);

const char* surfaceEffectGeometryOperationName(SurfaceEffectGeometryOperation op);
SurfaceEffectGeometryOperation surfaceEffectGeometryOperationFromName(const char* name);
