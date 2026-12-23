#pragma once

#include <glm/glm.hpp>

// Deterministic per-time walking diagnostics produced alongside SkeletonPose.
// Original stance/contact/plant/clearance/pitch fields stay stable; the
// extended fields expose weight transfer, toe/finger motion and muscle
// activation estimates for the realistic multilayer gait.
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

    // Extended realistic-walk diagnostics.
    float lateralWeightTransfer = 0.0f;
    float leftHeelStrike = 0.0f;
    float rightHeelStrike = 0.0f;
    float leftToeOff = 0.0f;
    float rightToeOff = 0.0f;
    float leftToeFlexion = 0.0f;
    float rightToeFlexion = 0.0f;
    float leftFingerCurl = 0.0f;
    float rightFingerCurl = 0.0f;
    float leftQuadricepsActivation = 0.0f;
    float rightQuadricepsActivation = 0.0f;
    float leftHamstringActivation = 0.0f;
    float rightHamstringActivation = 0.0f;
    float leftCalfActivation = 0.0f;
    float rightCalfActivation = 0.0f;
    float leftGluteActivation = 0.0f;
    float rightGluteActivation = 0.0f;
    float leftDeltoidActivation = 0.0f;
    float rightDeltoidActivation = 0.0f;
    float coreActivation = 0.0f;
};
