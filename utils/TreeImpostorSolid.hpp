#pragma once

#include <glm/glm.hpp>

namespace treeimpostor {

// One non-tree solid rendered into a static-object impostor atlas. The
// statue and bridge use this path: their near representation is the stamped
// SDF, and their far billboard is baked from the same boxes/capsules/
// ellipsoids so the hand-off keeps the silhouette. Coordinates are canonical
// (the object's base at y=0, centred on X/Z); the instance position/yaw places
// the billboard in the world. Passed to bake() (see TreeImpostor.hpp).
struct Solid {
    enum class Shape { Box, Capsule, Ellipsoid };

    Shape shape = Shape::Box;
    glm::vec3 center{0.0f};       // Box/Ellipsoid centre
    glm::vec3 halfExtents{0.5f};  // Box half extents / Ellipsoid radii
    glm::vec3 a{0.0f};            // Capsule start
    glm::vec3 b{0.0f};            // Capsule end
    float r1 = 0.0f;              // Capsule start radius
    float r2 = 0.0f;              // Capsule end radius
    glm::vec3 color{0.5f};        // sRGB albedo
};

} // namespace treeimpostor
