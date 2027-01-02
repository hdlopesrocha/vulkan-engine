#pragma once

#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"
#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"
#include "src/world/wildlife/pose/WildlifeGaitSelection.hpp"
#include "src/world/wildlife/pose/WildlifePoseInput.hpp"

// Deterministic CPU hierarchical pose solver. Separates body/neck/head/tail/
// limb/wing/antenna articulation, stance/swing foot support, analytic two-bone
// limb solving (documented rigid distal-chain approximation for >2 segments)
// and LOD simplification. No skeletal/triangle mesh, no physics, no mutable
// renderer/simulation state and no heap allocation per animal.
class WildlifePoseSolver {
public:
    static WildlifeArticulatedPose solve(const WildlifePoseInput& input,
                                         const WildlifeGaitSelection& selection,
                                         const WildlifeSpeciesAnatomy& anatomy,
                                         int lod);
};
