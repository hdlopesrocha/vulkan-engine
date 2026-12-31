#pragma once

#include <cstdint>
#include <limits>

#include <glm/glm.hpp>

#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/traversal/CellReadiness.hpp"

// Value-based input describing one candidate spatial cell for priority
// evaluation. Bounds may be non-cubic; current/desired edge lengths are world
// units (larger edge = coarser representation). No pointers, references,
// allocator indices, manager handles or runtime objects are retained.
struct CellPriorityInput {
    static constexpr std::uint32_t kInvalidLayerId =
        std::numeric_limits<std::uint32_t>::max();
    static constexpr std::uint64_t kInvalidWorkId =
        std::numeric_limits<std::uint64_t>::max();

    glm::vec3 boundsMin{0.0f, 0.0f, 0.0f};
    glm::vec3 boundsMax{0.0f, 0.0f, 0.0f};
    MortonCode morton = MortonCode::root();
    std::uint32_t layerId = 0;
    std::uint64_t workId = 0;
    // Current published cell edge (world units) and desired cell edge at the
    // target detail (world units). Both must be finite and > 0.
    double currentEdgeLength = 1.0;
    double desiredEdgeLength = 1.0;
    CellReadiness readiness = CellReadiness::CpuResident;
    // Per-layer target scale applied to snapshot.lodPixels: solid = 1.0,
    // water = 0.25 (matching RM_WATER_LOD_SCALE); must be finite and > 0.
    double lodTargetScale = 1.0;
    // Caller-supplied fairness-age bucket (no accumulation in this module).
    std::uint32_t fairnessAgeBucket = 0;
};
