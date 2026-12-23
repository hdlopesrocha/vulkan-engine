#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/core/character/AnatomicalLayer.hpp"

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
    uint32_t dynamicRoundedBoxCount = 0;
    uint32_t dynamicBodyCapacity = 0;
    uint32_t gpuUploadBytes = 0;
    float lastPoseUpdateMs = 0.0f;
    float accumulatedPoseUpdateMs = 0.0f;
    uint64_t poseUpdateCount = 0;
    uint32_t ignoredPropertyCount = 0;
    float sceneTimeSeconds = 0.0f;
    bool configured = false;

    // Multilayer anatomy / incremental rebuild diagnostics.
    uint32_t anatomyPrimitiveCount = 0;
    uint32_t visibleAnatomyPrimitiveCount = 0;
    std::array<uint32_t, kAnatomicalLayerCount> anatomyLayerCounts{};
    uint32_t muscleCount = 0;
    uint32_t tendonCount = 0;
    uint32_t fasciaCount = 0;
    uint32_t landmarkCount = 0;
    uint64_t deformerVersion = 0;
    uint64_t deformerUpdateCount = 0;
    uint64_t deformerTotalRegionRebuilds = 0;
    uint32_t lastRebuiltRegionCount = 0;
    uint32_t currentVisualizationMode = 0;
    uint32_t activeLayerMask = 0;
};
