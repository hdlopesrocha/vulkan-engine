#pragma once

#include <glm/glm.hpp>

// Push constants for the dedicated raymarched video test-shape passes in
// VideoRenderer. Layout matches the VideoTestPush blocks in VideoTestShape.frag
// and VideoTestCube.frag.
struct VideoTestShapePushConstants {
    glm::vec4 viewport;     // xy = target size in pixels
    glm::vec4 sphere;       // xyz = centre, w = sphere radius / cube half extent (m)
    glm::ivec4 params;      // x = video slot, y = material index
};
static_assert(sizeof(VideoTestShapePushConstants) == 48,
              "VideoTestShapePushConstants must be 48 bytes");
