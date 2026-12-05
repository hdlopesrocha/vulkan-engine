#pragma once

#include <glm/glm.hpp>

namespace grass {

// One resolved grass tuft produced by placeInstances() (see GrassPlacement.hpp).
struct Instance {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    int variant = 0;
    float rotation = 0.0f; // 0..1 fraction of a full turn around +Y
};

} // namespace grass
