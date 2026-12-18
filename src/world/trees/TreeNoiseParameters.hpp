#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/TreeNoiseType.hpp"

namespace tree {

// One deterministic noise field configuration. The same type is used for
// position displacement and density modulation so the two stages remain
// independent configuration blocks.
struct TreeNoiseParameters {
    TreeNoiseType type = TreeNoiseType::None;
    float frequency = 2.0f;
    float amplitude = 1.0f;
    int octaves = 3;
    float lacunarity = 2.0f;
    float persistence = 0.5f;
    float bias = 0.0f;
    float strength = 1.0f;
    unsigned seed = 1u;
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    bool normalize = true;

    bool operator==(const TreeNoiseParameters&) const = default;
};

} // namespace tree
