#pragma once

#include <glm/glm.hpp>

// One ordered road/path control point. `position` uses world X/Z; Y is unused
// unless an explicit elevation constraint is enabled. width <= 0 inherits the
// feature style width. `up` is the requested local up orientation (world Y-up
// by default).
struct LinearFeatureControlPoint {
    glm::vec3 position{0.0f, 0.0f, 0.0f};
    float width = 0.0f;
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    bool hasElevationConstraint = false;
    float elevation = 0.0f;
};
