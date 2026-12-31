#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/CellPriority.hpp"
#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/FrustumClassification.hpp"

// Pure value-based evaluator. It owns a copy of an immutable validated camera
// snapshot and evaluates one CellPriorityInput into a CellPriority value.
// There are no renderer, camera object, Vulkan, GPU, residency manager,
// scheduler, queue, disk or runtime dependencies; evaluate() allocates no
// memory, mutates no external state and maintains no temporal/fairness/
// hysteresis state.
class CameraPriorityEvaluator {
public:
    // Detail-deficit band mapping constants:
    //   deficitRatio = max(1, projectedFootprint / targetPixels,
    //                      currentEdgeLength / desiredEdgeLength)
    //   level = floor((min(deficitRatio, kDetailRatioSaturation) - 1) /
    //                 kDetailBandStep), clamped to kDetailBandMax
    //   detailDeficitBand = kDetailBandMax - level
    // Ratio <= 1 -> band 4095 (worst/no deficit); ratio >= 17 -> band 0
    // (maximum deficit priority). Higher deficit -> smaller/equal band.
    static constexpr std::uint32_t kDetailBandMax = 4095u;
    static constexpr double kDetailRatioSaturation = 17.0;
    static constexpr double kDetailBandStep = 1.0 / 256.0;

    explicit CameraPriorityEvaluator(const CameraPrioritySnapshot& snapshot)
        : snapshot_(snapshot) {}

    const CameraPrioritySnapshot& snapshot() const { return snapshot_; }

    // Pure evaluation; returns a valid result or a deterministic invalid
    // result with status() != Ok. Never throws, never allocates.
    CellPriority evaluate(const CellPriorityInput& input) const;

    // Pure component helpers used by evaluate(), tests/diagnostics and the
    // benchmark. They expect a valid snapshot and finite bounds; an invalid
    // snapshot returns conservative/safe defaults (0/Outside/0). No state is
    // read or mutated beyond the supplied values.
    static double exactSquaredAabbDistance(const glm::dvec3& cameraPosition,
                                           const glm::vec3& boundsMin,
                                           const glm::vec3& boundsMax);
    static void depthInterval(const CameraPrioritySnapshot& snapshot,
                              const glm::vec3& boundsMin,
                              const glm::vec3& boundsMax,
                              double& minDepth, double& maxDepth);
    static FrustumClassification classifyAabb(
        const CameraPrioritySnapshot& snapshot, const glm::vec3& boundsMin,
        const glm::vec3& boundsMax);
    static double projectedPixelFootprint(
        const CameraPrioritySnapshot& snapshot, const glm::vec3& boundsMin,
        const glm::vec3& boundsMax, double minCameraDepth);

private:
    CameraPrioritySnapshot snapshot_;
};
