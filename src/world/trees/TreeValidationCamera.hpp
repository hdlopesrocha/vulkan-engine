#pragma once

#include "src/world/trees/TreeValidationCameraKind.hpp"

namespace tree {

// Camera preset for one validation viewpoint. Distances and targets are
// expressed relative to the tree's world height so the same rig works for a
// 2 m sapling or a 40 m mature tree.
struct TreeValidationCamera {
    TreeValidationCameraKind kind = TreeValidationCameraKind::Front;
    const char* name = "";
    float yawDeg = 0.0f;
    float pitchDeg = -8.0f;
    float distanceScale = 2.4f;
    float targetHeightFraction = 0.55f;
    float fovDeg = 45.0f;
    bool showRoots = false;

    bool operator==(const TreeValidationCamera&) const = default;
};

} // namespace tree
