#pragma once

#include <glm/glm.hpp>

namespace grass {

// One resolved grass tuft produced by placeInstances() (see GrassPlacement.hpp).
struct Instance {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    int variant = 0;
    float rotation = 0.0f; // 0..1 fraction of a full turn around +Y
    // Terrain material under the tuft (dominant-vertex test). Carried in the
    // instance normal's .w so the fragment shader can tint the blades from the
    // underlying terrain texture without extra placement data.
    int material = 0;
};

} // namespace grass
