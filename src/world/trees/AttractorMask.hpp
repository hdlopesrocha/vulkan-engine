#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/TreeNoiseParameters.hpp"

namespace tree {

// Composable masks evaluated before an attractor is handed to growth. The
// crown envelope and surface proximity reuse the existing crown metrics.
struct AttractorMask {
    bool useCrownEnvelope = true;
    bool surfaceOnly = false;
    float surfaceThreshold = 0.55f;

    bool useHeight = false;
    float minHeight = 0.0f;
    float maxHeight = 2.0f;

    bool useHorizontal = false;
    float minRadius = 0.0f;
    float maxRadius = 1.0f;

    bool useDirection = false;
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    float minDirectionCos = -1.0f;

    bool useLight = false;
    float minLight = 0.0f;

    bool useEnvironment = false;
    float minMoisture = 0.0f;
    float minSoil = 0.0f;

    bool useProcedural = false;
    TreeNoiseParameters proceduralNoise;
    float proceduralThreshold = 0.5f;
    bool invertProcedural = false;

    bool operator==(const AttractorMask&) const = default;
};

} // namespace tree
