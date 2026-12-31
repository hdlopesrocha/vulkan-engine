#pragma once

#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/raymarch/progressive/ParentFallbackDisposition.hpp"
#include "src/geometry/octree/raymarch/progressive/RefinementReadiness.hpp"

// Pure stateless fallback policy preserving existing shader parent-field
// fallback semantics. Never maps unknown/loading/invalid/unavailable data to
// Empty/Solid. Node-cap pruning and progressive unavailable-surface deferral
// share the existing table pruned-bit fallback path but remain distinct host
// diagnostics here.
class ParentFallbackPolicy {
public:
    static ParentFallbackDisposition classify(RefinementReadiness readiness);
    static bool isCompleteAndPublishable(RefinementReadiness readiness);
    static bool usesParentFieldFallback(RefinementReadiness readiness);
    static bool canEncodeAsNonSurface(RefinementReadiness readiness);
    static ParentFallbackDisposition nodeCapPruned();
    static SpaceType nonSurfaceType(RefinementReadiness readiness);
};
