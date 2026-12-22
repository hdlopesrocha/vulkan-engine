#pragma once

#include <cstddef>
#include <cstdint>

// Runtime diagnostics reported by the character controller and editor panel.
// Values are measured CPU/upload counters, never fabricated GPU timings.
struct CharacterDiagnostics {
    uint32_t characterCount = 0;
    uint32_t regionCount = 0;
    uint32_t visibleRegionCount = 0;
    uint32_t boneCount = 0;
    uint32_t uniqueTemplateCount = 0;
    uint32_t regionInstanceCount = 0;
    double templateReuseRatio = 0.0;
    uint32_t dynamicBodyCount = 0;
    uint32_t dynamicCapsuleCount = 0;
    uint32_t dynamicEllipsoidCount = 0;
    uint32_t dynamicBodyCapacity = 0;
    uint32_t gpuUploadBytes = 0;
    float lastPoseUpdateMs = 0.0f;
    float accumulatedPoseUpdateMs = 0.0f;
    uint64_t poseUpdateCount = 0;
    uint32_t ignoredPropertyCount = 0;
    float sceneTimeSeconds = 0.0f;
    bool configured = false;
};
