#pragma once

#include <glm/glm.hpp>

// Camera rig configuration stored per sequence/project. Orientation modes are
// opt-in: direct rotation keyframes are used unless a look-at target track or
// automatic spline orientation is enabled.
struct AnimationCameraConfig {
    glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
    float sensorHeightMm = 24.0f;
    float defaultFocalLengthMm = 35.0f;
    float defaultFovDegrees = 60.0f;
    bool useFocalLength = false;
    bool lookAtTargetActive = false;
    bool autoOrientAlongSpline = false;
    bool bankInTurns = false;
    float bankStrength = 0.5f;
    bool showPath = true;
};
