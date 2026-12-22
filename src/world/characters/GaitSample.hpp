#pragma once

#include <glm/glm.hpp>

// Deterministic per-time walking diagnostics produced alongside SkeletonPose.
struct GaitSample {
    float timeSeconds = 0.0f;
    float cyclePhase = 0.0f;
    float rootZ = 0.0f;
    bool leftFootContact = false;
    bool rightFootContact = false;
    bool leftStance = false;
    bool rightStance = false;
    float leftFootPlantZ = 0.0f;
    float rightFootPlantZ = 0.0f;
    glm::vec3 leftAnkleTarget{0.0f};
    glm::vec3 rightAnkleTarget{0.0f};
    float leftSoleClearance = 0.0f;
    float rightSoleClearance = 0.0f;
    float leftFootPitch = 0.0f;
    float rightFootPitch = 0.0f;
};
