#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuRepresentationMetadata.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingConfig.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingStatus.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlan.hpp"

// Deterministic CPU-only upload planner. Compares actual canonical table bytes
// produced by ProgressiveTableBuilder (not NodeSetDelta identity) and emits
// owned immutable operations. Structural/capacity/too-fragmented changes fall
// back explicitly to full replacement.
class ProgressiveGpuUploadPlanBuilder {
public:
    static ProgressiveGpuStreamingStatus build(
        const OctreeRaymarchTable* baseTable,
        const ProgressiveGpuRepresentationMetadata* baseMetadata,
        const OctreeRaymarchTable& targetTable,
        const ProgressiveVersion& targetVersion,
        const ProgressiveSourceIdentity& targetSourceIdentity,
        const ProgressiveGpuStreamingConfig& config, bool freshBase,
        ProgressiveGpuUploadPlan& out, std::string* diagnostic = nullptr);

    static bool validatePlan(const ProgressiveGpuUploadPlan& plan,
                             std::string* diagnostic = nullptr);
};
