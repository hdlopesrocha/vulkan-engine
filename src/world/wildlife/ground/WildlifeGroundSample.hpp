#pragma once

#include <cmath>
#include <glm/glm.hpp>

#include "src/world/wildlife/ground/WildlifeGroundStatus.hpp"

// One read-only, world-space ground sample. `position` is the surface point in
// world metres, `normal` is the outward/upward unit surface normal in world
// space. Only status == Valid samples are usable contact data.
struct WildlifeGroundSample {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f};
    WildlifeGroundStatus status = WildlifeGroundStatus::Unavailable;

    bool valid() const {
        if (status != WildlifeGroundStatus::Valid) return false;
        if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
            !std::isfinite(position.z))
            return false;
        if (!std::isfinite(normal.x) || !std::isfinite(normal.y) ||
            !std::isfinite(normal.z))
            return false;
        const float len = std::sqrt(normal.x * normal.x + normal.y * normal.y +
                                    normal.z * normal.z);
        return std::isfinite(len) && len > 0.5f && len < 2.0f;
    }
};
