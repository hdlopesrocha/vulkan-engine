#pragma once

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchShaderContract.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidationResult.hpp"

// CPU-side validation of the complete shader-visible octree table contract.
// Checks every root reference, child mask/base/index, pruned fallback bit,
// non-surface type encoding, leaf consistency, dyadic child cube bounds,
// finiteness and graph reachability before a table can be published to a GPU
// revision consumed by any Task G shader path.
class ProgressiveRaymarchTableValidator {
public:
    static ProgressiveRaymarchTableValidationResult validate(
        const OctreeRaymarchTable& table,
        std::uint32_t maxRoots =
            ProgressiveRaymarchShaderContract::kMaxRoots,
        std::uint32_t maxStackDepth =
            ProgressiveRaymarchShaderContract::kMaxStackDepth);
};
