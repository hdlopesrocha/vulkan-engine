#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>

#include "src/geometry/octree/compression/SdfErrorBounds.hpp"

// Placement + material override of one spatial occurrence of a geometry
// template. Position is the world position of the local cube's min corner;
// scale holds the world edge lengths along the rotated local axes.
struct SdfSpatialInstance {
    uint32_t id = 0;
    uint32_t templateId = 0;
    glm::vec3 position{0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f, 1.0f, 1.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};

    int32_t brushIndex = -1;
    int32_t textureType = 0;
    glm::vec2 data{0.0f, 0.0f};
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    bool hasMaterialOverride = false;
    glm::vec3 shapeScale{1.0f, 1.0f, 1.0f};
    uint32_t sourceNode = 0;
    uint32_t lodLevel = 0;
    uint32_t metadata = 0;
    SdfErrorBounds errorBounds;

    glm::vec3 localToWorld(const glm::vec3& local) const;
    glm::vec3 worldToLocal(const glm::vec3& world) const;
    float conservativeWorldDistance(float localDistance) const;
    glm::vec3 worldNormalFromLocal(const glm::vec3& localNormal) const;
    float minimumScale() const;
    float maximumScale() const;
};
