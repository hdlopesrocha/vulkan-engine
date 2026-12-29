#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Generic appearance-only shading configuration for one continuous rainbow
// mapped by normalized arc-length position around a rounded-rectangle
// contour. Shared by the CPU SDF brush painter (per-seat HSV tint stored on
// octree nodes) and the scene-program impostor emission (per-instance RGB
// tint). When `quantizeToLattice` is set, samples are snapped to the nearest
// finite-repetition cell centre so every repeated prop receives one constant
// tint while the contour position stays continuous around the full loop.
struct ContourRainbowConfig {
    glm::vec2 center{0.0f, 0.0f};
    glm::vec2 halfExtents{62.0f, 43.5f};
    float cornerRadius{18.0f};
    float hueOffsetDegrees{0.0f};
    float sourceBaseHueDegrees{220.0f};
    // Engine HSV tint parameters: 0.5 is neutral 1x (shader doubles S and V).
    float brushSaturation{0.55f};
    float brushValue{0.5f};
    float impostorSaturation{0.82f};
    float impostorValue{0.82f};

    bool quantizeToLattice{false};
    glm::ivec3 latticeCounts{1, 1, 1};
    glm::vec3 latticeSpacing{1.0f};
    glm::vec3 latticeOrigin{0.0f};
    glm::vec3 latticeTranslate{0.0f};
    glm::vec3 latticeScale{1.0f};
    glm::quat latticeRotation{1.0f, 0.0f, 0.0f, 0.0f};
};
