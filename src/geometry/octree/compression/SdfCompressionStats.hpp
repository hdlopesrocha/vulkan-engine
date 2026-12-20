#pragma once

#include <cstdint>

// Aggregate compression, memory and quality statistics for a scene/document.
struct SdfCompressionStats {
    uint64_t sourceNodes = 0;
    uint64_t surfaceSourceNodes = 0;
    uint64_t compressedNodes = 0;
    uint64_t uniqueTemplates = 0;
    uint64_t compressedInstances = 0;
    uint64_t symbolCount = 0;
    uint64_t symbolReuseCount = 0;
    uint64_t originalBytes = 0;
    uint64_t compressedBytes = 0;
    uint64_t templateBytes = 0;
    uint64_t instanceBytes = 0;
    uint64_t coefficientBytes = 0;
    uint64_t residualBytes = 0;
    uint32_t structuralRegions = 0;
    uint32_t symbolRegions = 0;
    uint32_t fourierRegions = 0;
    uint32_t waveletRegions = 0;
    uint32_t lowRankRegions = 0;
    uint32_t progressiveRegions = 0;
    uint32_t lorenzoRegions = 0;
    uint32_t blockFloatRegions = 0;
    uint32_t adaptiveQuantRegions = 0;
    uint32_t originalFallbackRegions = 0;
    uint32_t runtimeDirectTemplates = 0;
    uint32_t runtimePredecodedTemplates = 0;
    double compressionRatio = 1.0;
    double compressionTimeMs = 0.0;
    double hashingTimeMs = 0.0;
    double candidateSearchTimeMs = 0.0;
    double symbolTimeMs = 0.0;
    double fourierTimeMs = 0.0;
    double waveletTimeMs = 0.0;
    double lowRankTimeMs = 0.0;
    double lorenzoTimeMs = 0.0;
    double blockFloatTimeMs = 0.0;
    double adaptiveQuantTimeMs = 0.0;
    double optimizationTimeMs = 0.0;
    double serializationTimeMs = 0.0;
    double deserializationTimeMs = 0.0;
    float maxSdfError = 0.0f;
    float rmsSdfError = 0.0f;
    float maxSurfaceDisplacement = 0.0f;
    float maxNormalDeviationDegrees = 0.0f;
    float gpuEvalCostEstimate = 0.0f;
};
