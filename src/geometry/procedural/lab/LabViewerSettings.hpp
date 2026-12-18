#pragma once

#include <glm/glm.hpp>

#include "src/geometry/procedural/lab/LabMappingSpace.hpp"
#include "src/geometry/procedural/lab/LabShape.hpp"

// Viewer/geometry state of the lab scene (shape, object transform and mapping
// coordinate src/geometry/octree/scale). Changing shape/objectScale/objectRotation triggers
// an octree rebuild; mapping changes only update the GPU composition table.
struct LabViewerSettings {
    LabShape shape = LabShape::Plane;
    float objectScale = 1.0f;
    // Euler rotation in degrees: x = yaw, y = pitch, z = roll (matches
    // Transformation::getRotation's yaw * pitch * roll order).
    glm::vec3 objectRotationDeg{0.0f, 0.0f, 0.0f};
    float mappingScale = 1.0f;
    LabMappingSpace mappingSpace = LabMappingSpace::World;
};
