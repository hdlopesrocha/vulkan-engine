#pragma once

#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"
#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"
#include "src/world/wildlife/pose/WildlifeGaitSelection.hpp"
#include "src/world/wildlife/pose/WildlifePoseInput.hpp"

class WildlifeGroundProvider;
struct WildlifePoseSolveStats;

// Deterministic bounded hierarchical pose solver. The optional read-only
// ground provider is injected explicitly; null preserves the exact Task 04
// planar support-plane fallback. The solver never includes Octree/LocalScene/
// renderer/Vulkan types and never mutates simulation or terrain state.
class WildlifePoseSolver {
public:
    static WildlifeArticulatedPose solve(
        const WildlifePoseInput& input,
        const WildlifeGaitSelection& selection,
        const WildlifeSpeciesAnatomy& anatomy,
        int lod,
        const WildlifeGroundProvider* groundProvider = nullptr,
        WildlifePoseSolveStats* stats = nullptr);
};
