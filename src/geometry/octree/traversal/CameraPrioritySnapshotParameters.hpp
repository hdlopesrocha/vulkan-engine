#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/octree/traversal/CameraProjectionType.hpp"

// Raw value inputs for constructing an immutable CameraPrioritySnapshot.
// The projection matrix is explicit because Camera currently exposes only
// position/basis/view/view-projection/FOV getters (no projection getter and no
// near/far getter). The default matrix is identity; snapshots reject it rather
// than fabricating a perspective projection or falling back to FOV 60.
//
// Expected projection convention (actual engine contract):
//   right-handed view space looking down -Z, Vulkan zero-to-one depth,
//   Vulkan Y-flip (m[1][1] < 0) accepted, column-major glm::mat4 indexing.
// No pointers, mutable state or runtime references are retained.
struct CameraPrioritySnapshotParameters {
    std::uint64_t snapshotId = 0;
    glm::vec3 position{0.0f, 0.0f, 0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    CameraProjectionType projectionType = CameraProjectionType::Perspective;
    glm::mat4 projection{1.0f};
    std::uint32_t viewportWidth = 0;
    std::uint32_t viewportHeight = 0;
    // Screen-space cell target in pixels; raymarchLodPixels defaults to 8.
    // Layer-specific scaling (e.g. water 0.25) belongs in CellPriorityInput.
    double lodPixels = 8.0;
};
