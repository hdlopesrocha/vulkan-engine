#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

// Result of one deterministic bounded A* route search. controlPoints are the
// smoothed/simplified points used to create a LinearFeature; pathPoints retain
// the raw grid path for diagnostics/debug maps.
struct LinearRouteResult {
    bool success = false;
    bool hardConstraintViolation = false;
    float cost = 0.0f;
    std::size_t expandedNodes = 0;
    glm::vec2 start{0.0f};
    glm::vec2 end{0.0f};
    std::vector<glm::vec2> pathPoints;
    std::vector<glm::vec2> controlPoints;
};
