#pragma once

#include <glm/glm.hpp>

// Push constants for the dedicated raymarched video test-shape pass in
// VideoRenderer. Layout matches VideoTestShape.frag's VideoTestPush block.
struct VideoTestShapePushConstants {
    glm::vec4 viewport;     // xy = target size in pixels
    glm::vec4 sphere;       // xyz = sphere center, w = radius (metres)
    glm::ivec4 params;      // x = video slot, y = material index
};
static_assert(sizeof(VideoTestShapePushConstants) == 48,
              "VideoTestShapePushConstants must be 48 bytes");
