#pragma once

#include <glm/glm.hpp>

// Stable horizontal curve frame at one arc-length position. `position` and
// `tangent` are XZ world coordinates; `lateral` is the horizontal right vector;
// `up` is the interpolated orientation hint (world Y-up by default). The
// vertical profile later supplies Y and the 3D grade to the final frame.
struct LinearFeatureFrame {
    glm::vec2 position{0.0f};
    glm::vec2 tangent{1.0f, 0.0f};
    glm::vec2 lateral{0.0f, 1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float width = 6.0f;
    float distance = 0.0f;
    float normalized = 0.0f;
    bool valid = false;
};
